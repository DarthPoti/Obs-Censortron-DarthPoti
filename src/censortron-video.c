/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Filtro de retardo de video: guarda los ultimos fotogramas para que la
 * imagen vaya sincronizada con el audio retrasado por el filtro de censura.
 * Tres modos: Calidad (RGBA en grafica), Equilibrado (formato de video NV12
 * en grafica, 2,7 veces menos memoria) y Ahorro de grafica (NV12 en RAM).
 */
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <util/bmem.h>
#include <string.h>

#define T_(s) obs_module_text(s)

extern void censortron_add_info(obs_properties_t *props, const char *text);
#define S_DELAY "retardo_ms"
#define S_MODE "modo"

enum modo_video {
	MODO_CALIDAD = 0,
	MODO_EQUILIBRADO = 1,
	MODO_AHORRO = 2,
};

struct slot {
	gs_texrender_t *rgba; /* calidad */
	gs_texrender_t *y;    /* equilibrado */
	gs_texrender_t *uv;
	uint8_t *ram;         /* ahorro: Y (w*h) + UV (uw*uh*2) */
	bool filled;
};

struct retardo {
	obs_source_t *ctx;
	int delay_ms;
	int mode;

	/* estado grafico (solo en el hilo de render) */
	bool dirty;
	int cur_mode;
	uint32_t w, h, uw, uh;
	size_t nslots;
	struct slot *slots;
	size_t write;
	gs_texrender_t *scratch;
	gs_texrender_t *conv_y, *conv_uv; /* ahorro: conversion antes de copiar */
	gs_stagesurf_t *stage_y[2], *stage_uv[2];
	bool staged[2];
	int stage_idx;
	gs_texture_t *up_y, *up_uv;
	gs_effect_t *effect;
	bool processed;
	size_t ram_frame_size;
};

static const char *rv_get_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return T_("CensortronVideo");
}

static void free_frames(struct retardo *r)
{
	for (size_t i = 0; i < r->nslots; i++) {
		gs_texrender_destroy(r->slots[i].rgba);
		gs_texrender_destroy(r->slots[i].y);
		gs_texrender_destroy(r->slots[i].uv);
		bfree(r->slots[i].ram);
	}
	bfree(r->slots);
	r->slots = NULL;
	r->nslots = 0;
	r->write = 0;
	gs_texrender_destroy(r->scratch);
	gs_texrender_destroy(r->conv_y);
	gs_texrender_destroy(r->conv_uv);
	r->scratch = r->conv_y = r->conv_uv = NULL;
	for (int i = 0; i < 2; i++) {
		gs_stagesurface_destroy(r->stage_y[i]);
		gs_stagesurface_destroy(r->stage_uv[i]);
		r->stage_y[i] = r->stage_uv[i] = NULL;
		r->staged[i] = false;
	}
	gs_texture_destroy(r->up_y);
	gs_texture_destroy(r->up_uv);
	r->up_y = r->up_uv = NULL;
}

static size_t frames_for_delay(int delay_ms)
{
	struct obs_video_info ovi;
	double fps = 60.0;
	if (obs_get_video_info(&ovi) && ovi.fps_den)
		fps = (double)ovi.fps_num / (double)ovi.fps_den;
	size_t n = (size_t)(delay_ms * fps / 1000.0 + 0.5);
	return n < 1 ? 1 : n;
}

static void alloc_frames(struct retardo *r, uint32_t w, uint32_t h)
{
	size_t n = frames_for_delay(r->delay_ms);
	free_frames(r);
	r->w = w;
	r->h = h;
	r->uw = (w + 1) / 2;
	r->uh = (h + 1) / 2;
	r->cur_mode = r->mode;
	/* en modo ahorro la copia a RAM ya anade 1 fotograma de retardo */
	if (r->cur_mode == MODO_AHORRO && n > 1)
		n -= 1;
	/* con n huecos + 1, el mas antiguo tiene n fotogramas */
	r->nslots = n + 1;
	r->slots = bzalloc(sizeof(struct slot) * r->nslots);
	r->scratch = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (r->cur_mode == MODO_AHORRO) {
		r->ram_frame_size = (size_t)w * h + (size_t)r->uw * r->uh * 2;
		r->conv_y = gs_texrender_create(GS_R8, GS_ZS_NONE);
		r->conv_uv = gs_texrender_create(GS_R8G8, GS_ZS_NONE);
		for (int i = 0; i < 2; i++) {
			r->stage_y[i] = gs_stagesurface_create(w, h, GS_R8);
			r->stage_uv[i] =
				gs_stagesurface_create(r->uw, r->uh, GS_R8G8);
		}
		r->up_y = gs_texture_create(w, h, GS_R8, 1, NULL, GS_DYNAMIC);
		r->up_uv = gs_texture_create(r->uw, r->uh, GS_R8G8, 1, NULL,
					     GS_DYNAMIC);
	}
	r->dirty = false;
	blog(LOG_INFO,
	     "[Censortron] retardo de video: %d ms, %llu fotogramas, %ux%u, modo %d",
	     r->delay_ms, (unsigned long long)n, w, h, r->cur_mode);
}

