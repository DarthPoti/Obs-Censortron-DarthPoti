/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Filtro de audio: retrasa la fuente, reconoce la voz con Vosk en un hilo
 * aparte y tapa las palabras de la lista antes de que salgan al directo.
 */
#include <obs-module.h>
#include <media-io/audio-resampler.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <math.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#else
#include <sys/stat.h>
#include <sys/wait.h>
#include <spawn.h>
#include <stdlib.h>
extern char **environ;
#endif

#include "core.h"
#include "matcher.h"
#include "wav.h"
#include "vosk_api.h"
#include "version.h"
#include "guide.h"

#define T_(s) obs_module_text(s)

extern void censortron_add_info(obs_properties_t *props, const char *text);
#define REC_RATE 16000
#define REC_QUEUE_LEN (REC_RATE * 6) /* 6 s de cola como maximo */
#define REC_CHUNK (REC_RATE / 10)    /* trozos de 100 ms */
/* Detector rapido: cada WIN_HOP vuelve a reconocer solo el ultimo WIN_LEN
 * de audio y da por buena la palabra sin esperar a que acabe la frase.
 * Medido con 3.739 audios (tests/banco): tapa a tiempo con 1,5 s de retardo
 * mas palabras que el reconocedor normal con 3 s, sin mas pitidos de mas. */
#define WIN_LEN (REC_RATE * 12 / 10) /* 1,2 s */
#define WIN_HOP (REC_RATE * 3 / 10)  /* cada 0,3 s */
#define WIN_EDGE 0.05                /* palabra cortada por el final: esperar */

#define S_DELAY "retardo_ms"
#define S_SENS "sensibilidad"
#define S_PRE "margen_antes_ms"
#define S_POST "margen_despues_ms"
#define S_TAPADO "tapado"
#define S_TONE "tono_hz"
#define S_VOLUME "volumen_db"
#define S_SOUND "archivo_audio"
#define S_LIST "lista_palabras"
#define S_WHITE "lista_blanca"
#define S_MODEL "modelo"
#define S_FAST "detector_rapido"

/* Sonidos graciosos de serie (data/sonidos). Los valores se guardan en la
 * escena: no cambiarlos; para anadir uno, nuevo valor al final. */
#define TAPADO_SERIE_BASE 100
static const struct {
	int id;
	const char *file;
	const char *text;
} SONIDOS_SERIE[] = {
	{TAPADO_SERIE_BASE + 0, "sonidos/cuac.wav", "Tapado.Cuac"},
	{TAPADO_SERIE_BASE + 1, "sonidos/pedo.wav", "Tapado.Pedo"},
};
#define N_SONIDOS_SERIE (sizeof(SONIDOS_SERIE) / sizeof(SONIDOS_SERIE[0]))

static const char *sonido_serie(int tapado)
{
	for (size_t i = 0; i < N_SONIDOS_SERIE; i++)
		if (SONIDOS_SERIE[i].id == tapado)
			return SONIDOS_SERIE[i].file;
	return NULL;
}

struct word_stat {
	char heard[96];  /* lo que dijo, tal cual lo reconocio el modelo */
	char entry[96];  /* entrada de la lista con la que coincidio */
	uint32_t count;
};

struct censortron {
	obs_source_t *ctx;

	/* audio (hilo de audio de OBS) */
	pthread_mutex_t core_mtx;
	struct censor_core core;
	bool core_ready;
	uint32_t sample_rate;
	int channels;
	size_t want_delay_frames;
	float *mono;
	size_t mono_cap;
	audio_resampler_t *resampler;

	/* cola hacia el reconocedor */
	pthread_mutex_t q_mtx;
	int16_t *queue;
	size_t q_head, q_count;
	uint64_t rec_origin;      /* muestra de entrada donde empieza el reconocedor */
	uint64_t q_in_samples16;  /* muestras de 16 kHz encoladas desde el origen */
	bool rec_reset;           /* reiniciar el reconocedor (cola desbordada) */

	/* hilo del reconocedor */
	pthread_t thread;
	bool thread_ok;
	volatile bool stop;
	os_event_t *wake;

	/* ajustes (protegidos por set_mtx) */
	pthread_mutex_t set_mtx;
	int sens;
	double pre_s, post_s;
	char *list_path, *white_path, *model_path;
	bool reload_lists;
	bool reload_model;
	bool fast;

	/* propios del hilo del reconocedor */
	VoskModel *model;
	VoskRecognizer *rec;
	VoskRecognizer *rec_win;  /* detector rapido */
	int16_t win[WIN_LEN];     /* ultimo WIN_LEN de audio (anillo) */
	size_t win_pos;           /* donde se escribe la siguiente muestra */
	uint64_t fed16;           /* muestras dadas al reconocedor desde el origen */
	uint64_t win_fed;         /* muestras dadas al detector rapido (vosk no
				   * reinicia sus tiempos con reset) */
	uint64_t next_win;        /* fed16 en el que toca la siguiente ventana */
	struct {
		const struct censura_entry *e;
		double start;
	} counted[8];             /* para no contar dos veces la misma palabra */
	size_t counted_pos;
	char *loaded_model_path;
	struct censura_list list, white;
	int64_t list_mtime, white_mtime;
	uint64_t last_check_ns;
	uint64_t censored_count;
	bool warned_lag;

	/* palabras censuradas en esta sesion (para guardarlas en un .txt) */
	pthread_mutex_t stats_mtx;
	struct word_stat *stats;
	size_t stats_n, stats_cap;
	uint64_t stats_total;
	char *stats_saved;        /* ultimo archivo guardado */

	obs_hotkey_pair_id hotkeys;
};

/* ---------- utilidades ---------- */

/* Abre un archivo con ruta UTF-8. NUNCA os_fopen: en Windows el plugin se
 * compila con MinGW y el FILE de os_fopen es del CRT de OBS; escribir o
 * cerrarlo con el nuestro tumba OBS. */
static FILE *ct_fopen(const char *path, const char *mode)
{
#ifdef _WIN32
	wchar_t wpath[1024], wmode[8];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1024) ||
	    !MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 8))
		return NULL;
	return _wfopen(wpath, wmode);
#else
	return fopen(path, mode);
#endif
}


static int64_t file_mtime(const char *path)
{
	if (!path || !*path)
		return -1;
#ifdef _WIN32
	wchar_t wpath[1024];
	WIN32_FILE_ATTRIBUTE_DATA fad;
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1024))
		return -1;
	if (!GetFileAttributesExW(wpath, GetFileExInfoStandard, &fad))
		return -1;
	return ((int64_t)fad.ftLastWriteTime.dwHighDateTime << 32) |
	       fad.ftLastWriteTime.dwLowDateTime;
#else
	struct stat st;
	if (stat(path, &st) != 0)
		return -1;
	return (int64_t)st.st_mtime;
#endif
}

/* true si 'text' tiene una linea con la misma palabra o frase que 'line'
 * (sin mayusculas, tildes ni '#': una palabra que el usuario comento
 * cuenta como presente, para no volver a activarla). */
static bool text_has_entry(const char *text, const char *line)
{
	char want[256], got[256], buf[256];
	censura_normalize(line, want, sizeof(want));
	if (!*want)
		return true;
	for (const char *p = text; p && *p;) {
		const char *e = strchr(p, '\n');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		if (n >= sizeof(buf))
			n = sizeof(buf) - 1;
		memcpy(buf, p, n);
		buf[n] = 0;
		censura_normalize(buf, got, sizeof(got));
		if (strcmp(got, want) == 0)
			return true;
		p = e ? e + 1 : NULL;
	}
	return false;
}

