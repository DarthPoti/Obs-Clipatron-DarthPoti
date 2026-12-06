/* Clipatron by DarthPoti - lectura del chat de Twitch
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>

struct clip_chat;
/* se llama desde el hilo del chat con el texto de cada mensaje */
typedef void (*clip_chat_cb)(void *param, const char *text);

/* NULL si el nombre del canal no es valido */
struct clip_chat *clip_chat_start(const char *channel, clip_chat_cb cb,
				  void *param);
void clip_chat_stop(struct clip_chat *c);
bool clip_chat_connected(const struct clip_chat *c);
const char *clip_chat_channel(const struct clip_chat *c);
