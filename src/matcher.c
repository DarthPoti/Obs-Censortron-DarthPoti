/*
 * Censortron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "matcher.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

/* Convierte UTF-8 a ASCII en minusculas, sin tildes. La enie se guarda como
 * 'N' para no confundir "cono" con la otra palabra. Lo que no sea letra o
 * digito se descarta (salvo '*' y espacios, que se tratan aparte). */
void censura_normalize(const char *s, char *out, size_t out_size)
{
	size_t o = 0;
	const unsigned char *p = (const unsigned char *)s;
	if (!out_size)
		return;
	while (*p && o + 1 < out_size) {
		unsigned char c = *p;
		char r = 0;
		if (c < 0x80) {
			if (isalnum(c))
				r = (char)tolower(c);
			else if (c == '*' || c == ' ')
				r = (char)c;
			p++;
		} else if (c == 0xC3 && p[1]) {
			unsigned char d = p[1];
			switch (d) {
			case 0xA1: case 0xA0: case 0xA4: case 0xA2:
			case 0x81: case 0x80: case 0x84: case 0x82: r = 'a'; break;
			case 0xA9: case 0xA8: case 0xAB: case 0xAA:
			case 0x89: case 0x88: case 0x8B: case 0x8A: r = 'e'; break;
			case 0xAD: case 0xAC: case 0xAF: case 0xAE:
			case 0x8D: case 0x8C: case 0x8F: case 0x8E: r = 'i'; break;
			case 0xB3: case 0xB2: case 0xB6: case 0xB4:
			case 0x93: case 0x92: case 0x96: case 0x94: r = 'o'; break;
			case 0xBA: case 0xB9: case 0xBB:
			case 0x9A: case 0x99: case 0x9B: r = 'u'; break;
			case 0xBC: case 0x9C: r = 'U'; break; /* u con dieresis: suena */
			case 0xB1: case 0x91: r = 'N'; break;
			case 0xA7: case 0x87: r = 's'; break;
			default: r = 0;
			}
			p += 2;
		} else {
			/* otro caracter multibyte: saltarlo entero */
			p++;
			while ((*p & 0xC0) == 0x80)
				p++;
		}
		if (r)
			out[o++] = r;
	}
	out[o] = 0;
}

static bool is_front_vowel(char c)
{
	return c == 'e' || c == 'i';
}

static bool is_vowel(char c)
{
	return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}

/* Clave fonetica para espanol (Espana y Latinoamerica):
 * b=v, ll=y, c/k/q iguales, h muda, s=z=c(e,i), g(e,i)=j, w=gu, ch=X,
 * letras dobles colapsadas. */
void censura_phonetic_key(const char *s, char *out, size_t out_size)
{
	char n[CENSURA_KEY_LEN * 2];
	char tmp[CENSURA_KEY_LEN * 2];
	size_t o = 0;
	censura_normalize(s, n, sizeof(n));
	for (size_t i = 0; n[i] && o + 3 < sizeof(tmp); i++) {
		char c = n[i];
		char nx = n[i + 1];
		if (c == ' ' || c == '*')
			continue;
		switch (c) {
		case 'c':
			if (nx == 'h') {
				tmp[o++] = 'X';
				i++;
			} else if (is_front_vowel(nx)) {
				tmp[o++] = 's';
			} else {
				tmp[o++] = 'k';
			}
			break;
		case 'q':
			tmp[o++] = 'k';
			if (nx == 'u' && is_front_vowel(n[i + 2]))
				i++;
			break;
		case 'k': tmp[o++] = 'k'; break;
		case 'z': tmp[o++] = 's'; break;
		case 'v': tmp[o++] = 'b'; break;
		case 'w':
			tmp[o++] = 'g';
			tmp[o++] = 'u';
			break;
		case 'h': break; /* muda */
		case 'l':
			if (nx == 'l') {
				tmp[o++] = 'y';
				i++;
			} else {
				tmp[o++] = 'l';
			}
			break;
		case 'g':
			if (is_front_vowel(nx)) {
				tmp[o++] = 'j';
			} else if (nx == 'u' && is_front_vowel(n[i + 2])) {
				tmp[o++] = 'g';
				i++;
			} else {
				tmp[o++] = 'g';
			}
			break;
		case 'y':
			/* y final o entre consonantes suena a i */
			if (!nx || !is_vowel(nx))
				tmp[o++] = 'i';
			else
				tmp[o++] = 'y';
			break;
		case 'x': tmp[o++] = 'k'; tmp[o++] = 's'; break;
		case 'U': tmp[o++] = 'u'; break;
		default: tmp[o++] = c;
		}
	}
	tmp[o] = 0;
	/* colapsar letras repetidas (rr, ss, aa...) */
	size_t w = 0;
	for (size_t i = 0; tmp[i] && w + 1 < out_size; i++) {
		if (w > 0 && out[w - 1] == tmp[i])
			continue;
		out[w++] = tmp[i];
	}
	if (out_size)
		out[w < out_size ? w : out_size - 1] = 0;
}