/* Al actualizar, anade a la lista del usuario las palabras que la nueva
 * version trae de serie y la anterior no tenia. Las que el usuario borro
 * o comento no se vuelven a anadir. La lista de serie de la ultima vez se
 * guarda en "base-<nombre>"; si falta (se actualiza desde 1.0.1 o antes)
 * se usa "anterior-<nombre>" de los datos del plugin. */
static void merge_new_entries(const char *name, const char *cfg)
{
	struct dstr bname = {0}, pname = {0};
	dstr_printf(&bname, "base-%s", name);
	dstr_printf(&pname, "anterior-%s", name);
	char *src = obs_module_file(name);
	char *base = obs_module_config_path(bname.array);
	char *shipped = src ? os_quick_read_utf8_file(src) : NULL;
	char *old = base ? os_quick_read_utf8_file(base) : NULL;
	bool have_base = old != NULL;
	if (!old) {
		char *prev = obs_module_file(pname.array);
		if (prev) {
			old = os_quick_read_utf8_file(prev);
			bfree(prev);
		}
	}
	if (shipped && old && strcmp(shipped, old) != 0) {
		char *mine = os_quick_read_utf8_file(cfg);
		struct dstr add = {0};
		int count = 0;
		for (const char *p = shipped; mine && p && *p;) {
			const char *e = strchr(p, '\n');
			size_t n = e ? (size_t)(e - p) : strlen(p);
			char line[256];
			if (n >= sizeof(line))
				n = sizeof(line) - 1;
			memcpy(line, p, n);
			line[n] = 0;
			while (n && (line[n - 1] == '\r' || line[n - 1] == ' '))
				line[--n] = 0;
			if (n && line[0] != '#' && !text_has_entry(old, line) &&
			    !text_has_entry(mine, line) &&
			    !(add.array && text_has_entry(add.array, line))) {
				dstr_catf(&add, "%s\n", line);
				count++;
			}
			p = e ? e + 1 : NULL;
		}
		if (count) {
			struct dstr out = {0};
			dstr_copy(&out, mine);
			if (out.len && out.array[out.len - 1] != '\n')
				dstr_cat(&out, "\n");
			dstr_catf(&out, "\n# Nuevas en Censortron %s\n%s",
				  CENSORTRON_VERSION, add.array);
			if (os_quick_write_utf8_file_safe(cfg, out.array, out.len,
							  false, "tmp", NULL))
				blog(LOG_INFO,
				     "[Censortron] %d palabras nuevas anadidas a tu lista (%s)",
				     count, name);
			dstr_free(&out);
		}
		dstr_free(&add);
		bfree(mine);
	}
	if (shipped && base && (!have_base || strcmp(shipped, old) != 0))
		os_quick_write_utf8_file(base, shipped, strlen(shipped), false);
	bfree(shipped);
	bfree(old);
	bfree(base);
	bfree(src);
	dstr_free(&bname);
	dstr_free(&pname);
}

/* Copia la lista por defecto a la carpeta de configuracion del usuario
 * (escribible) la primera vez, y devuelve su ruta. */
static char *default_list_path(const char *name)
{
	char *cfg = obs_module_config_path(name);
	if (!cfg)
		return NULL;
	if (!os_file_exists(cfg)) {
		char *dir = obs_module_config_path("");
		char *src = obs_module_file(name);
		if (dir) {
			os_mkdirs(dir);
			bfree(dir);
		}
		if (src) {
			os_copyfile(src, cfg);
			bfree(src);
		}
	}
	merge_new_entries(name, cfg);
	return cfg;
}

static const char *ct_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return T_("Censortron");
}

/* ---------- reconocedor ---------- */

struct raw_word {
	char txt[64];
	double start, end;
};

struct match_ctx {
	struct censortron *ct;
	const struct censura_word *words;
	const struct raw_word *raw;
	bool final;
};

static void stats_add(struct censortron *ct, const struct raw_word *raw, size_t first, size_t last,
		      const char *entry)
{
	char heard[96] = "";
	size_t len = 0;
	for (size_t i = first; i <= last && raw; i++) {
		int n = snprintf(heard + len, sizeof(heard) - len, "%s%s", i > first ? " " : "", raw[i].txt);
		if (n < 0 || (size_t)n >= sizeof(heard) - len)
			break;
		len += (size_t)n;
	}
	if (!heard[0])
		snprintf(heard, sizeof(heard), "%.95s", entry);
	pthread_mutex_lock(&ct->stats_mtx);
	ct->stats_total++;
	size_t i = 0;
	while (i < ct->stats_n && strcmp(ct->stats[i].heard, heard) != 0)
		i++;
	if (i == ct->stats_n && ct->stats_n < 5000) {
		if (ct->stats_n == ct->stats_cap) {
			ct->stats_cap = ct->stats_cap ? ct->stats_cap * 2 : 32;
			ct->stats = brealloc(ct->stats, ct->stats_cap * sizeof(*ct->stats));
		}
		struct word_stat *w = &ct->stats[ct->stats_n++];
		memset(w, 0, sizeof(*w));
		snprintf(w->heard, sizeof(w->heard), "%s", heard);
		snprintf(w->entry, sizeof(w->entry), "%.95s", entry);
	}
	if (i < ct->stats_n)
		ct->stats[i].count++;
	pthread_mutex_unlock(&ct->stats_mtx);
}

static void on_match(void *param, size_t first, size_t last,
		     const struct censura_entry *e)
{
	struct match_ctx *m = param;
	struct censortron *ct = m->ct;
	double pre, post;
	uint64_t origin;
	double sr = (double)ct->sample_rate;

	pthread_mutex_lock(&ct->set_mtx);
	pre = ct->pre_s;
	post = ct->post_s;
	pthread_mutex_unlock(&ct->set_mtx);

	pthread_mutex_lock(&ct->q_mtx);
	origin = ct->rec_origin;
	pthread_mutex_unlock(&ct->q_mtx);

	bool repeated = false;
	for (size_t i = 0; i < 8; i++)
		if (ct->counted[i].e == e &&
		    fabs(ct->counted[i].start - m->words[first].start) < 0.35)
			repeated = true;
	double s = m->words[first].start - pre;
	double en = m->words[last].end + post;
	if (s < 0)
		s = 0;
	uint64_t a = origin + (uint64_t)(s * sr);
	uint64_t b = origin + (uint64_t)(en * sr);

	pthread_mutex_lock(&ct->core_mtx);
	if (ct->core_ready) {
		uint64_t emitted = ct->core.in_pos > ct->core.delay_frames
					   ? ct->core.in_pos - ct->core.delay_frames
					   : 0;
		if (b > emitted && a < emitted && m->final && !repeated)
			blog(LOG_WARNING,
			     "[Censortron] '%s' detectada tarde: parte ya se habia emitido. "
			     "Sube el retardo si pasa a menudo.",
			     e->original);
		core_add_interval(&ct->core, a, b);
	}
	pthread_mutex_unlock(&ct->core_mtx);

	if (m->final && !repeated) {
		ct->counted[ct->counted_pos].e = e;
		ct->counted[ct->counted_pos].start = m->words[first].start;
		ct->counted_pos = (ct->counted_pos + 1) % 8;
		ct->censored_count++;
		stats_add(ct, m->raw, first, last, e->original);
		blog(LOG_INFO, "[Censortron] censurada: '%s' (total sesion: %llu)",
		     e->original, (unsigned long long)ct->censored_count);
	}
}

