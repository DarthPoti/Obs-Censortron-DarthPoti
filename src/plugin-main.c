/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr */
#endif
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include "version.h"
#include "updater.h"
#include "guide.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("censortron", "es-ES")
OBS_MODULE_AUTHOR("DarthPoti")

extern struct obs_source_info censortron_audio_info;
extern struct obs_source_info censortron_video_info;

const char *obs_module_name(void)
{
	return "Censortron";
}

const char *obs_module_description(void)
{
	return "Censortron by DarthPoti: censura palabras en directo";
}

/* Texto informativo de las propiedades con el logo de Censortron delante.
 * OBS muestra este texto como texto enriquecido de Qt, que admite <img>. */
void censortron_add_info(obs_properties_t *props, const char *text)
{
	/* En Windows obs_module_file da una ruta RELATIVA ("../../data/...") y
	 * con '\\' o espacios ("Program Files"): Qt no encontraba la imagen y
	 * salia el icono de archivo roto. Hace falta una URL file:/// absoluta,
	 * con '/' y los caracteres raros codificados. */
	char *rel = obs_module_file("logo-censortron.png");
	char *logo = rel ? os_get_abs_path_ptr(rel) : NULL;
	bfree(rel);
	if (!logo) {
		obs_properties_add_text(props, "info", text, OBS_TEXT_INFO);
		return;
	}
	struct dstr url = {0};
	dstr_copy(&url, "file://");
	if (logo[0] != '/')
		dstr_cat(&url, "/"); /* C:/... -> file:///C:/... */
	for (const unsigned char *c = (const unsigned char *)logo; *c; c++) {
		if (*c == '\\')
			dstr_cat_ch(&url, '/');
		else if (*c <= ' ' || *c >= 0x7f || *c == '%' || *c == '#' || *c == '?' || *c == '"' ||
			 *c == '\'' || *c == '<' || *c == '>')
			dstr_catf(&url, "%%%02X", *c);
		else
			dstr_cat_ch(&url, (char)*c);
	}
	struct dstr s = {0};
	dstr_printf(&s,
		    "<table><tr><td><img src=\"%s\" width=\"48\" "
		    "height=\"48\"></td><td style=\"padding-left:10px;"
		    "vertical-align:middle\">%s</td></tr></table>",
		    url.array, text);
	obs_properties_add_text(props, "info", s.array, OBS_TEXT_INFO);
	dstr_free(&s);
	dstr_free(&url);
	bfree(logo);
}

/* Si al cerrar OBS queda un hilo nuestro esperando a una ventana (aviso de
 * actualizacion o guia antigua), el plugin no se descarga de memoria: asi
 * ese hilo no ejecuta codigo ya liberado y OBS no se cierra con error. */
void censortron_pin_module(void)
{
	static bool pinned = false;
	if (pinned)
		return;
	pinned = true;
#ifdef _WIN32
	HMODULE h = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
			   (LPCWSTR)(void *)censortron_pin_module, &h);
#else
	Dl_info info;
	if (dladdr((void *)censortron_pin_module, &info) && info.dli_fname)
		dlopen(info.dli_fname, RTLD_NOW | RTLD_NODELETE);
#endif
}

bool obs_module_load(void)
{
	/* hilos del actualizador, ventanas de aviso y reproductores pueden
	 * seguir vivos al cerrar OBS: el codigo del plugin no se descarga */
	censortron_pin_module();
	obs_register_source(&censortron_audio_info);
	obs_register_source(&censortron_video_info);
	blog(LOG_INFO, "[Censortron] by DarthPoti, version %s cargado",
	     CENSORTRON_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	censortron_guide_init();
	censortron_updater_init();
}

void obs_module_unload(void)
{
	censortron_guide_shutdown();
	censortron_updater_shutdown();
}