/* Distancia de Levenshtein con tope: devuelve max+1 si la supera. */
int censura_distance(const char *a, const char *b, int max)
{
	int la = (int)strlen(a), lb = (int)strlen(b);
	if (abs(la - lb) > max)
		return max + 1;
	if (la >= CENSURA_KEY_LEN || lb >= CENSURA_KEY_LEN)
		return strcmp(a, b) == 0 ? 0 : max + 1;
	int prev[CENSURA_KEY_LEN + 1], cur[CENSURA_KEY_LEN + 1];
	for (int j = 0; j <= lb; j++)
		prev[j] = j;
	for (int i = 1; i <= la; i++) {
		int rowmin;
		cur[0] = i;
		rowmin = cur[0];
		for (int j = 1; j <= lb; j++) {
			int cost = a[i - 1] == b[j - 1] ? 0 : 1;
			int v = prev[j - 1] + cost;
			if (prev[j] + 1 < v)
				v = prev[j] + 1;
			if (cur[j - 1] + 1 < v)
				v = cur[j - 1] + 1;
			cur[j] = v;
			if (v < rowmin)
				rowmin = v;
		}
		if (rowmin > max)
			return max + 1;
		memcpy(prev, cur, sizeof(int) * (lb + 1));
	}
	return prev[lb];
}

void censura_list_init(struct censura_list *list)
{
	memset(list, 0, sizeof(*list));
}

void censura_list_free(struct censura_list *list)
{
	free(list->entries);
	memset(list, 0, sizeof(*list));
}