static void found_cb(void *param, size_t first, size_t last,
		     const struct censura_entry *e)
{
	UNUSED_PARAMETER(first);
	UNUSED_PARAMETER(last);
	UNUSED_PARAMETER(e);
	*(bool *)param = true;
}

/* true si la palabra suelta esta en la lista (coincidencia exacta) */
static bool in_list(struct censortron *ct, const char *txt)
{
	struct censura_word w = {0};
	bool found = false;
	censura_phonetic_key(txt, w.key, CENSURA_KEY_LEN);
	censura_find(&ct->list, &ct->white, &w, 1, SENS_BAJA, found_cb, &found);
	return found;
}

/* Une dos palabras seguidas casi pegadas cuando juntas forman una palabra
 * de la lista ("hijo"+"puta") o una palabra normal que el modelo conoce
 * ("re"+"pito" = "repito", "re"+"coger" = "recoger"): asi no pita por el
 * trozo ni deja escapar la palabra entera. */
static size_t join_split_words(struct censortron *ct, struct raw_word *w, size_t n)
{
	size_t o = 0;
	for (size_t i = 0; i < n; i++) {
		if (i + 1 < n && w[i + 1].start - w[i].end < 0.06 &&
		    strlen(w[i].txt) + strlen(w[i + 1].txt) < sizeof(w[i].txt)) {
			char j[64];
			size_t la = strlen(w[i].txt);
			memcpy(j, w[i].txt, la);
			strcpy(j + la, w[i + 1].txt);
			if (in_list(ct, j) ||
			    (ct->model && vosk_model_find_word(ct->model, j) >= 0 &&
			     !in_list(ct, w[i].txt))) {
				struct raw_word m;
				memcpy(m.txt, j, sizeof(m.txt));
				m.start = w[i].start;
				m.end = w[i + 1].end;
				w[o++] = m;
				i++;
				continue;
			}
		}
		w[o++] = w[i];
	}
	return o;
}

/* final: resultado confirmado (se usa la sensibilidad elegida). offset: se
 * suma a los tiempos de las palabras. edge: si es >= 0, se ignoran las
 * palabras que acaban despues (cortadas por el final de la ventana).
 * start_edge: si es >= 0, se ignoran las que empiezan antes (cortadas por
 * el principio, "...culos" de "ridiculos": la ventana anterior ya las vio
 * enteras). */
static void process_words(struct censortron *ct, const char *json, bool final,
			  const char *key, double offset, double edge,
			  double start_edge)
{
	obs_data_t *d;
	obs_data_array_t *arr;
	struct censura_word words[64];
	struct raw_word raw[64];
	size_t n = 0, count;
	int sens;

	if (!json || !*json)
		return;
	d = obs_data_create_from_json(json);
	if (!d)
		return;
	arr = obs_data_get_array(d, key);
	if (!arr) {
		obs_data_release(d);
		return;
	}
	count = obs_data_array_count(arr);
	for (size_t i = 0; i < count && n < 64; i++) {
		obs_data_t *w = obs_data_array_item(arr, i);
		const char *txt = obs_data_get_string(w, "word");
		double ws = obs_data_get_double(w, "start") + offset;
		double we = obs_data_get_double(w, "end") + offset;
		if (txt && *txt && strcmp(txt, "[unk]") != 0 &&
		    (edge < 0 || we < edge) &&
		    (start_edge < 0 || ws > start_edge)) {
			snprintf(raw[n].txt, sizeof(raw[n].txt), "%s", txt);
			raw[n].start = ws;
			raw[n].end = we;
			n++;
		}
		obs_data_release(w);
	}
	obs_data_array_release(arr);
	obs_data_release(d);

	n = join_split_words(ct, raw, n);
	for (size_t i = 0; i < n; i++) {
		censura_phonetic_key(raw[i].txt, words[i].key, CENSURA_KEY_LEN);
		words[i].start = raw[i].start;
		words[i].end = raw[i].end;
	}

	pthread_mutex_lock(&ct->set_mtx);
	sens = ct->sens;
	pthread_mutex_unlock(&ct->set_mtx);

	/* los resultados parciales pueden equivocarse: ahi solo coincidencias
	 * exactas. Las ventanas cortas usan la sensibilidad elegida hasta la
	 * media (la lista segura frena los parecidos): llegan antes palabras
	 * como "imbeciles" o "desgraciado" que antes esperaban al final. */
	struct match_ctx m = {ct, words, raw, final || edge >= 0};
	int use = final ? sens
			: (edge >= 0 ? (sens < SENS_MEDIA ? sens : SENS_MEDIA)
				     : SENS_BAJA);
	censura_find(&ct->list, &ct->white, words, n, use, on_match, &m);
}

static void process_json(struct censortron *ct, const char *json, bool final)
{
	process_words(ct, json, final, final ? "result" : "partial_result", 0.0,
		      -1.0, -1.0);
}

/* Detector rapido: reconoce el ultimo WIN_LEN de audio desde cero. */
static void run_window(struct censortron *ct)
{
	int16_t buf[WIN_LEN];
	size_t tail = WIN_LEN - ct->win_pos;
	memcpy(buf, ct->win + ct->win_pos, tail * sizeof(int16_t));
	memcpy(buf + tail, ct->win, ct->win_pos * sizeof(int16_t));

	vosk_recognizer_reset(ct->rec_win);
	vosk_recognizer_accept_waveform_s(ct->rec_win, buf, WIN_LEN);
	const char *js = vosk_recognizer_final_result(ct->rec_win);

	/* tiempos de vosk: desde que se creo el detector, contando todo lo
	 * que se le ha dado; se pasan a tiempos desde el origen */
	double win_start = (double)(ct->fed16 - WIN_LEN) / REC_RATE;
	double offset = win_start - (double)ct->win_fed / REC_RATE;
	ct->win_fed += WIN_LEN;
	process_words(ct, js, false, "result", offset,
		      (double)ct->fed16 / REC_RATE - WIN_EDGE,
		      ct->fed16 > WIN_LEN ? win_start + WIN_EDGE : -1.0);
}

static void feed_window(struct censortron *ct, const int16_t *chunk, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		ct->win[ct->win_pos] = chunk[i];
		ct->win_pos = (ct->win_pos + 1) % WIN_LEN;
	}
	ct->fed16 += n;
	if (!ct->rec_win || ct->fed16 < WIN_LEN)
		return;
	if (ct->fed16 >= ct->next_win) {
		run_window(ct);
		ct->next_win = ct->fed16 + WIN_HOP;
	}
}

static void check_vocabulary(struct censortron *ct)
{
	size_t missing = 0;
	if (!ct->model)
		return;
	for (size_t i = 0; i < ct->list.count; i++) {
		const struct censura_entry *e = &ct->list.entries[i];
		char low[512];
		size_t k = 0;
		if (e->nwords != 1 || e->wildcard)
			continue;
		for (const char *p = e->original; *p && k + 1 < sizeof(low); p++)
			low[k++] = (*p >= 'A' && *p <= 'Z') ? (char)(*p + 32) : *p;
		low[k] = 0;
		if (vosk_model_find_word(ct->model, low) < 0)
			missing++;
	}
	if (missing)
		blog(LOG_INFO,
		     "[Censortron] %llu palabras de tu lista no estan en el vocabulario "
		     "del modelo; se detectan por parecido fonetico.",
		     (unsigned long long)missing);
}

