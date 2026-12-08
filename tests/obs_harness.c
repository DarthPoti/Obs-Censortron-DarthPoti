/* Censortron by DarthPoti - prueba con libobs real (Linux, sin interfaz)
 * Carga el modulo, aplica el filtro de audio a una fuente de prueba que
 * emite un tono y mide el retardo real a la salida.
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include "../src/wav.h"

static volatile int censored_logs = 0;
static float *wav_data = NULL;
static size_t wav_frames = 0;

static void log_handler(int lvl, const char *fmt, va_list args, void *p)
{
	char buf[4096];
	(void)p;
	vsnprintf(buf, sizeof(buf), fmt, args);
	if (strstr(buf, "[Censortron] censurada"))
		censored_logs++;
	if (lvl <= LOG_INFO && (strstr(buf, "Censortron") || strstr(buf, "VoskAPI")))
		printf("%s\n", buf);
}

static volatile long long first_nonzero_out = -1;
static volatile long long out_frames = 0;
static float *out_buf = NULL;
static size_t out_cap = 0;
static uint64_t start_ns;

/* fuente de prueba: silencio y, a partir de 1 s, un tono */
struct tsrc { obs_source_t *src; pthread_t th; volatile bool stop; };
static const char *ts_name(void *u) { (void)u; return "prueba"; }
static void *ts_thread(void *d)
{
	struct tsrc *t = d;
	float buf[480];
	uint64_t frame = 0;
	uint64_t ts = os_gettime_ns();
	while (!t->stop) {
		for (int i = 0; i < 480; i++, frame++) {
			if (wav_data)
				buf[i] = (frame >= 48000 && frame - 48000 < wav_frames) ? wav_data[frame - 48000] : 0.0f;
			else
				buf[i] = frame >= 48000 ? 0.5f * sinf(frame * 0.05f) : 0.0f;
		}
		struct obs_source_audio a = {0};
		a.data[0] = (uint8_t *)buf;
		a.frames = 480;
		a.speakers = SPEAKERS_MONO;
		a.format = AUDIO_FORMAT_FLOAT;
		a.samples_per_sec = 48000;
		a.timestamp = ts;
		obs_source_output_audio(t->src, &a);
		ts += 10000000;
		os_sleepto_ns(ts);
	}
	return NULL;
}
static void *ts_create(obs_data_t *s, obs_source_t *src)
{
	(void)s;
	struct tsrc *t = bzalloc(sizeof(*t));
	t->src = src;
	pthread_create(&t->th, NULL, ts_thread, t);
	return t;
}
static void ts_destroy(void *d)
{
	struct tsrc *t = d;
	t->stop = true;
	pthread_join(t->th, NULL);
	bfree(t);
}
static struct obs_source_info ts_info = {
	.id = "prueba_tono", .type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_AUDIO, .get_name = ts_name,
	.create = ts_create, .destroy = ts_destroy,
};

static void capture_cb(void *param, obs_source_t *source,
		       const struct audio_data *data, bool muted)
{
	(void)param; (void)source; (void)muted;
	const float *p = (const float *)data->data[0];
	for (uint32_t i = 0; i < data->frames; i++) {
		if (first_nonzero_out < 0 && fabsf(p[i]) > 0.01f)
			first_nonzero_out = out_frames + i;
	}
	if (out_buf) {
		for (uint32_t i = 0; i < data->frames && (size_t)out_frames + i < out_cap; i++)
			out_buf[out_frames + i] = p[i];
	}
	out_frames += data->frames;
}