static void draw_tech(struct retardo *r, const char *tech, gs_texture_t *a,
		      gs_texture_t *b, uint32_t cx, uint32_t cy)
{
	gs_effect_t *e = r->effect;
	gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), a);
	if (b)
		gs_effect_set_texture(gs_effect_get_param_by_name(e, "image_uv"),
				      b);
	while (gs_effect_loop(e, tech))
		gs_draw_sprite(a, 0, cx, cy);
}

static bool render_into(gs_texrender_t *tr, uint32_t cx, uint32_t cy)
{
	struct vec4 clear;
	gs_texrender_reset(tr);
	if (!gs_texrender_begin(tr, cx, cy))
		return false;
	vec4_zero(&clear);
	gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
	gs_ortho(0.0f, (float)cx, 0.0f, (float)cy, -100.0f, 100.0f);
	return true;
}

static void convert_yuv(struct retardo *r, gs_texture_t *src,
			gs_texrender_t *ty, gs_texrender_t *tuv)
{
	if (render_into(ty, r->w, r->h)) {
		draw_tech(r, "ToY", src, NULL, r->w, r->h);
		gs_texrender_end(ty);
	}
	if (render_into(tuv, r->uw, r->uh)) {
		draw_tech(r, "ToUV", src, NULL, r->uw, r->uh);
		gs_texrender_end(tuv);
	}
}

/* Pinta la fuente sin este filtro. Si la fuente no dibuja por su cuenta
 * (imagenes, colores...), OBS necesita que se use su efecto por defecto. */
static void render_target(struct retardo *r, obs_source_t *target)
{
	obs_source_t *parent = obs_filter_get_parent(r->ctx);
	uint32_t flags = obs_source_get_output_flags(target);
	bool custom_draw = (flags & OBS_SOURCE_CUSTOM_DRAW) != 0;
	bool async = (flags & OBS_SOURCE_ASYNC) != 0;
	if (target == parent && !custom_draw && !async)
		obs_source_default_render(target);
	else
		obs_source_video_render(target);
}

static void capture(struct retardo *r, obs_source_t *target)
{
	struct slot *s = &r->slots[r->write];
	gs_texrender_t *dst =
		r->cur_mode == MODO_CALIDAD
			? (s->rgba ? s->rgba
				   : (s->rgba = gs_texrender_create(GS_RGBA,
								    GS_ZS_NONE)))
			: r->scratch;

	/* 1. pintar la fuente tal cual en una textura */
	if (render_into(dst, r->w, r->h)) {
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		render_target(r, target);
		gs_blend_state_pop();
		gs_texrender_end(dst);
	}

	if (r->cur_mode == MODO_EQUILIBRADO) {
		if (!s->y) {
			s->y = gs_texrender_create(GS_R8, GS_ZS_NONE);
			s->uv = gs_texrender_create(GS_R8G8, GS_ZS_NONE);
		}
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		convert_yuv(r, gs_texrender_get_texture(dst), s->y, s->uv);
		gs_blend_state_pop();
		s->filled = true;
	} else if (r->cur_mode == MODO_AHORRO) {
		int cur = r->stage_idx, prev = r->stage_idx ^ 1;
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		convert_yuv(r, gs_texrender_get_texture(dst), r->conv_y,
			    r->conv_uv);
		gs_blend_state_pop();
		gs_stage_texture(r->stage_y[cur],
				 gs_texrender_get_texture(r->conv_y));
		gs_stage_texture(r->stage_uv[cur],
				 gs_texrender_get_texture(r->conv_uv));
		r->staged[cur] = true;
		/* leer la copia del fotograma anterior (ya lista, sin esperas) */
		if (r->staged[prev]) {
			uint8_t *data;
			uint32_t ls;
			if (!s->ram)
				s->ram = bmalloc(r->ram_frame_size);
			if (gs_stagesurface_map(r->stage_y[prev], &data, &ls)) {
				for (uint32_t y = 0; y < r->h; y++)
					memcpy(s->ram + (size_t)y * r->w,
					       data + (size_t)y * ls, r->w);
				gs_stagesurface_unmap(r->stage_y[prev]);
			}
			uint8_t *uvdst = s->ram + (size_t)r->w * r->h;
			if (gs_stagesurface_map(r->stage_uv[prev], &data, &ls)) {
				for (uint32_t y = 0; y < r->uh; y++)
					memcpy(uvdst + (size_t)y * r->uw * 2,
					       data + (size_t)y * ls,
					       (size_t)r->uw * 2);
				gs_stagesurface_unmap(r->stage_uv[prev]);
			}
			s->filled = true;
		}
		r->stage_idx = prev;
	} else {
		s->filled = true;
	}

	if (s->filled)
		r->write = (r->write + 1) % r->nslots;
}