static void load_lists(struct censortron *ct, bool force)
{
	char *lp, *wp;
	int64_t lm, wm;

	pthread_mutex_lock(&ct->set_mtx);
	lp = bstrdup(ct->list_path);
	wp = bstrdup(ct->white_path);
	force = force || ct->reload_lists;
	ct->reload_lists = false;
	pthread_mutex_unlock(&ct->set_mtx);

	lm = file_mtime(lp);
	wm = file_mtime(wp);
	if (force || lm != ct->list_mtime) {
		struct censura_list nl;
		censura_list_init(&nl);
		if (lp && *lp && censura_list_load(&nl, lp)) {
			censura_list_free(&ct->list);
			ct->list = nl;
			blog(LOG_INFO, "[Censortron] lista cargada: %llu entradas (%s)",
			     (unsigned long long)ct->list.count, lp);
			check_vocabulary(ct);
		} else {
			censura_list_free(&nl);
			if (lp && *lp)
				blog(LOG_WARNING,
				     "[Censortron] no se pudo leer la lista: %s", lp);
		}
		ct->list_mtime = lm;
	}
	if (force || wm != ct->white_mtime) {
		struct censura_list nw;
		censura_list_init(&nw);
		if (wp && *wp && censura_list_load(&nw, wp)) {
			censura_list_free(&ct->white);
			ct->white = nw;
		} else {
			censura_list_free(&nw);
		}
		ct->white_mtime = wm;
	}
	bfree(lp);
	bfree(wp);
}

/* ---------- modelo compartido ----------
 * Varias fuentes con el mismo modelo lo cargan una sola vez: con el modelo
 * grande (cientos de MB) cada filtro gastaria esa memoria por separado. */
#define MODEL_CACHE 8
static pthread_mutex_t model_mtx = PTHREAD_MUTEX_INITIALIZER;
static struct {
	char *path;
	VoskModel *model;
	int refs;
} model_cache[MODEL_CACHE];

static VoskModel *model_acquire(const char *path)
{
	VoskModel *m = NULL;
	pthread_mutex_lock(&model_mtx);
	for (int i = 0; i < MODEL_CACHE && !m; i++)
		if (model_cache[i].model && strcmp(model_cache[i].path, path) == 0) {
			model_cache[i].refs++;
			m = model_cache[i].model;
		}
	pthread_mutex_unlock(&model_mtx);
	if (m)
		return m;

	/* cargar tarda unos segundos: fuera del cerrojo, para no bloquear a
	 * otras fuentes que se crean o se borran mientras tanto */
	VoskModel *nm = vosk_model_new(path);
	if (!nm)
		return NULL;
	pthread_mutex_lock(&model_mtx);
	for (int i = 0; i < MODEL_CACHE && !m; i++)
		if (model_cache[i].model && strcmp(model_cache[i].path, path) == 0) {
			model_cache[i].refs++; /* otra fuente lo cargo a la vez */
			m = model_cache[i].model;
		}
	if (!m) {
		m = nm;
		nm = NULL;
		for (int i = 0; i < MODEL_CACHE; i++)
			if (!model_cache[i].model) {
				model_cache[i].path = bstrdup(path);
				model_cache[i].model = m;
				model_cache[i].refs = 1;
				break;
			}
	}
	pthread_mutex_unlock(&model_mtx);
	if (nm)
		vosk_model_free(nm);
	return m;
}

static void model_release(VoskModel *m)
{
	bool cached = false;
	if (!m)
		return;
	pthread_mutex_lock(&model_mtx);
	for (int i = 0; i < MODEL_CACHE; i++)
		if (model_cache[i].model == m) {
			cached = true;
			if (--model_cache[i].refs == 0) {
				vosk_model_free(m);
				bfree(model_cache[i].path);
				model_cache[i].path = NULL;
				model_cache[i].model = NULL;
			}
			break;
		}
	if (!cached) /* la cache estaba llena: era solo de este filtro */
		vosk_model_free(m);
	pthread_mutex_unlock(&model_mtx);
}

static void load_model(struct censortron *ct)
{
	char *mp;
	pthread_mutex_lock(&ct->set_mtx);
	mp = bstrdup(ct->model_path);
	ct->reload_model = false;
	pthread_mutex_unlock(&ct->set_mtx);

	if (ct->model && ct->loaded_model_path && mp &&
	    strcmp(mp, ct->loaded_model_path) == 0) {
		bfree(mp);
		return;
	}
	if (ct->rec) {
		vosk_recognizer_free(ct->rec);
		ct->rec = NULL;
	}
	if (ct->rec_win) {
		vosk_recognizer_free(ct->rec_win);
		ct->rec_win = NULL;
	}
	if (ct->model) {
		model_release(ct->model);
		ct->model = NULL;
	}
	bfree(ct->loaded_model_path);
	ct->loaded_model_path = mp;
	if (!mp || !*mp) {
		blog(LOG_WARNING, "[Censortron] no hay modelo de voz configurado");
		return;
	}
	ct->model = model_acquire(mp);
	if (!ct->model) {
		blog(LOG_ERROR,
		     "[Censortron] no se pudo cargar el modelo de voz en '%s'. "
		     "Revisa la guia de instalacion.",
		     mp);
		return;
	}
	blog(LOG_INFO, "[Censortron] modelo de voz cargado: %s", mp);
	check_vocabulary(ct);
}

static void new_recognizer(struct censortron *ct)
{
	bool fast;
	if (ct->rec)
		vosk_recognizer_free(ct->rec);
	if (ct->rec_win)
		vosk_recognizer_free(ct->rec_win);
	ct->rec = NULL;
	ct->rec_win = NULL;
	ct->fed16 = 0;
	ct->win_fed = 0;
	ct->win_pos = 0;
	ct->next_win = 0;
	memset(ct->win, 0, sizeof(ct->win));
	memset(ct->counted, 0, sizeof(ct->counted));
	if (!ct->model)
		return;
	ct->rec = vosk_recognizer_new(ct->model, (float)REC_RATE);
	if (ct->rec) {
		vosk_recognizer_set_words(ct->rec, 1);
		vosk_recognizer_set_partial_words(ct->rec, 1);
	}
	pthread_mutex_lock(&ct->set_mtx);
	fast = ct->fast;
	pthread_mutex_unlock(&ct->set_mtx);
	if (fast) {
		ct->rec_win = vosk_recognizer_new(ct->model, (float)REC_RATE);
		if (ct->rec_win)
			vosk_recognizer_set_words(ct->rec_win, 1);
	}
	/* el reconocedor cuenta el tiempo desde que se crea: el origen pasa a
	 * ser la muestra que corresponde a lo que haya en la cola ahora */
	pthread_mutex_lock(&ct->q_mtx);
	ct->rec_origin += (uint64_t)((double)(ct->q_in_samples16 - ct->q_count) *
				     ct->sample_rate / REC_RATE);
	ct->q_in_samples16 = ct->q_count;
	ct->rec_reset = false;
	pthread_mutex_unlock(&ct->q_mtx);
}