int main(int argc, char **argv)
{
	if (argc < 3) { fprintf(stderr, "uso: harness modulo.so carpeta_data [modelo voz.wav]\n"); return 2; }
	bool e2e = argc >= 5;
	base_set_log_handler(log_handler, NULL);
	if (e2e) {
		int ch = 0;
		if (!wav_load(argv[4], 48000, &wav_data, &wav_frames, &ch) || ch != 1) { printf("WAV no valido (mono)\n"); return 1; }
		printf("voz de prueba: %.1f s\n", wav_frames / 48000.0);
	}
	if (!obs_startup("es-ES", NULL, NULL)) { printf("obs_startup fallo\n"); return 1; }
	struct obs_audio_info ai = {48000, SPEAKERS_STEREO};
	if (!obs_reset_audio(&ai)) { printf("obs_reset_audio fallo\n"); return 1; }
	obs_register_source(&ts_info);

	obs_module_t *mod = NULL;
	int r = obs_open_module(&mod, argv[1], argv[2]);
	if (r != MODULE_SUCCESS || !obs_init_module(mod)) { printf("no se pudo cargar el modulo (%d)\n", r); return 1; }
	printf("modulo cargado\n");

	obs_source_t *src = obs_source_create("prueba_tono", "tono", NULL, NULL);
	obs_data_t *fs = obs_data_create();
	obs_data_set_int(fs, "retardo_ms", getenv("DELAY") ? atoi(getenv("DELAY")) : 1500);
	if (getenv("FAST"))
		obs_data_set_bool(fs, "detector_rapido", atoi(getenv("FAST")) != 0);
	if (getenv("SENS"))
		obs_data_set_int(fs, "sensibilidad", atoi(getenv("SENS")));
	if (getenv("OUT_WAV")) {
		out_cap = (size_t)48000 * 120;
		out_buf = bzalloc(out_cap * sizeof(float));
	}
	obs_data_set_string(fs, "modelo", e2e ? argv[3] : "/no/existe");
	obs_source_t *filt = obs_source_create_private("censortron_audio_filter", "censura", fs);
	if (!filt) { printf("no se pudo crear el filtro\n"); return 1; }
	printf("filtro: %s\n", obs_source_get_display_name("censortron_audio_filter"));
	obs_source_filter_add(src, filt);
	obs_source_add_audio_capture_callback(src, capture_cb, NULL);
	obs_set_output_source(0, src);

	obs_properties_t *props = obs_source_properties(filt);
	int n = 0;
	for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p)) n++;
	printf("propiedades: %d\n", n);
	obs_properties_destroy(props);

	start_ns = os_gettime_ns();
	os_sleep_ms((e2e ? (unsigned)(4000 + wav_frames / 48) : 4000) + (getenv("DELAY") ? atoi(getenv("DELAY")) : 0));
	printf("muestras de salida: %lld, primer sonido en la muestra %lld\n", out_frames, first_nonzero_out);
	double delay_ms = first_nonzero_out >= 0 ? (first_nonzero_out - 48000) / 48.0 : -1;
	printf("retardo medido: %.1f ms (esperado 1500)\n", delay_ms);

	if (out_buf && getenv("OUT_WAV")) {
		FILE *f = fopen(getenv("OUT_WAV"), "wb");
		uint32_t n = (uint32_t)(out_frames < (long long)out_cap ? out_frames : (long long)out_cap);
		uint32_t v; uint16_t h;
		fwrite("RIFF", 1, 4, f); v = 36 + n * 4; fwrite(&v, 4, 1, f);
		fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
		h = 3; fwrite(&h, 2, 1, f); h = 1; fwrite(&h, 2, 1, f);
		v = 48000; fwrite(&v, 4, 1, f); v = 48000 * 4; fwrite(&v, 4, 1, f);
		h = 4; fwrite(&h, 2, 1, f); h = 32; fwrite(&h, 2, 1, f);
		fwrite("data", 1, 4, f); v = n * 4; fwrite(&v, 4, 1, f);
		fwrite(out_buf, 4, n, f); fclose(f);
	}
	if (getenv("WORDS_TXT")) {
		/* boton "Guardar lista de palabras censuradas" (sin ventana de
		 * OBS se guarda en la carpeta de configuracion del plugin) */
		obs_properties_t *pr = obs_source_properties(filt);
		obs_property_t *bt = obs_properties_get(pr, "palabras_guardar");
		printf("boton palabras: %s\n", bt ? "si" : "NO");
		if (bt)
			obs_property_button_clicked(bt, filt);
		obs_properties_destroy(pr);
	}
	obs_set_output_source(0, NULL);
	obs_source_remove_audio_capture_callback(src, capture_cb, NULL);
	obs_source_filter_remove(src, filt);
	obs_source_release(filt);
	obs_source_release(src);
	obs_data_release(fs);
	obs_shutdown();
	int want = getenv("DELAY") ? atoi(getenv("DELAY")) : 1500;
	bool ok = delay_ms > want - 50 && delay_ms < want + 100;
	if (e2e) {
		printf("palabras censuradas: %d\n", censored_logs);
		ok = ok && censored_logs >= 1;
	}
	printf(ok ? "PRUEBA OK\n" : "PRUEBA FALLIDA\n");
	return ok ? 0 : 1;
}
