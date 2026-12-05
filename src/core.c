/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

bool core_init(struct censor_core *c, uint32_t sample_rate, int channels,
	       size_t delay_frames)
{
	memset(c, 0, sizeof(*c));
	if (channels < 1)
		channels = 1;
	if (channels > CORE_MAX_CH)
		channels = CORE_MAX_CH;
	c->sample_rate = sample_rate;
	c->channels = channels;
	c->delay_frames = delay_frames;
	c->ring_len = delay_frames + 1;
	for (int ch = 0; ch < channels; ch++) {
		c->ring[ch] = calloc(c->ring_len, sizeof(float));
		if (!c->ring[ch]) {
			core_free(c);
			return false;
		}
	}
	c->tapado = TAPADO_PITIDO;
	c->tone_hz = 1000.0f;
	c->volume = 0.5f;
	c->fade_frames = sample_rate * 0.005f; /* 5 ms */
	c->active = true;
	return true;
}

void core_free(struct censor_core *c)
{
	for (int ch = 0; ch < CORE_MAX_CH; ch++) {
		free(c->ring[ch]);
		c->ring[ch] = NULL;
	}
}

void core_add_interval(struct censor_core *c, uint64_t start, uint64_t end)
{
	bool changed = true;
	if (end <= start)
		return;
	if (c->niv == CORE_MAX_INTERVALS)
		return;
	c->iv[c->niv].start = start;
	c->iv[c->niv].end = end;
	c->niv++;
	/* fusionar tramos que se solapen o se toquen */
	while (changed) {
		changed = false;
		for (size_t i = 0; i < c->niv && !changed; i++) {
			for (size_t j = i + 1; j < c->niv; j++) {
				struct core_interval *a = &c->iv[i];
				struct core_interval *b = &c->iv[j];
				if (a->start <= b->end && b->start <= a->end) {
					if (b->start < a->start)
						a->start = b->start;
					if (b->end > a->end)
						a->end = b->end;
					c->iv[j] = c->iv[--c->niv];
					changed = true;
					break;
				}
			}
		}
	}
}

static float cover_sample(const struct censor_core *c, uint64_t rel, int ch)
{
	switch (c->tapado) {
	case TAPADO_PITIDO:
		return c->volume *
		       (float)sin(2.0 * M_PI * c->tone_hz * (double)rel /
				  (double)c->sample_rate);
	case TAPADO_AUDIO:
		if (c->sound.data && c->sound.frames) {
			size_t f = (size_t)(rel % c->sound.frames);
			int sc = c->sound.channels;
			return c->volume * c->sound.data[f * sc + (ch % sc)];
		}
		return 0.0f;
	default:
		return 0.0f;
	}
}

void core_process(struct censor_core *c, float **planes, size_t frames)
{
	const uint64_t D = c->delay_frames;
	for (size_t i = 0; i < frames; i++) {
		uint64_t ip = c->in_pos + i;
		size_t w = (size_t)(ip % c->ring_len);
		bool have_out = ip >= D;
		uint64_t op = have_out ? ip - D : 0;
		size_t r = (size_t)(op % c->ring_len);
		const struct core_interval *hit = NULL;

		if (have_out && c->active) {
			for (size_t k = 0; k < c->niv; k++) {
				if (op >= c->iv[k].start && op < c->iv[k].end) {
					hit = &c->iv[k];
					break;
				}
			}
		}

		for (int ch = 0; ch < c->channels; ch++) {
			float in = planes[ch] ? planes[ch][i] : 0.0f;
			float out = 0.0f;
			if (have_out)
				out = c->ring[ch][r];
			/* r y w son distintos salvo con D = 0 */
			c->ring[ch][w] = in;
			if (D == 0)
				out = in;
			if (hit) {
				float env = 1.0f;
				float a = (float)(op - hit->start);
				float b = (float)(hit->end - op);
				if (c->fade_frames > 0.0f) {
					if (a < c->fade_frames)
						env = a / c->fade_frames;
					if (b < c->fade_frames &&
					    b / c->fade_frames < env)
						env = b / c->fade_frames;
				}
				out = out * (1.0f - env) +
				      cover_sample(c, op - hit->start, ch) * env;
			}
			if (planes[ch])
				planes[ch][i] = out;
		}
	}
	c->in_pos += frames;

	/* olvidar tramos ya emitidos */
	if (c->in_pos > D) {
		uint64_t emitted = c->in_pos - D;
		for (size_t k = 0; k < c->niv;) {
			if (c->iv[k].end <= emitted)
				c->iv[k] = c->iv[--c->niv];
			else
				k++;
		}
	}
}
