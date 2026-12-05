/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Nucleo de audio sin dependencias de OBS: bufer de retardo, tramos a
 * censurar y mezcla del sonido de tapado.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CORE_MAX_CH 8
#define CORE_MAX_INTERVALS 256

enum core_tapado {
	TAPADO_PITIDO = 0,
	TAPADO_AUDIO = 1,
	TAPADO_SILENCIO = 2,
};

struct core_interval {
	uint64_t start; /* en muestras de entrada (por canal) */
	uint64_t end;
};

struct core_sound {
	float *data; /* intercalado, 'channels' canales, a la frecuencia de salida */
	size_t frames;
	int channels;
};

struct censor_core {
	uint32_t sample_rate;
	int channels;
	size_t delay_frames;
	size_t ring_len;
	float *ring[CORE_MAX_CH];
	uint64_t in_pos; /* muestras de entrada procesadas */

	struct core_interval iv[CORE_MAX_INTERVALS];
	size_t niv;

	int tapado;
	float tone_hz;
	float volume; /* lineal */
	float fade_frames;
	struct core_sound sound;
	bool active; /* false = deja pasar el audio (solo retrasado) */
};

bool core_init(struct censor_core *c, uint32_t sample_rate, int channels,
	       size_t delay_frames);
void core_free(struct censor_core *c);
/* Anade un tramo (muestras de entrada); fusiona con los que solapen. */
void core_add_interval(struct censor_core *c, uint64_t start, uint64_t end);
/* Procesa un bloque en el sitio: guarda la entrada y devuelve la salida
 * retrasada, censurada donde toque. */
void core_process(struct censor_core *c, float **planes, size_t frames);