static void *rec_thread(void *data)
{
	struct censortron *ct = data;
	int16_t chunk[REC_CHUNK];

	os_set_thread_name("censortron-voz");
	vosk_set_log_level(-1);
	load_model(ct);
	load_lists(ct, true);
	new_recognizer(ct);

	while (!ct->stop) {
		uint64_t now = os_gettime_ns();
		size_t got = 0;
		bool reset;

		os_event_timedwait(ct->wake, 50);
		if (ct->stop)
			break;

		if (ct->reload_model) {
			load_model(ct);
			new_recognizer(ct);
		}
		if (ct->reload_lists || now - ct->last_check_ns > 2000000000ULL) {
			load_lists(ct, false);
			ct->last_check_ns = now;
		}

		pthread_mutex_lock(&ct->q_mtx);
		reset = ct->rec_reset;
		pthread_mutex_unlock(&ct->q_mtx);
		if (reset)
			new_recognizer(ct);

		for (;;) {
			size_t pending;
			pthread_mutex_lock(&ct->q_mtx);
			got = ct->q_count < REC_CHUNK ? ct->q_count : REC_CHUNK;
			for (size_t i = 0; i < got; i++)
				chunk[i] = ct->queue[(ct->q_head + i) % REC_QUEUE_LEN];
			ct->q_head = (ct->q_head + got) % REC_QUEUE_LEN;
			ct->q_count -= got;
			pending = ct->q_count;
			pthread_mutex_unlock(&ct->q_mtx);
			if (!got)
				break;
			if (!ct->rec)
				continue; /* sin modelo: se descarta */

			if (pending > REC_RATE && !ct->warned_lag) {
				blog(LOG_WARNING,
				     "[Censortron] el reconocedor va con retraso; "
				     "el equipo puede ir justo de CPU");
				ct->warned_lag = true;
			}
			if (vosk_recognizer_accept_waveform_s(ct->rec, chunk,
							      (int)got) == 1)
				process_json(ct, vosk_recognizer_result(ct->rec), true);
			else
				process_json(ct, vosk_recognizer_partial_result(ct->rec),
					     false);
			feed_window(ct, chunk, got);
		}
	}
	return NULL;
}

/* ---------- audio ---------- */

static void push_to_recognizer(struct censortron *ct, const float *mono,
			       uint32_t frames)
{
	uint8_t *out[MAX_AV_PLANES] = {0};
	uint32_t out_frames = 0;
	uint64_t ts = 0;
	const uint8_t *in[MAX_AV_PLANES] = {(const uint8_t *)mono};

	if (!ct->resampler) {
		struct resample_info src = {ct->sample_rate, AUDIO_FORMAT_FLOAT_PLANAR,
					    SPEAKERS_MONO};
		struct resample_info dst = {REC_RATE, AUDIO_FORMAT_16BIT,
					    SPEAKERS_MONO};
		ct->resampler = audio_resampler_create(&dst, &src);
		if (!ct->resampler)
			return;
	}
	if (!audio_resampler_resample(ct->resampler, out, &out_frames, &ts, in,
				      frames))
		return;

	const int16_t *s = (const int16_t *)out[0];
	pthread_mutex_lock(&ct->q_mtx);
	if (ct->q_count + out_frames > REC_QUEUE_LEN) {
		/* el reconocedor no da abasto: vaciar y reiniciar */
		ct->q_count = 0;
		ct->rec_reset = true;
	}
	for (uint32_t i = 0; i < out_frames; i++) {
		size_t pos = (ct->q_head + ct->q_count) % REC_QUEUE_LEN;
		ct->queue[pos] = s[i];
		ct->q_count++;
	}
	ct->q_in_samples16 += out_frames;
	pthread_mutex_unlock(&ct->q_mtx);
	os_event_signal(ct->wake);
}

static struct obs_audio_data *ct_filter_audio(void *data,
					      struct obs_audio_data *audio)
{
	struct censortron *ct = data;
	float *planes[CORE_MAX_CH] = {0};
	uint32_t frames = audio->frames;

	if (!frames)
		return audio;

	pthread_mutex_lock(&ct->core_mtx);
	if (!ct->core_ready || ct->core.delay_frames != ct->want_delay_frames) {
		/* (re)inicio del bufer: el directo se queda en silencio el tiempo
		 * del retardo */
		if (ct->core_ready) {
			struct censor_core old = ct->core;
			core_init(&ct->core, ct->sample_rate, ct->channels,
				  ct->want_delay_frames);
			ct->core.in_pos = old.in_pos;
			ct->core.tapado = old.tapado;
			ct->core.tone_hz = old.tone_hz;
			ct->core.volume = old.volume;
			ct->core.sound = old.sound;
			ct->core.active = old.active;
			core_free(&old);
		} else {
			core_init(&ct->core, ct->sample_rate, ct->channels,
				  ct->want_delay_frames);
		}
		ct->core_ready = true;
	}
	pthread_mutex_unlock(&ct->core_mtx);

	for (int ch = 0; ch < ct->channels; ch++)
		planes[ch] = (float *)audio->data[ch];

	/* mezcla mono para el reconocedor, antes de tocar el audio */
	if (ct->mono_cap < frames) {
		ct->mono = brealloc(ct->mono, frames * sizeof(float));
		ct->mono_cap = frames;
	}
	for (uint32_t i = 0; i < frames; i++) {
		float acc = 0.0f;
		int n = 0;
		for (int ch = 0; ch < ct->channels; ch++) {
			if (planes[ch]) {
				acc += planes[ch][i];
				n++;
			}
		}
		ct->mono[i] = n ? acc / (float)n : 0.0f;
	}
	if (ct->thread_ok)
		push_to_recognizer(ct, ct->mono, frames);

	pthread_mutex_lock(&ct->core_mtx);
	core_process(&ct->core, planes, frames);
	pthread_mutex_unlock(&ct->core_mtx);
	return audio;
}

/* ---------- ajustes ---------- */