bool censura_list_add(struct censura_list *list, const char *line)
{
	char buf[512];
	struct censura_entry e;
	size_t len;
	char *tok, *save = NULL;

	/* quitar espacios y saltos de linea */
	while (*line == ' ' || *line == '\t')
		line++;
	if (!*line || *line == '#')
		return false;
	snprintf(buf, sizeof(buf), "%s", line);
	len = strlen(buf);
	while (len && (buf[len - 1] == '\n' || buf[len - 1] == '\r' ||
		       buf[len - 1] == ' ' || buf[len - 1] == '\t'))
		buf[--len] = 0;
	/* quitar notas entre parentesis: "pendejo (en algunas zonas...)" */
	char *paren = strchr(buf, '(');
	if (paren) {
		*paren = 0;
		len = strlen(buf);
		while (len && buf[len - 1] == ' ')
			buf[--len] = 0;
	}
	if (!len)
		return false;

	memset(&e, 0, sizeof(e));
	snprintf(e.original, sizeof(e.original), "%s", buf);
	if (buf[len - 1] == '*') {
		e.wildcard = true;
		buf[--len] = 0;
	}
#ifdef _WIN32
	for (tok = strtok_s(buf, " \t", &save); tok; tok = strtok_s(NULL, " \t", &save)) {
#else
	for (tok = strtok_r(buf, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
#endif
		if (e.nwords >= CENSURA_MAX_WORDS_PHRASE)
			break;
		censura_phonetic_key(tok, e.keys[e.nwords], CENSURA_KEY_LEN);
		if (e.keys[e.nwords][0])
			e.nwords++;
	}
	if (!e.nwords)
		return false;

	if (list->count == list->cap) {
		size_t ncap = list->cap ? list->cap * 2 : 128;
		struct censura_entry *n =
			realloc(list->entries, ncap * sizeof(*n));
		if (!n)
			return false;
		list->entries = n;
		list->cap = ncap;
	}
	list->entries[list->count++] = e;
	return true;
}

bool censura_list_load(struct censura_list *list, const char *path)
{
	FILE *f;
	char line[512];
	bool first = true;
#ifdef _WIN32
	/* rutas UTF-8 en Windows */
	wchar_t wpath[1024];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1024))
		return false;
	f = _wfopen(wpath, L"rb");
#else
	f = fopen(path, "rb");
#endif
	if (!f)
		return false;
	while (fgets(line, sizeof(line), f)) {
		char *l = line;
		/* saltar BOM UTF-8 */
		if (first && (unsigned char)l[0] == 0xEF &&
		    (unsigned char)l[1] == 0xBB && (unsigned char)l[2] == 0xBF)
			l += 3;
		first = false;
		censura_list_add(list, l);
	}
	fclose(f);
	return true;
}

bool censura_is_whitelisted(const struct censura_list *white, const char *key)
{
	if (!white)
		return false;
	for (size_t i = 0; i < white->count; i++) {
		const struct censura_entry *e = &white->entries[i];
		if (e->nwords == 1 && strcmp(e->keys[0], key) == 0)
			return true;
	}
	return false;
}

static bool word_matches(const char *word, const char *target, bool prefix,
			 int sens)
{
	size_t lt = strlen(target);
	int allowed = 0;

	if (prefix)
		return strncmp(word, target, lt) == 0;
	if (strcmp(word, target) == 0)
		return true;
	/* errores permitidos: solo en palabras largas y con la misma primera
	 * letra, para no confundir "joder" con "poder" */
	if (word[0] != target[0])
		return false;
	if (sens >= SENS_ALTA) {
		if (lt >= 9)
			allowed = 2;
		else if (lt >= 5)
			allowed = 1;
	} else if (sens == SENS_MEDIA) {
		if (lt >= 6)
			allowed = 1;
	}
	if (!allowed)
		return false;
	return censura_distance(word, target, allowed) <= allowed;
}

size_t censura_find(const struct censura_list *list,
		    const struct censura_list *white,
		    const struct censura_word *words, size_t nwords,
		    int sens, censura_match_cb cb, void *param)
{
	size_t found = 0;
	if (!list)
		return 0;
	for (size_t i = 0; i < nwords; i++) {
		if (censura_is_whitelisted(white, words[i].key))
			continue;
		/* una coincidencia por palabra inicial: la mas larga, para que
		 * "puto argentino" o "me cago en tu madre" tapen la frase entera
		 * y no solo la primera palabra */
		const struct censura_entry *best = NULL;
		for (size_t k = 0; k < list->count; k++) {
			const struct censura_entry *e = &list->entries[k];
			bool ok = true;
			if (i + (size_t)e->nwords > nwords ||
			    (best && e->nwords <= best->nwords))
				continue;
			for (int w = 0; w < e->nwords && ok; w++) {
				bool last = w == e->nwords - 1;
				ok = word_matches(words[i + w].key, e->keys[w],
						  last && e->wildcard, sens);
			}
			if (ok)
				best = e;
		}
		if (best) {
			found++;
			if (cb)
				cb(param, i, i + best->nwords - 1, best);
		}
	}
	return found;
}
