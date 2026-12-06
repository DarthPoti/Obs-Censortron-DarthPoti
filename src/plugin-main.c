/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include <util/dstr.h>
#include "version.h"
#include "updater.h"
#include "guide.h"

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
	char *logo = obs_module_file("logo-censortron.png");
	if (!logo) {
		obs_properties_add_text(props, "info", text, OBS_TEXT_INFO);
		return;
	}
	struct dstr s = {0};
	dstr_printf(&s,
		    "<table><tr><td><img src=\"file://%s%s\" width=\"48\" "
		    "height=\"48\"></td><td style=\"padding-left:10px;"
		    "vertical-align:middle\">%s</td></tr></table>",
		    logo[0] == '/' ? "" : "/", logo, text);
	obs_properties_add_text(props, "info", s.array, OBS_TEXT_INFO);
	dstr_free(&s);
	bfree(logo);
}

bool obs_module_load(void)
{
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
