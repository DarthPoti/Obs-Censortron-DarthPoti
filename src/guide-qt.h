/*
 * Censortron by DarthPoti - ventana de la guia (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Interfaz en C para la ventana de la guia. En macOS y Linux se compila
 * dentro del plugin; en Windows va en censortron-guia.dll (compilada con
 * MSVC, como el Qt de OBS) y el plugin la carga al abrir la guia.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(CT_GUIDE_DLL)
#define CT_GUIDE_API __declspec(dllexport)
#else
#define CT_GUIDE_API
#endif

struct ct_guide_page {
	const char *chip;  /* "Paso 2 de 7", "Novedades"... */
	const char *title; /* titulo grande */
	const char *text;  /* texto (\n = salto de linea) */
	const char *image; /* ruta a un .png (puede ser NULL) */
};

struct ct_guide_labels {
	const char *window_title;
	const char *prev;   /* "Atras" */
	const char *next;   /* "Siguiente" */
	const char *close;  /* "Cerrar guia" */
	const char *done;   /* "Entendido" (ultimo paso) */
	const char *footer; /* "Censortron 1.0.1 by DarthPoti" */
};

#define CT_GUIDE_ABI 1

/* Abre (o trae al frente) la ventana de la guia. parent = ventana principal
 * de OBS (obs_frontend_get_main_window). Llamar desde el hilo de la
 * interfaz. Copia todos los textos. Devuelve 1 si la ha mostrado. */
CT_GUIDE_API int ct_guide_qt_show(int abi, void *parent, const struct ct_guide_labels *labels,
				  const struct ct_guide_page *pages, int count, int start);
typedef int (*ct_guide_qt_show_fn)(int abi, void *parent, const struct ct_guide_labels *labels,
				   const struct ct_guide_page *pages, int count, int start);

/* Menu compartido de los plugins de DarthPoti: Herramientas > CodePoti >
 * <plugin> > <label>. Si otro plugin ya creo "CodePoti", se reutiliza
 * (se busca por objectName "CodePotiMenu"; el de cada plugin es
 * "CodePoti.<plugin>"; al principio de Herramientas con un separador). checkable: casilla marcada o no.
 * Llamar desde el hilo de la interfaz. Devuelve 1 si lo ha anadido. */
typedef void (*ct_menu_cb)(void *data);
CT_GUIDE_API int ct_codepoti_menu_add(int abi, void *main_window, const char *plugin, const char *label,
				      ct_menu_cb cb, void *data, int checkable, int checked);
typedef int (*ct_codepoti_menu_add_fn)(int abi, void *main_window, const char *plugin, const char *label,
				       ct_menu_cb cb, void *data, int checkable, int checked);
CT_GUIDE_API void ct_codepoti_menu_remove_all(void);
typedef void (*ct_codepoti_menu_remove_all_fn)(void);

/* Ventana "Guardar como" (hilo de la interfaz). default_name: nombre de
 * archivo propuesto (en la carpeta Documentos). Devuelve 1 y la ruta UTF-8
 * en out si el usuario elige un archivo; 0 si cancela o no se puede. */
CT_GUIDE_API int ct_save_file_dialog(int abi, void *parent, const char *title, const char *default_name,
				     const char *filter, char *out, int out_size);
typedef int (*ct_save_file_dialog_fn)(int abi, void *parent, const char *title, const char *default_name,
				      const char *filter, char *out, int out_size);

#ifdef __cplusplus
}
#endif
