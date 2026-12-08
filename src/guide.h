/* Censortron by DarthPoti - guia de primeros pasos
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
void censortron_guide_init(void);
#include <stdbool.h>
/* Herramientas > CodePoti > Censortron > label; si no se puede, entrada
 * suelta en Herramientas con 'fallback'. Devuelve true si va en CodePoti. */
bool censortron_menu_add(const char *label, const char *fallback, void (*cb)(void *), void *data,
			 bool checkable, bool checked);
void censortron_guide_shutdown(void);
#include <stddef.h>
/* ventana "Guardar como"; false si se cancela o no hay Qt (out vacio) */
bool censortron_save_dialog(const char *title, const char *default_name, const char *filter, char *out,
			    size_t out_size);
bool censortron_qt_available(void);
/* fija el plugin en memoria: OBS ya no lo descarga aunque quede algun hilo
 * o ventana nuestra viva al cerrar (se llama al cargar) */
void censortron_pin_module(void);
/* true cuando OBS se esta cerrando: los hilos no deben abrir avisos */
extern volatile bool censortron_closing;
