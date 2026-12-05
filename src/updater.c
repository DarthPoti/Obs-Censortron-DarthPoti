/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Actualizador integrado: al abrir OBS (o desde Herramientas) consulta la
 * ultima version publicada en GitHub Releases. Si hay una nueva, lo avisa y
 * permite descargar el instalador, comprobar su huella SHA-256 y ejecutarlo.
 * El instalador pide cerrar OBS antes de sustituir los archivos.
 */
#include "updater.h"
#include "version.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

int censortron_version_compare(const char *a, const char *b)
{
	while (*a && !isdigit((unsigned char)*a))
		a++;
	while (*b && !isdigit((unsigned char)*b))
		b++;
	for (int i = 0; i < 4; i++) {
		long x = strtol(a, (char **)&a, 10);
		long y = strtol(b, (char **)&b, 10);
		if (x != y)
			return x < y ? -1 : 1;
		if (*a == '.')
			a++;
		if (*b == '.')
			b++;
		if (!*a && !*b)
			break;
	}
	return 0;
}

#ifdef _WIN32
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>

#define T_(s) obs_module_text(s)
#define MAX_DOWNLOAD (200 * 1024 * 1024)

static pthread_t upd_thread;
static volatile bool upd_running = false;
static bool upd_thread_valid = false;
static pthread_mutex_t upd_mtx = PTHREAD_MUTEX_INITIALIZER;

/* ---------- utilidades ---------- */

static wchar_t *to_wide(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = bmalloc(sizeof(wchar_t) * (n > 0 ? n : 1));
	if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n))
		w[0] = 0;
	return w;
}

static int msg_box(const char *text, UINT flags)
{
	wchar_t *wt = to_wide(text);
	wchar_t *wc = to_wide("Censortron by DarthPoti");
	int r = MessageBoxW(NULL, wt, wc, flags | MB_TOPMOST | MB_SETFOREGROUND);
	bfree(wt);
	bfree(wc);
	return r;
}

/* Descarga una URL https. Devuelve los datos (terminados en 0) o NULL. */
static char *http_get(const char *url, size_t *out_len)
{
	URL_COMPONENTS uc;
	wchar_t host[256], path[2048];
	wchar_t *wurl = to_wide(url);
	HINTERNET ses = NULL, con = NULL, req = NULL;
	char *buf = NULL;
	size_t len = 0, cap = 0;
	DWORD status = 0, sz = sizeof(status);
	bool ok = false;

	memset(&uc, 0, sizeof(uc));
	uc.dwStructSize = sizeof(uc);
	uc.lpszHostName = host;
	uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path;
	uc.dwUrlPathLength = 2048;
	if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS)
		goto fin;

	ses = WinHttpOpen(L"Censortron-Updater",
			  WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
			  WINHTTP_NO_PROXY_BYPASS, 0);
	if (!ses)
		goto fin;
	WinHttpSetTimeouts(ses, 10000, 10000, 15000, 30000);
	con = WinHttpConnect(ses, host, uc.nPort, 0);
	if (!con)
		goto fin;
	req = WinHttpOpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER,
				 WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
	if (!req)
		goto fin;
	WinHttpAddRequestHeaders(req, L"Accept: application/vnd.github+json, */*\r\n",
				 (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
	if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
				WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
	    !WinHttpReceiveResponse(req, NULL))
		goto fin;
	WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			    WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz,
			    WINHTTP_NO_HEADER_INDEX);
	if (status != 200)
		goto fin;
	for (;;) {
		DWORD avail = 0, got = 0;
		if (!WinHttpQueryDataAvailable(req, &avail))
			goto fin;
		if (!avail)
			break;
		if (len + avail + 1 > cap) {
			cap = (len + avail + 1) * 2;
			if (cap > MAX_DOWNLOAD)
				goto fin;
			buf = brealloc(buf, cap);
		}
		if (!WinHttpReadData(req, buf + len, avail, &got))
			goto fin;
		len += got;
	}
	if (!buf)
		buf = bzalloc(1);
	buf[len] = 0;
	ok = true;
fin:
	if (req)
		WinHttpCloseHandle(req);
	if (con)
		WinHttpCloseHandle(con);
	if (ses)
		WinHttpCloseHandle(ses);
	bfree(wurl);
	if (!ok) {
		bfree(buf);
		return NULL;
	}
	if (out_len)
		*out_len = len;
	return buf;
}

static bool sha256_hex(const char *data, size_t len, char out[65])
{
	BCRYPT_ALG_HANDLE alg = NULL;
	BCRYPT_HASH_HANDLE h = NULL;
	UCHAR digest[32];
	bool ok = false;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0)
		return false;
	if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0 &&
	    BCryptHashData(h, (PUCHAR)data, (ULONG)len, 0) == 0 &&
	    BCryptFinishHash(h, digest, 32, 0) == 0) {
		for (int i = 0; i < 32; i++)
			sprintf(out + i * 2, "%02x", digest[i]);
		out[64] = 0;
		ok = true;
	}
	if (h)
		BCryptDestroyHash(h);
	BCryptCloseAlgorithmProvider(alg, 0);
	return ok;
}