static void ct_update(void *data, obs_data_t *settings)
{
	struct censortron *ct = data;
	int delay_ms = (int)obs_data_get_int(settings, S_DELAY);
	int tapado = (int)obs_data_get_int(settings, S_TAPADO);
	double vol_db = obs_data_get_double(settings, S_VOLUME);
	const char *sound = obs_data_get_string(settings, S_SOUND);
	const char *list = obs_data_get_string(settings, S_LIST);
	const char *white = obs_data_get_string(settings, S_WHITE);
	const char *model = obs_data_get_string(settings, S_MODEL);
	float *snd = NULL;
	size_t snd_frames = 0;
	int snd_ch = 0;

	if (delay_ms < 0)
		delay_ms = 0;
	if (sonido_serie(tapado)) {
		char *path = obs_module_file(sonido_serie(tapado));
		if (!path || !wav_load(path, ct->sample_rate, &snd, &snd_frames,
				       &snd_ch))
			blog(LOG_WARNING,
			     "[Censortron] falta el sonido de serie '%s'; "
			     "se usara el pitido",
			     sonido_serie(tapado));
		bfree(path);
		tapado = TAPADO_AUDIO;
	} else if (tapado == TAPADO_AUDIO && sound && *sound) {
		if (!wav_load(sound, ct->sample_rate, &snd, &snd_frames, &snd_ch))
			blog(LOG_WARNING,
			     "[Censortron] no se pudo leer el audio '%s' (usa .wav); "
			     "se usara el pitido",
			     sound);
	}

	pthread_mutex_lock(&ct->set_mtx);
	ct->sens = (int)obs_data_get_int(settings, S_SENS);
	if (ct->fast != obs_data_get_bool(settings, S_FAST)) {
		ct->fast = obs_data_get_bool(settings, S_FAST);
		pthread_mutex_lock(&ct->q_mtx);
		ct->rec_reset = true;
		pthread_mutex_unlock(&ct->q_mtx);
	}
	ct->pre_s = obs_data_get_int(settings, S_PRE) / 1000.0;
	ct->post_s = obs_data_get_int(settings, S_POST) / 1000.0;
	if (!ct->list_path || strcmp(ct->list_path, list) != 0 ||
	    !ct->white_path || strcmp(ct->white_path, white) != 0)
		ct->reload_lists = true;
	if (!ct->model_path || strcmp(ct->model_path, model) != 0)
		ct->reload_model = true;
	bfree(ct->list_path);
	bfree(ct->white_path);
	bfree(ct->model_path);
	ct->list_path = bstrdup(list);
	ct->white_path = bstrdup(white);
	ct->model_path = bstrdup(model);
	pthread_mutex_unlock(&ct->set_mtx);

	pthread_mutex_lock(&ct->core_mtx);
	ct->want_delay_frames =
		(size_t)((uint64_t)delay_ms * ct->sample_rate / 1000);
	if (!ct->core_ready) {
		core_init(&ct->core, ct->sample_rate, ct->channels,
			  ct->want_delay_frames);
		ct->core_ready = true;
	}
	ct->core.tone_hz = (float)obs_data_get_int(settings, S_TONE);
	ct->core.volume = (float)pow(10.0, vol_db / 20.0);
	free(ct->core.sound.data);
	ct->core.sound.data = snd;
	ct->core.sound.frames = snd_frames;
	ct->core.sound.channels = snd_ch;
	ct->core.tapado = (tapado == TAPADO_AUDIO && !snd) ? TAPADO_PITIDO
							   : tapado;
	pthread_mutex_unlock(&ct->core_mtx);

	os_event_signal(ct->wake);
}

static void ct_defaults(obs_data_t *s)
{
	char *list = default_list_path("palabras.txt");
	char *white = default_list_path("palabras_seguras.txt");
	char *model = obs_module_file("modelo-es");

	obs_data_set_default_bool(s, S_FAST, true);
	obs_data_set_default_int(s, S_DELAY, 1500);
	obs_data_set_default_int(s, S_SENS, SENS_MEDIA);
	obs_data_set_default_int(s, S_PRE, 80);
	obs_data_set_default_int(s, S_POST, 60);
	obs_data_set_default_int(s, S_TAPADO, TAPADO_PITIDO);
	obs_data_set_default_int(s, S_TONE, 1000);
	obs_data_set_default_double(s, S_VOLUME, -10.0);
	obs_data_set_default_string(s, S_LIST, list ? list : "");
	obs_data_set_default_string(s, S_WHITE, white ? white : "");
	obs_data_set_default_string(s, S_MODEL, model ? model : "");
	bfree(list);
	bfree(white);
	bfree(model);
}

static bool tapado_changed(obs_properties_t *props, obs_property_t *p,
			   obs_data_t *s)
{
	int t = (int)obs_data_get_int(s, S_TAPADO);
	UNUSED_PARAMETER(p);
	obs_property_set_visible(obs_properties_get(props, S_TONE),
				 t == TAPADO_PITIDO);
	obs_property_set_visible(obs_properties_get(props, S_SOUND),
				 t == TAPADO_AUDIO);
	obs_property_set_visible(obs_properties_get(props, S_VOLUME),
				 t != TAPADO_SILENCIO);
	obs_property_set_visible(obs_properties_get(props, "escuchar"),
				 t != TAPADO_SILENCIO);
	return true;
}

/* ---------- escuchar el sonido elegido (solo en este equipo) ---------- */

/* Pitido de prueba de 0,6 s en un .wav temporal, para poder oirlo con el
 * mismo reproductor que los demas sonidos. */
static char *write_test_beep(int hz)
{
	char *path = obs_module_config_path("prueba-pitido.wav");
	char *dir = obs_module_config_path("");
	const uint32_t rate = 44100, n = rate * 6 / 10;
	FILE *f;
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	f = path ? ct_fopen(path, "wb") : NULL;
	if (!f) {
		bfree(path);
		return NULL;
	}
	uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E',
			 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0};
	uint32_t v;
#define PUT32(o, x) (v = (x), h[o] = v & 255, h[o + 1] = (v >> 8) & 255, \
		     h[o + 2] = (v >> 16) & 255, h[o + 3] = v >> 24)
	PUT32(4, 36 + n * 2);
	PUT32(24, rate);
	PUT32(28, rate * 2);
	h[32] = 2;
	h[34] = 16;
	memcpy(h + 36, "data", 4);
	PUT32(40, n * 2);
#undef PUT32
	fwrite(h, 1, sizeof(h), f);
	for (uint32_t i = 0; i < n; i++) {
		double env = 1.0, fade = rate * 0.005;
		if (i < fade)
			env = i / fade;
		else if (n - i < fade)
			env = (n - i) / fade;
		int16_t s = (int16_t)(env * 0.3 * 32767.0 *
				      sin(2.0 * M_PI * hz * i / rate));
		uint8_t b[2] = {(uint8_t)(s & 255), (uint8_t)((s >> 8) & 255)};
		fwrite(b, 1, 2, f);
	}
	fclose(f);
	return path;
}

#ifndef _WIN32
static void *reap_child(void *arg)
{
	pid_t pid = (pid_t)(intptr_t)arg;
	waitpid(pid, NULL, 0);
	return NULL;
}

static bool spawn_player(const char *prog, const char *path)
{
	char *argv[] = {(char *)prog, (char *)path, NULL};
	pid_t pid;
	pthread_t t;
	if (posix_spawnp(&pid, prog, NULL, NULL, argv, environ) != 0)
		return false;
	if (pthread_create(&t, NULL, reap_child, (void *)(intptr_t)pid) == 0)
		pthread_detach(t);
	return true;
}
#endif

/* Reproduce un .wav por la salida de sonido del sistema, no por OBS: no
 * llega al directo ni a la grabacion. */
static void play_preview(const char *path)
{
	if (!path || !*path || !os_file_exists(path))
		return;
#ifdef _WIN32
	wchar_t *w = NULL;
	if (os_utf8_to_wcs_ptr(path, 0, &w) && w) {
		PlaySoundW(w, NULL, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
		bfree(w);
	}
#elif defined(__APPLE__)
	spawn_player("/usr/bin/afplay", path);
#else
	/* PulseAudio/PipeWire, PipeWire puro o ALSA, lo que haya */
	if (!spawn_player("paplay", path) && !spawn_player("pw-play", path))
		spawn_player("aplay", path);
#endif
}

static bool listen_clicked(obs_properties_t *props, obs_property_t *p,
			   void *data)
{
	struct censortron *ct = data;
	obs_data_t *s = obs_source_get_settings(ct->ctx);
	int t = (int)obs_data_get_int(s, S_TAPADO);
	char *path = NULL;
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);

	if (sonido_serie(t))
		path = obs_module_file(sonido_serie(t));
	else if (t == TAPADO_AUDIO)
		path = bstrdup(obs_data_get_string(s, S_SOUND));
	else if (t == TAPADO_PITIDO)
		path = write_test_beep((int)obs_data_get_int(s, S_TONE));
	play_preview(path);
	bfree(path);
	obs_data_release(s);
	return false;
}

