/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Comparador de palabras: normaliza (sin mayusculas ni tildes), genera una
 * clave fonetica pensada para el espanol y compara con la lista.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define CENSURA_MAX_WORDS_PHRASE 6
#define CENSURA_KEY_LEN 64

enum censura_sensibilidad {
	SENS_BAJA = 1,  /* solo coincidencia fonetica exacta */
	SENS_MEDIA = 2, /* + 1 error en palabras de 6 letras o mas */
	SENS_ALTA = 3,  /* + 1 error desde 5 letras, 2 errores desde 9 */
};

struct censura_entry {
	int nwords;
	bool wildcard; /* '*' al final: la ultima palabra es un prefijo */
	char keys[CENSURA_MAX_WORDS_PHRASE][CENSURA_KEY_LEN];
	char original[512];
};

struct censura_list {
	struct censura_entry *entries;
	size_t count;
	size_t cap;
};

/* Una palabra reconocida, con su tiempo en segundos. */
struct censura_word {
	char key[CENSURA_KEY_LEN];
	double start;
	double end;
};

/* Coincidencia: de la palabra 'first' a la 'last' (incluidas). */
typedef void (*censura_match_cb)(void *param, size_t first, size_t last,
				 const struct censura_entry *entry);

void censura_normalize(const char *utf8, char *out, size_t out_size);
void censura_phonetic_key(const char *utf8, char *out, size_t out_size);
int censura_distance(const char *a, const char *b, int max);

void censura_list_init(struct censura_list *list);
void censura_list_free(struct censura_list *list);
bool censura_list_add(struct censura_list *list, const char *line);
/* Carga un .txt UTF-8 (una palabra o frase por linea, # = comentario). */
bool censura_list_load(struct censura_list *list, const char *path);

/* Devuelve true si la palabra esta en la lista blanca. */
bool censura_is_whitelisted(const struct censura_list *white, const char *key);

/* Busca coincidencias en una secuencia de palabras. Devuelve cuantas hay. */
size_t censura_find(const struct censura_list *list,
		    const struct censura_list *white,
		    const struct censura_word *words, size_t nwords,
		    int sensibilidad, censura_match_cb cb, void *param);
