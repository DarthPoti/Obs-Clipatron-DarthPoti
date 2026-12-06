/*
 * Clipatron by DarthPoti - plugin de censura de palabras para OBS
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "wav.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static uint32_t rd32(const uint8_t *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint16_t rd16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint8_t *read_file(const char *path, size_t *size)
{
	FILE *f;
	uint8_t *buf;
	long len;
#ifdef _WIN32
	wchar_t wpath[1024];
	if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, 1024))
		return NULL;
	f = _wfopen(wpath, L"rb");
#else
	f = fopen(path, "rb");
#endif
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len <= 44 || len > 64 * 1024 * 1024) {
		fclose(f);
		return NULL;
	}
	buf = malloc((size_t)len);
	if (buf && fread(buf, 1, (size_t)len, f) != (size_t)len) {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	*size = (size_t)len;
	return buf;
}

bool wav_load(const char *path, uint32_t target_rate, float **out_data,
	      size_t *out_frames, int *out_channels)
{
	size_t size = 0, pos = 12;
	uint8_t *buf = read_file(path, &size);
	uint16_t fmt = 0, ch = 0, bits = 0;
	uint32_t rate = 0;
	const uint8_t *data = NULL;
	size_t data_len = 0;
	bool ok = false;

	if (!buf)
		return false;
	if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0)
		goto done;
	while (pos + 8 <= size) {
		uint32_t clen = rd32(buf + pos + 4);
		const uint8_t *cd = buf + pos + 8;
		if (pos + 8 + clen > size)
			clen = (uint32_t)(size - pos - 8);
		if (memcmp(buf + pos, "fmt ", 4) == 0 && clen >= 16) {
			fmt = rd16(cd);
			ch = rd16(cd + 2);
			rate = rd32(cd + 4);
			bits = rd16(cd + 14);
			if (fmt == 0xFFFE && clen >= 26)
				fmt = rd16(cd + 24); /* WAVE_FORMAT_EXTENSIBLE */
		} else if (memcmp(buf + pos, "data", 4) == 0) {
			data = cd;
			data_len = clen;
		}
		pos += 8 + clen + (clen & 1);
	}
	if (!data || !ch || !rate || !bits)
		goto done;
	if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 ||
			    bits == 32)) ||
	      (fmt == 3 && bits == 32)))
		goto done;

	{
		size_t bps = bits / 8;
		size_t in_frames = data_len / (bps * ch);
		int oc = ch > 2 ? 2 : ch;
		size_t max_in = (size_t)rate * 10;
		if (in_frames > max_in)
			in_frames = max_in;
		if (!in_frames)
			goto done;
		size_t nout =
			(size_t)((double)in_frames * target_rate / rate);
		if (!nout)
			nout = 1;
		float *in = malloc(in_frames * oc * sizeof(float));
		float *out = malloc(nout * oc * sizeof(float));
		if (!in || !out) {
			free(in);
			free(out);
			goto done;
		}
		for (size_t f = 0; f < in_frames; f++) {
			for (int c = 0; c < oc; c++) {
				const uint8_t *s = data + (f * ch + c) * bps;
				float v;
				if (fmt == 3) {
					uint32_t u = rd32(s);
					memcpy(&v, &u, 4);
				} else if (bits == 8) {
					v = ((int)s[0] - 128) / 128.0f;
				} else if (bits == 16) {
					v = (int16_t)rd16(s) / 32768.0f;
				} else if (bits == 24) {
					int32_t x = (s[0] << 8) | (s[1] << 16) |
						    ((uint32_t)s[2] << 24);
					v = (x >> 8) / 8388608.0f;
				} else {
					v = (int32_t)rd32(s) / 2147483648.0f;
				}
				in[f * oc + c] = v;
			}
		}
		/* remuestreo lineal */
		for (size_t f = 0; f < nout; f++) {
			double src = (double)f * rate / target_rate;
			size_t i0 = (size_t)src;
			size_t i1 = i0 + 1 < in_frames ? i0 + 1 : i0;
			float t = (float)(src - i0);
			if (i0 >= in_frames)
				i0 = i1 = in_frames - 1;
			for (int c = 0; c < oc; c++)
				out[f * oc + c] = in[i0 * oc + c] * (1 - t) +
						  in[i1 * oc + c] * t;
		}
		free(in);
		*out_data = out;
		*out_frames = nout;
		*out_channels = oc;
		ok = true;
	}
done:
	free(buf);
	return ok;
}