static void draw_output(struct retardo *r)
{
	/* tras escribir, 'write' apunta al hueco mas antiguo */
	struct slot *s = &r->slots[r->write];
	if (!s->filled)
		return; /* aun llenando el bufer: no se muestra nada */

	if (r->cur_mode == MODO_CALIDAD) {
		gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_texture_t *tex = gs_texrender_get_texture(s->rgba);
		if (!tex)
			return;
		gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"),
				      tex);
		while (gs_effect_loop(def, "Draw"))
			gs_draw_sprite(tex, 0, r->w, r->h);
	} else if (r->cur_mode == MODO_EQUILIBRADO) {
		gs_texture_t *ty = gs_texrender_get_texture(s->y);
		gs_texture_t *tuv = gs_texrender_get_texture(s->uv);
		if (ty && tuv)
			draw_tech(r, "FromYUV", ty, tuv, r->w, r->h);
	} else if (s->ram && r->up_y && r->up_uv) {
		gs_texture_set_image(r->up_y, s->ram, r->w, false);
		gs_texture_set_image(r->up_uv, s->ram + (size_t)r->w * r->h,
				     r->uw * 2, false);
		draw_tech(r, "FromYUV", r->up_y, r->up_uv, r->w, r->h);
	}
}

static void rv_render(void *data, gs_effect_t *unused)
{
	struct retardo *r = data;
	obs_source_t *target = obs_filter_get_target(r->ctx);
	obs_source_t *parent = obs_filter_get_parent(r->ctx);
	UNUSED_PARAMETER(unused);

	if (!target || !parent || !r->effect) {
		obs_source_skip_video_filter(r->ctx);
		return;
	}
	uint32_t w = obs_source_get_base_width(target);
	uint32_t h = obs_source_get_base_height(target);
	if (!w || !h) {
		obs_source_skip_video_filter(r->ctx);
		return;
	}
	if (r->dirty || !r->slots || w != r->w || h != r->h ||
	    r->mode != r->cur_mode)
		alloc_frames(r, w, h);

	if (!r->processed) {
		capture(r, target);
		r->processed = true;
	}
	draw_output(r);
}

static void rv_tick(void *data, float seconds)
{
	struct retardo *r = data;
	UNUSED_PARAMETER(seconds);
	r->processed = false;
}

static void rv_update(void *data, obs_data_t *settings)
{
	struct retardo *r = data;
	int d = (int)obs_data_get_int(settings, S_DELAY);
	int m = (int)obs_data_get_int(settings, S_MODE);
	if (d != r->delay_ms || m != r->mode)
		r->dirty = true;
	r->delay_ms = d;
	r->mode = m;
}

static void rv_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, S_DELAY, 1500);
	obs_data_set_default_int(s, S_MODE, MODO_EQUILIBRADO);
}

static obs_properties_t *rv_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p;
	UNUSED_PARAMETER(data);
	censortron_add_info(props, T_("InfoVideo"));
	p = obs_properties_add_int_slider(props, S_DELAY, T_("Retardo"), 0,
					  5000, 50);
	obs_property_int_set_suffix(p, " ms");
	p = obs_properties_add_list(props, S_MODE, T_("ModoVideo"),
				    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("ModoVideo.Calidad"), MODO_CALIDAD);
	obs_property_list_add_int(p, T_("ModoVideo.Equilibrado"),
				  MODO_EQUILIBRADO);
	obs_property_list_add_int(p, T_("ModoVideo.Ahorro"), MODO_AHORRO);
	obs_property_set_long_description(p, T_("ModoVideo.Ayuda"));
	return props;
}

static void *rv_create(obs_data_t *settings, obs_source_t *source)
{
	struct retardo *r = bzalloc(sizeof(*r));
	char *path = obs_module_file("effects/censortron-yuv.effect");
	r->ctx = source;
	r->delay_ms = -1;
	rv_update(r, settings);
	obs_enter_graphics();
	if (path)
		r->effect = gs_effect_create_from_file(path, NULL);
	obs_leave_graphics();
	if (!r->effect)
		blog(LOG_ERROR, "[Censortron] no se pudo cargar %s",
		     path ? path : "censortron-yuv.effect");
	bfree(path);
	return r;
}

static void rv_destroy(void *data)
{
	struct retardo *r = data;
	obs_enter_graphics();
	free_frames(r);
	gs_effect_destroy(r->effect);
	obs_leave_graphics();
	bfree(r);
}

struct obs_source_info censortron_video_info = {
	.id = "censortron_video_delay",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = rv_get_name,
	.create = rv_create,
	.destroy = rv_destroy,
	.update = rv_update,
	.get_defaults = rv_defaults,
	.get_properties = rv_properties,
	.video_render = rv_render,
	.video_tick = rv_tick,
};
