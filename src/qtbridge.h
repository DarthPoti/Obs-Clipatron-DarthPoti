/* Clipatron by DarthPoti - puente con la parte Qt (guia y menu CodePoti)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include "guide-qt.h"

/* Funcion de la ventana de la guia, o NULL si no hay Qt. */
ct_guide_qt_show_fn clip_qt_guide_fn(void);

/* Anade una opcion a Herramientas › CodePoti › Clipatron. Si no hay Qt,
 * la pone directamente en Herramientas con el texto `flat`.
 * checked: -1 = normal, 0/1 = casilla. Devuelve un identificador o NULL. */
void *clip_menu_add(const char *text, const char *flat, int checked, void (*cb)(void *), void *data);
void clip_menu_check(void *item, bool checked);
void clip_menu_shutdown(void);

/* Deja el plugin cargado en memoria hasta que se cierre OBS: si algun hilo
 * o ventana sigue vivo al descargarlo, no salta a codigo que ya no existe. */
void clip_pin_module(void);