static bool reload_clicked(obs_properties_t *props, obs_property_t *p,
			   void *data)
{
	struct censortron *ct = data;
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	pthread_mutex_lock(&ct->set_mtx);
	ct->reload_lists = true;
	pthread_mutex_unlock(&ct->set_mtx);
	os_event_signal(ct->wake);
	return false;
}


/* ---------- palabras censuradas (.txt) ---------- */

static int stat_cmp(const void *a, const void *b)
{
	const struct word_stat *x = a, *y = b;
	if (x->count != y->count)
		return x->count < y->count ? 1 : -1;
	return strcmp(x->heard, y->heard);
}

#ifdef _WIN32
#define NL "\r\n"
#else
#define NL "\n"
#endif

static bool write_stats(struct censortron *ct, const char *path)
{
	FILE *f = ct_fopen(path, "wb");
	if (!f)
		return false;
	pthread_mutex_lock(&ct->stats_mtx);
	size_t n = ct->stats_n;
	uint64_t total = ct->stats_total;
	struct word_stat *copy = n ? bmemdup(ct->stats, n * sizeof(*copy)) : NULL;
	pthread_mutex_unlock(&ct->stats_mtx);
	if (n)
		qsort(copy, n, sizeof(*copy), stat_cmp);

	obs_source_t *parent = obs_filter_get_parent(ct->ctx);
	const char *src = parent ? obs_source_get_name(parent) : NULL;
	char when[64] = "";
	time_t now = time(NULL);
	struct tm *lt = localtime(&now);
	if (lt)
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M", lt);

	fprintf(f, "%s" NL, T_("Palabras.Titulo"));
	if (src && *src)
		fprintf(f, "%s: %s" NL, T_("Palabras.Fuente"), src);
	fprintf(f, "%s: %s" NL, T_("Palabras.Fecha"), when);
	fprintf(f, "%s: ", T_("Palabras.Sesion"));
	fprintf(f, T_("Palabras.Resumen"), (unsigned long long)total, (unsigned long long)n);
	fprintf(f, NL NL);
	if (!n) {
		fprintf(f, "%s" NL, T_("Palabras.Ninguna"));
	} else {
		fprintf(f, "%6s  %s" NL, T_("Palabras.Veces"), T_("Palabras.Palabra"));
		for (size_t i = 0; i < n; i++) {
			fprintf(f, "%6u  %s", copy[i].count, copy[i].heard);
			char a[96], b[96];
			censura_normalize(copy[i].heard, a, sizeof(a));
			censura_normalize(copy[i].entry, b, sizeof(b));
			if (strcmp(a, b) != 0)
				fprintf(f, "   (%s: %s)", T_("Palabras.Parecida"), copy[i].entry);
			fprintf(f, NL);
		}
	}
	fprintf(f, NL "%s" NL, T_("Palabras.Consejo"));
	fprintf(f, NL "Censortron %s by DarthPoti" NL, CENSORTRON_VERSION);
	bool ok = fclose(f) == 0;
	bfree(copy);
	return ok;
}

/* pone al dia los textos del grupo "Palabras censuradas" (la ventana de
 * propiedades se redibuja con este mismo objeto al devolver true) */
static void words_refresh(obs_properties_t *props, struct censortron *ct)
{
	uint64_t total = 0, n = 0;
	char *saved = NULL;
	if (ct) {
		pthread_mutex_lock(&ct->stats_mtx);
		total = ct->stats_total;
		n = ct->stats_n;
		saved = ct->stats_saved ? bstrdup(ct->stats_saved) : NULL;
		pthread_mutex_unlock(&ct->stats_mtx);
	}
	struct dstr t = {0};
	dstr_printf(&t, T_("Palabras.Resumen"), (unsigned long long)total, (unsigned long long)n);
	obs_property_t *p = obs_properties_get(props, "palabras_info");
	if (p)
		obs_property_set_long_description(p, t.array);
	p = obs_properties_get(props, "palabras_guardado");
	if (p) {
		obs_property_set_long_description(p, saved ? saved : "");
		obs_property_set_visible(p, saved != NULL);
	}
	dstr_free(&t);
	bfree(saved);
}

static bool save_words_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	struct censortron *ct = data;
	UNUSED_PARAMETER(p);
	char name[96], when[32] = "";
	time_t now = time(NULL);
	struct tm *lt = localtime(&now);
	if (lt)
		strftime(when, sizeof(when), "%Y-%m-%d_%H-%M", lt);
	snprintf(name, sizeof(name), "%s-%s.txt", T_("Palabras.Archivo"), when);

	char path[1024];
	if (!censortron_save_dialog(T_("Palabras.Guardar"), name, T_("FiltroTxt"), path, sizeof(path))) {
		if (censortron_qt_available())
			return false; /* el usuario ha cancelado */
		/* sin ventana de Qt: a la carpeta de configuracion del plugin */
		char *dir = obs_module_config_path("");
		char *fallback = obs_module_config_path(name);
		if (dir)
			os_mkdirs(dir);
		bfree(dir);
		if (!fallback)
			return false;
		snprintf(path, sizeof(path), "%s", fallback);
		bfree(fallback);
	}
	/* por si la ventana no pone la extension */
	size_t l = strlen(path);
	if ((l < 4 || astrcmpi(path + l - 4, ".txt") != 0) && l + 4 < sizeof(path))
		strcat(path, ".txt");
	bool ok = write_stats(ct, path);
	blog(ok ? LOG_INFO : LOG_WARNING, "[Censortron] palabras censuradas %s: %s",
	     ok ? "guardadas en" : "NO se pudieron guardar en", path);
	pthread_mutex_lock(&ct->stats_mtx);
	bfree(ct->stats_saved);
	ct->stats_saved = ok ? bstrdup(path) : NULL;
	pthread_mutex_unlock(&ct->stats_mtx);
	words_refresh(props, ct);
	return true;
}

static bool reset_words_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	struct censortron *ct = data;
	UNUSED_PARAMETER(p);
	pthread_mutex_lock(&ct->stats_mtx);
	ct->stats_n = 0;
	ct->stats_total = 0;
	bfree(ct->stats_saved);
	ct->stats_saved = NULL;
	pthread_mutex_unlock(&ct->stats_mtx);
	words_refresh(props, ct);
	return true;
}

static void add_words_group(obs_properties_t *props, struct censortron *ct)
{
	obs_properties_t *g = obs_properties_create();
	obs_property_t *p;
	obs_properties_add_text(g, "palabras_info", T_("Palabras.Sesion"), OBS_TEXT_INFO);
	p = obs_properties_add_button(g, "palabras_guardar", T_("Palabras.Guardar"), save_words_clicked);
	obs_property_set_long_description(p, T_("Palabras.Ayuda"));
	obs_properties_add_button(g, "palabras_reiniciar", T_("Palabras.Reiniciar"), reset_words_clicked);
	obs_properties_add_text(g, "palabras_guardado", T_("Palabras.Guardado"), OBS_TEXT_INFO);
	obs_properties_add_group(props, "palabras", T_("Palabras.Grupo"), OBS_GROUP_NORMAL, g);
	words_refresh(props, ct);
}

