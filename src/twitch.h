/* Clipatron by DarthPoti - clips y marcadores en Twitch
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#include <obs.h>

void clip_twitch_init(void);
/* Los filtros se apuntan para que sus ajustes se repinten solos. */
void clip_twitch_watch(obs_source_t *src, bool on);
void clip_twitch_shutdown(void);

/* Empieza a conectar la cuenta: pide un codigo a Twitch y abre el navegador
 * en twitch.tv/activate. */
void clip_twitch_login(void);
void clip_twitch_logout(void);
bool clip_twitch_connected(void);

/* Texto de estado para los ajustes. Devuelve true si es un aviso. */
bool clip_twitch_status(char *out, size_t size);

/* Pide un clip de los ultimos `seconds` segundos (5-60) del directo y, si
 * marker, un marcador en el VOD. No bloquea. title puede ser "". */
void clip_twitch_request(const char *reason, int seconds, const char *title, bool marker);