/* ---------- ajustes del actualizador ---------- */

static obs_data_t *load_cfg(void)
{
	char *path = obs_module_config_path("actualizaciones.json");
	obs_data_t *d = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	bfree(path);
	if (!d)
		d = obs_data_create();
	obs_data_set_default_bool(d, "comprobar_al_iniciar", true);
	return d;
}

static void save_cfg(obs_data_t *d)
{
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path("actualizaciones.json");
	if (dir)
		os_mkdirs(dir);
	if (path)
		obs_data_save_json_safe(d, path, "tmp", "bak");
	bfree(dir);
	bfree(path);
}

/* ---------- comprobacion ---------- */

struct release {
	char version[32];
	char notes[700];
	char installer_url[1024];
	char installer_name[256];
	char sums_url[1024];
};

static bool fetch_latest(struct release *rel)
{
	char *json = http_get("https://api.github.com/repos/" CENSORTRON_REPO
			      "/releases/latest", NULL);
	obs_data_t *d;
	obs_data_array_t *assets;
	bool ok = false;
	if (!json)
		return false;
	d = obs_data_create_from_json(json);
	bfree(json);
	if (!d)
		return false;
	memset(rel, 0, sizeof(*rel));
	snprintf(rel->version, sizeof(rel->version), "%s",
		 obs_data_get_string(d, "tag_name"));
	snprintf(rel->notes, sizeof(rel->notes), "%s",
		 obs_data_get_string(d, "body"));
	if (strlen(rel->notes) >= sizeof(rel->notes) - 1)
		strcpy(rel->notes + sizeof(rel->notes) - 5, "...");
	assets = obs_data_get_array(d, "assets");
	for (size_t i = 0; assets && i < obs_data_array_count(assets); i++) {
		obs_data_t *a = obs_data_array_item(assets, i);
		const char *name = obs_data_get_string(a, "name");
		const char *url = obs_data_get_string(a, "browser_download_url");
		size_t nl = strlen(name);
		if (nl >= 15 && strcmp(name + nl - 15, "-instalador.exe") == 0) {
			snprintf(rel->installer_url, sizeof(rel->installer_url), "%s", url);
			snprintf(rel->installer_name, sizeof(rel->installer_name), "%s", name);
		} else if (strcmp(name, "SHA256SUMS.txt") == 0) {
			snprintf(rel->sums_url, sizeof(rel->sums_url), "%s", url);
		}
		obs_data_release(a);
	}
	obs_data_array_release(assets);
	obs_data_release(d);
	ok = rel->version[0] && rel->installer_url[0] && rel->sums_url[0];
	return ok;
}

static void install(const struct release *rel)
{
	size_t len = 0;
	char *sums, *exe;
	char hash[65], *line;
	bool verified = false;
	struct dstr path = {0}, msg = {0};
	wchar_t tmp[MAX_PATH];

	sums = http_get(rel->sums_url, NULL);
	exe = sums ? http_get(rel->installer_url, &len) : NULL;
	if (!sums || !exe) {
		msg_box(T_("Update.ErrorDescarga"), MB_ICONERROR | MB_OK);
		goto fin;
	}
	/* SHA256SUMS.txt: "<hash>  <archivo>" por linea */
	if (sha256_hex(exe, len, hash)) {
		for (line = sums; line && *line;) {
			char *nl = strchr(line, '\n');
			if (nl)
				*nl = 0;
			if (strlen(line) > 66 && _strnicmp(line, hash, 64) == 0 &&
			    strstr(line + 64, rel->installer_name))
				verified = true;
			line = nl ? nl + 1 : NULL;
		}
	}
	if (!verified) {
		msg_box(T_("Update.ErrorHuella"), MB_ICONERROR | MB_OK);
		goto fin;
	}
	GetTempPathW(MAX_PATH, tmp);
	{
		char t8[MAX_PATH * 3];
		WideCharToMultiByte(CP_UTF8, 0, tmp, -1, t8, sizeof(t8), NULL, NULL);
		dstr_printf(&path, "%s%s", t8, rel->installer_name);
	}
	{
		wchar_t *wp = to_wide(path.array);
		HANDLE f = CreateFileW(wp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
				       FILE_ATTRIBUTE_NORMAL, NULL);
		DWORD written = 0;
		bool wok = f != INVALID_HANDLE_VALUE &&
			   WriteFile(f, exe, (DWORD)len, &written, NULL) &&
			   written == len;
		if (f != INVALID_HANDLE_VALUE)
			CloseHandle(f);
		if (!wok) {
			msg_box(T_("Update.ErrorDescarga"), MB_ICONERROR | MB_OK);
			bfree(wp);
			goto fin;
		}
		msg_box(T_("Update.Listo"), MB_ICONINFORMATION | MB_OK);
		/* el instalador pide permisos y espera a que se cierre OBS */
		ShellExecuteW(NULL, L"open", wp, L"/ACTUALIZAR", NULL, SW_SHOWNORMAL);
		bfree(wp);
		blog(LOG_INFO, "[Censortron] instalador %s verificado y abierto",
		     rel->installer_name);
	}
fin:
	bfree(sums);
	bfree(exe);
	dstr_free(&path);
	dstr_free(&msg);
}

