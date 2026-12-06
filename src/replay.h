/* Clipatron by DarthPoti - guardado de clips con el buffer de repeticion
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>

void clip_replay_init(void);
void clip_replay_shutdown(void);
/* Pide guardar el clip (desde cualquier hilo). */
void clip_replay_request(const char *reason, float score);
/* Duracion configurada en OBS para el buffer (s) y si esta activado. */
int clip_replay_configured_seconds(bool *enabled);
/* Cambia la duracion en el perfil de OBS (vale al volver a encenderlo). */
bool clip_replay_set_seconds(int seconds);
bool clip_replay_active(void);
/* Cada filtro con "encender el buffer al empezar el directo" suma uno. */
void clip_replay_autostart_ref(bool add);