static obs_properties_t *ct_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p;

	censortron_add_info(props, T_("Info"));

	p = obs_properties_add_int_slider(props, S_DELAY, T_("Retardo"), 500,
					  5000, 50);
	obs_property_int_set_suffix(p, " ms");
	obs_property_set_long_description(p, T_("Retardo.Ayuda"));

	p = obs_properties_add_bool(props, S_FAST, T_("DetectorRapido"));
	obs_property_set_long_description(p, T_("DetectorRapido.Ayuda"));

	p = obs_properties_add_list(props, S_SENS, T_("Sensibilidad"),
				    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Sensibilidad.Baja"), SENS_BAJA);
	obs_property_list_add_int(p, T_("Sensibilidad.Media"), SENS_MEDIA);
	obs_property_list_add_int(p, T_("Sensibilidad.Alta"), SENS_ALTA);

	p = obs_properties_add_int(props, S_PRE, T_("MargenAntes"), 0, 400, 10);
	obs_property_int_set_suffix(p, " ms");
	p = obs_properties_add_int(props, S_POST, T_("MargenDespues"), 0, 400,
				   10);
	obs_property_int_set_suffix(p, " ms");

	p = obs_properties_add_list(props, S_TAPADO, T_("Tapado"),
				    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Tapado.Pitido"), TAPADO_PITIDO);
	obs_property_list_add_int(p, T_("Tapado.Audio"), TAPADO_AUDIO);
	obs_property_list_add_int(p, T_("Tapado.Silencio"), TAPADO_SILENCIO);
	for (size_t i = 0; i < N_SONIDOS_SERIE; i++)
		obs_property_list_add_int(p, T_(SONIDOS_SERIE[i].text),
					  SONIDOS_SERIE[i].id);
	obs_property_set_modified_callback(p, tapado_changed);

	p = obs_properties_add_int_slider(props, S_TONE, T_("Tono"), 300, 3000,
					  50);
	obs_property_int_set_suffix(p, " Hz");
	obs_properties_add_path(props, S_SOUND, T_("ArchivoAudio"),
				OBS_PATH_FILE, T_("FiltroWav"), NULL);
	p = obs_properties_add_float_slider(props, S_VOLUME, T_("Volumen"),
					    -40.0, 0.0, 0.5);
	obs_property_float_set_suffix(p, " dB");
	p = obs_properties_add_button(props, "escuchar", T_("Escuchar"),
				      listen_clicked);
	obs_property_set_long_description(p, T_("Escuchar.Ayuda"));

	obs_properties_add_path(props, S_LIST, T_("ListaPalabras"),
				OBS_PATH_FILE, T_("FiltroTxt"), NULL);
	obs_properties_add_path(props, S_WHITE, T_("ListaBlanca"),
				OBS_PATH_FILE, T_("FiltroTxt"), NULL);
	obs_properties_add_button(props, "recargar", T_("RecargarListas"),
				  reload_clicked);
	obs_properties_add_path(props, S_MODEL, T_("Modelo"),
				OBS_PATH_DIRECTORY, NULL, NULL);
	add_words_group(props, data);
	return props;
}

/* ---------- atajos de teclado ---------- */

static bool hk_on(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk,
		  bool pressed)
{
	struct censortron *ct = data;
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hk);
	if (!pressed)
		return false;
	pthread_mutex_lock(&ct->core_mtx);
	bool changed = !ct->core.active;
	ct->core.active = true;
	pthread_mutex_unlock(&ct->core_mtx);
	if (changed)
		blog(LOG_INFO, "[Censortron] censura activada");
	return changed;
}

static bool hk_off(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk,
		   bool pressed)
{
	struct censortron *ct = data;
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hk);
	if (!pressed)
		return false;
	pthread_mutex_lock(&ct->core_mtx);
	bool changed = ct->core.active;
	ct->core.active = false;
	pthread_mutex_unlock(&ct->core_mtx);
	if (changed)
		blog(LOG_INFO, "[Censortron] censura en pausa");
	return changed;
}

/* ---------- ciclo de vida ---------- */

static void *ct_create(obs_data_t *settings, obs_source_t *source)
{
	struct censortron *ct = bzalloc(sizeof(*ct));
	ct->ctx = source;
	ct->sample_rate = audio_output_get_sample_rate(obs_get_audio());
	ct->channels = (int)audio_output_get_channels(obs_get_audio());
	if (ct->channels > CORE_MAX_CH)
		ct->channels = CORE_MAX_CH;
	ct->queue = bzalloc(REC_QUEUE_LEN * sizeof(int16_t));
	pthread_mutex_init(&ct->core_mtx, NULL);
	pthread_mutex_init(&ct->q_mtx, NULL);
	pthread_mutex_init(&ct->set_mtx, NULL);
	pthread_mutex_init(&ct->stats_mtx, NULL);
	os_event_init(&ct->wake, OS_EVENT_TYPE_AUTO);
	ct->list_mtime = ct->white_mtime = -2;

	ct_update(ct, settings);
	ct->reload_lists = false;
	ct->reload_model = false;

	ct->thread_ok = pthread_create(&ct->thread, NULL, rec_thread, ct) == 0;
	if (!ct->thread_ok)
		blog(LOG_ERROR, "[Censortron] no se pudo crear el hilo de voz");

	ct->hotkeys = obs_hotkey_pair_register_source(
		source, "censortron.activar", T_("Atajo.Activar"),
		"censortron.pausar", T_("Atajo.Pausar"), hk_on, hk_off, ct, ct);
	return ct;
}

static void ct_destroy(void *data)
{
	struct censortron *ct = data;
	obs_hotkey_pair_unregister(ct->hotkeys);
	if (ct->thread_ok) {
		ct->stop = true;
		os_event_signal(ct->wake);
		pthread_join(ct->thread, NULL);
	}
	if (ct->rec)
		vosk_recognizer_free(ct->rec);
	if (ct->rec_win)
		vosk_recognizer_free(ct->rec_win);
	if (ct->model)
		model_release(ct->model);
	censura_list_free(&ct->list);
	censura_list_free(&ct->white);
	if (ct->resampler)
		audio_resampler_destroy(ct->resampler);
	free(ct->core.sound.data);
	core_free(&ct->core);
	os_event_destroy(ct->wake);
	pthread_mutex_destroy(&ct->core_mtx);
	pthread_mutex_destroy(&ct->q_mtx);
	pthread_mutex_destroy(&ct->set_mtx);
	pthread_mutex_destroy(&ct->stats_mtx);
	bfree(ct->stats);
	bfree(ct->stats_saved);
	bfree(ct->mono);
	bfree(ct->queue);
	bfree(ct->list_path);
	bfree(ct->white_path);
	bfree(ct->model_path);
	bfree(ct->loaded_model_path);
	bfree(ct);
}

struct obs_source_info censortron_audio_info = {
	.id = "censortron_audio_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_AUDIO,
	.get_name = ct_get_name,
	.create = ct_create,
	.destroy = ct_destroy,
	.update = ct_update,
	.get_defaults = ct_defaults,
	.get_properties = ct_properties,
	.filter_audio = ct_filter_audio,
};