static void *check_thread(void *param)
{
	bool manual = param != NULL;
	struct release rel;
	obs_data_t *cfg = load_cfg();

	os_set_thread_name("censortron-actualizador");
	if (!fetch_latest(&rel)) {
		blog(LOG_INFO, "[Censortron] no se pudo consultar si hay version nueva");
		if (manual)
			msg_box(T_("Update.ErrorConsulta"), MB_ICONWARNING | MB_OK);
		goto fin;
	}
	if (censortron_version_compare(rel.version, CENSORTRON_VERSION) <= 0) {
		blog(LOG_INFO, "[Censortron] version al dia (%s)", CENSORTRON_VERSION);
		if (manual)
			msg_box(T_("Update.AlDia"), MB_ICONINFORMATION | MB_OK);
		goto fin;
	}
	if (!manual && strcmp(obs_data_get_string(cfg, "omitir_version"),
			      rel.version) == 0)
		goto fin;

	{
		struct dstr m = {0};
		dstr_printf(&m, T_("Update.Hay"), rel.version, CENSORTRON_VERSION);
		if (rel.notes[0]) {
			dstr_cat(&m, "\n\n");
			dstr_cat(&m, T_("Update.Novedades"));
			dstr_cat(&m, "\n");
			dstr_cat(&m, rel.notes);
		}
		dstr_cat(&m, "\n\n");
		dstr_cat(&m, T_("Update.Opciones"));
		int r = msg_box(m.array, MB_ICONQUESTION | MB_YESNOCANCEL);
		dstr_free(&m);
		if (r == IDYES) {
			install(&rel);
		} else if (r == IDCANCEL) {
			obs_data_set_string(cfg, "omitir_version", rel.version);
			save_cfg(cfg);
		}
	}
fin:
	obs_data_release(cfg);
	pthread_mutex_lock(&upd_mtx);
	upd_running = false;
	pthread_mutex_unlock(&upd_mtx);
	return NULL;
}

static void start_check(bool manual)
{
	pthread_mutex_lock(&upd_mtx);
	if (upd_running) {
		pthread_mutex_unlock(&upd_mtx);
		return;
	}
	if (upd_thread_valid)
		pthread_join(upd_thread, NULL);
	upd_running = true;
	upd_thread_valid = pthread_create(&upd_thread, NULL, check_thread,
					  manual ? (void *)1 : NULL) == 0;
	if (!upd_thread_valid)
		upd_running = false;
	pthread_mutex_unlock(&upd_mtx);
}

static void menu_check(void *data)
{
	UNUSED_PARAMETER(data);
	start_check(true);
}

static void menu_toggle_auto(void *data)
{
	obs_data_t *cfg = load_cfg();
	bool on = !obs_data_get_bool(cfg, "comprobar_al_iniciar");
	UNUSED_PARAMETER(data);
	obs_data_set_bool(cfg, "comprobar_al_iniciar", on);
	save_cfg(cfg);
	obs_data_release(cfg);
	msg_box(on ? T_("Update.AutoOn") : T_("Update.AutoOff"),
		MB_ICONINFORMATION | MB_OK);
}

static void on_frontend_event(enum obs_frontend_event ev, void *data)
{
	UNUSED_PARAMETER(data);
	if (ev == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		obs_data_t *cfg = load_cfg();
		if (obs_data_get_bool(cfg, "comprobar_al_iniciar"))
			start_check(false);
		obs_data_release(cfg);
	}
}

void censortron_updater_init(void)
{
	obs_frontend_add_tools_menu_item(T_("Menu.Buscar"), menu_check, NULL);
	obs_frontend_add_tools_menu_item(T_("Menu.Auto"), menu_toggle_auto, NULL);
	obs_frontend_add_event_callback(on_frontend_event, NULL);
}

void censortron_updater_shutdown(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, NULL);
	pthread_mutex_lock(&upd_mtx);
	bool valid = upd_thread_valid;
	upd_thread_valid = false;
	pthread_mutex_unlock(&upd_mtx);
	/* no se espera al hilo si hay un aviso abierto: se separa */
	if (valid)
		pthread_detach(upd_thread);
}

#else /* otros sistemas: el actualizador solo existe en Windows */
void censortron_updater_init(void) {}
void censortron_updater_shutdown(void) {}
#endif
