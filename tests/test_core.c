/* Censortron by DarthPoti - pruebas del nucleo y del comparador
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/core.h"
#include "../src/matcher.h"
#include "../src/updater.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FALLO: %s\n", msg); fails++; } else printf("ok: %s\n", msg); } while (0)

static void key(const char *w, char *o) { censura_phonetic_key(w, o, CENSURA_KEY_LEN); }

struct hits { int n; size_t first[16], last[16]; };
static void cb(void *p, size_t f, size_t l, const struct censura_entry *e)
{
	struct hits *h = p; (void)e;
	if (h->n < 16) { h->first[h->n] = f; h->last[h->n] = l; }
	h->n++;
}

static int find_words(struct censura_list *l, struct censura_list *w, const char *text, int sens, struct hits *h)
{
	struct censura_word words[32]; size_t n = 0;
	char buf[256]; snprintf(buf, sizeof buf, "%s", text);
	for (char *t = strtok(buf, " "); t && n < 32; t = strtok(NULL, " ")) {
		key(t, words[n].key); words[n].start = n; words[n].end = n + 0.5; n++;
	}
	memset(h, 0, sizeof *h);
	return (int)censura_find(l, w, words, n, sens, cb, h);
}

int main(void)
{
	char a[64], b[64];
	key("cabrón", a); key("kavron", b); CHECK(!strcmp(a, b), "b/v, c/k y tildes iguales");
	key("huevón", a); key("uebon", b); CHECK(!strcmp(a, b), "h muda");
	key("güey", a); key("wey", b); CHECK(!strcmp(a, b), "güey = wey");
	key("coño", a); key("cono", b); CHECK(strcmp(a, b) != 0, "coño distinto de cono");
	key("pollas", a); key("poyas", b); CHECK(!strcmp(a, b), "ll = y");
	key("cerdo", a); key("zerdo", b); CHECK(!strcmp(a, b), "c(e) = z");
	CHECK(censura_distance("abc", "abd", 1) == 1, "distancia 1");
	CHECK(censura_distance("abc", "xyz", 1) == 2, "distancia con tope");

	struct censura_list l, w; censura_list_init(&l); censura_list_init(&w);
	censura_list_add(&l, "jod*");
	censura_list_add(&l, "mierda");
	censura_list_add(&l, "hijo de puta");
	censura_list_add(&l, "puta");
	censura_list_add(&l, "gilipollas");
	censura_list_add(&l, "# comentario");
	censura_list_add(&l, "pendejo (en algunas zonas es suave)");
	censura_list_add(&w, "disputa");
	CHECK(l.count == 6, "lista: 6 entradas, comentario ignorado");
	struct hits h;
	CHECK(find_words(&l, &w, "que mierda de partida", SENS_MEDIA, &h) == 1 && h.first[0] == 1, "detecta mierda");
	CHECK(find_words(&l, &w, "me han jodido otra vez", SENS_MEDIA, &h) == 1, "comodin jod*");
	CHECK(find_words(&l, &w, "eres un hijo de puta", SENS_MEDIA, &h) >= 1 && h.first[0] == 2 && h.last[0] == 4, "frase completa");
	CHECK(find_words(&l, &w, "tengo poder", SENS_ALTA, &h) == 0, "poder no se confunde con joder");
	CHECK(find_words(&l, &w, "la disputa final", SENS_ALTA, &h) == 0, "lista blanca");
	CHECK(find_words(&l, &w, "computadora nueva", SENS_ALTA, &h) == 0, "palabra completa (computadora)");
	CHECK(find_words(&l, &w, "gilipoyas", SENS_BAJA, &h) == 1, "fonetica ll/y en sensibilidad baja");
	CHECK(find_words(&l, &w, "gilipolla", SENS_MEDIA, &h) == 1, "1 error en palabra larga (media)");
	CHECK(find_words(&l, &w, "gilipolla", SENS_BAJA, &h) == 0, "sin errores en baja");
	CHECK(find_words(&l, &w, "pata", SENS_ALTA, &h) == 0, "pata no es puta");
	CHECK(find_words(&l, &w, "menudo pendejo", SENS_MEDIA, &h) == 1, "nota entre parentesis ignorada");

	/* nucleo: retardo exacto y censura */
	struct censor_core c;
	const size_t D = 480;
	core_init(&c, 48000, 2, D);
	float L[1000], R[1000]; float *pl[2] = {L, R};
	for (int i = 0; i < 1000; i++) { L[i] = (float)(i + 1); R[i] = -(float)(i + 1); }
	core_process(&c, pl, 1000);
	CHECK(L[0] == 0.0f && L[479] == 0.0f, "silencio mientras se llena el bufer");
	CHECK(L[480] == 1.0f && R[480] == -1.0f && L[999] == 520.0f, "retardo exacto de 480 muestras");
	/* censurar muestras de entrada 600..700 (salen en 1080..1180) */
	core_add_interval(&c, 600, 700);
	core_add_interval(&c, 650, 720); /* se fusiona */
	CHECK(c.niv == 1 && c.iv[0].start == 600 && c.iv[0].end == 720, "fusion de tramos");
	c.tapado = TAPADO_SILENCIO; c.fade_frames = 0;
	for (int i = 0; i < 1000; i++) { L[i] = (float)(1001 + i); R[i] = L[i]; }
	core_process(&c, pl, 1000);
	/* salida i corresponde a entrada 1000+i-480 = 520+i */
	CHECK(L[79] == 600.0f && L[80] == 0.0f && L[199] == 0.0f && L[200] == 721.0f, "tramo silenciado en su sitio");
	CHECK(c.niv == 0, "tramo olvidado tras emitirse");
	c.tapado = TAPADO_PITIDO; c.volume = 1.0f;
	core_add_interval(&c, 2000, 2100);
	for (int i = 0; i < 1000; i++) { L[i] = 0; R[i] = 0; }
	core_process(&c, pl, 1000);
	core_process(&c, pl, 1000);
	float mx = 0; for (int i = 0; i < 1000; i++) if (fabsf(L[i]) > mx) mx = fabsf(L[i]);
	CHECK(mx > 0.9f, "pitido audible");
	CHECK(censortron_version_compare("v1.1.0", "1.0.0") > 0, "version nueva detectada");
	CHECK(censortron_version_compare("v1.0.0", "1.0.0") == 0, "misma version");
	CHECK(censortron_version_compare("1.0.10", "1.0.9") > 0, "1.0.10 > 1.0.9");
	CHECK(censortron_version_compare("1.0.0", "1.0.0-beta.2") > 0, "final mayor que beta");
	CHECK(censortron_version_compare("v0.1.0-beta.2", "0.1.0-beta.1") > 0, "beta 2 mayor que beta 1");
	CHECK(censortron_version_compare("0.1.0-beta.10", "0.1.0-beta.9") > 0, "beta 10 mayor que beta 9");
	CHECK(censortron_version_compare("0.2.0-beta.1", "0.1.0") > 0, "beta de version mayor");
	CHECK(censortron_is_prerelease("0.1.0-beta.1") && !censortron_is_prerelease("1.0.0"), "detecta beta");
	core_free(&c);
	censura_list_free(&l); censura_list_free(&w);
	printf(fails ? "\n%d FALLOS\n" : "\nTODO OK\n", fails);
	return fails != 0;
}
