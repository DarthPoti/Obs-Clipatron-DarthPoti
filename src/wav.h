/*
 * Clipatron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Carga un WAV (PCM 8/16/24/32 bits o float 32) y lo convierte a float
 * intercalado a 'target_rate'. Maximo 2 canales y 10 segundos. */
bool wav_load(const char *path, uint32_t target_rate, float **out_data,
	      size_t *out_frames, int *out_channels);
