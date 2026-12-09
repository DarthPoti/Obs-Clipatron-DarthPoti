/* Clipatron by DarthPoti - detectores y motor de puntuacion (C puro, sin OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "detect.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

static float clampf(float x, float lo, float hi)
{
	return x < lo ? lo : (x > hi ? hi : x);
}

/* ---------- volumen ---------- */

#define VOICE_FLOOR_DB -50.0f /* por debajo: silencio o ruido */
#define SHOUT_MIN_DB -35.0f   /* un grito tiene que oirse de verdad */
#define LEARN_SECONDS 3.0

void clip_voldet_init(struct clip_voldet *v)
{
	memset(v, 0, sizeof(*v));
	v->short_db = -90.0f;
	v->voice_db = -30.0f;
}

float clip_voldet_feed(struct clip_voldet *v, float rms, double dur,
		       enum clip_sens sens)
{
	static const float need_db[3] = {20.0f, 15.0f, 10.0f};
	float db = 20.0f * log10f(rms > 1e-6f ? rms : 1e-6f);
	float a_short = 1.0f - expf((float)(-dur / 0.3));
	v->short_db += a_short * (db - v->short_db);

	if (db > VOICE_FLOOR_DB) {
		/* aprende tu voz normal: mediana de lo que hablas en el ultimo
		 * minuto (los gritos son cortos y no la mueven) */
		float decay = expf((float)(-dur / 60.0)), sum = 0.0f;
		for (int i = 0; i < 61; i++) {
			v->hist[i] *= decay;
			sum += v->hist[i];
		}
		int bin = (int)lroundf(db + 60.0f);
		bin = bin < 0 ? 0 : (bin > 60 ? 60 : bin);
		v->hist[bin] += (float)dur;
		sum += (float)dur;
		float acc = 0.0f;
		for (int i = 0; i < 61; i++) {
			acc += v->hist[i];
			if (acc >= sum * 0.5f) {
				v->voice_db = (float)i - 60.0f;
				break;
			}
		}
		v->t_active += dur;
	}
	if (v->t_active < LEARN_SECONDS || v->short_db < SHOUT_MIN_DB)
		return 0.0f;
	if ((int)sens < 0 || (int)sens > 2)
		sens = CLIP_SENS_MEDIA;
	float excess = v->short_db - v->voice_db;
	return clampf((excess - (need_db[sens] - 4.0f)) / 8.0f, 0.0f, 1.0f);
}

/* ---------- chat ---------- */

void clip_chatrate_init(struct clip_chatrate *c)
{
	memset(c, 0, sizeof(*c));
	for (int i = 0; i < CLIP_CHAT_SLOTS; i++)
		c->slot_sec[i] = -1;
	c->auto_rate = 10.0;
	c->last_t = -1.0;
}

static int slot_for(struct clip_chatrate *c, long sec)
{
	int i = (int)(((sec % CLIP_CHAT_SLOTS) + CLIP_CHAT_SLOTS) % CLIP_CHAT_SLOTS);
	if (c->slot_sec[i] != sec) {
		c->slot_sec[i] = sec;
		c->msgs[i] = 0;
		c->hits[i] = 0;
	}
	return i;
}

static void sum_range(struct clip_chatrate *c, long from, long to, int *msgs,
		      int *hits)
{
	*msgs = 0;
	*hits = 0;
	for (long s = from; s <= to; s++) {
		int i = (int)(((s % CLIP_CHAT_SLOTS) + CLIP_CHAT_SLOTS) % CLIP_CHAT_SLOTS);
		if (c->slot_sec[i] == s) {
			*msgs += c->msgs[i];
			*hits += c->hits[i];
		}
	}
}

void clip_chatrate_add(struct clip_chatrate *c, double t, bool hit)
{
	int i = slot_for(c, (long)floor(t));
	c->msgs[i]++;
	if (hit)
		c->hits[i]++;
}

double clip_chat_base_rate(const struct clip_chatrate *c,
			   enum clip_chat_activity act)
{
	static const double preset[6] = {0.0, 5.0, 20.0, 60.0, 200.0, 500.0};
	if ((int)act >= 1 && (int)act <= 5)
		return preset[act];
	return c->auto_rate < 3.0 ? 3.0 : c->auto_rate;
}

float clip_chatrate_score(struct clip_chatrate *c, double t,
			  enum clip_chat_activity act)
{
	long sec = (long)floor(t);
	int burst, hits, past, past_hits;
	sum_range(c, sec - 4, sec, &burst, &hits);

	/* modo automatico: aprende el ritmo normal con el minuto anterior */
	if (c->last_t >= 0.0 && t > c->last_t) {
		double dt = t - c->last_t;
		sum_range(c, sec - 63, sec - 6, &past, &past_hits);
		double rate = past * 60.0 / 58.0;
		double tau = c->t_learn < 120.0 ? 20.0 : 300.0;
		c->auto_rate += (1.0 - exp(-dt / tau)) * (rate - c->auto_rate);
		c->t_learn += dt;
	}
	c->last_t = t;
	if (act == CLIP_CHAT_AUTO && c->t_learn < 60.0)
		return 0.0f; /* el primer minuto solo aprende */

	if (burst < 4)
		return 0.0f; /* tres mensajes no son un pico */
	double base = clip_chat_base_rate(c, act);
	double ratio = burst * 12.0 / base;
	float score = clampf((float)((ratio - 2.5) / 2.5), 0.0f, 1.0f);
	/* oleada de risas o hype en el chat */
	if (hits >= 3 && hits * 10 >= burst * 4)
		score += 0.35f;
	return clampf(score, 0.0f, 1.0f);
}

static const char *const hit_exact[] = {
	"LUL", "LULW", "KEKW", "KEK", "OMEGALUL", "ICANT", "LMAO", "LMFAO",
	"LOL", "lol", "xD", "XD", "xd", "Pog", "PogChamp", "POGGERS", "PogU",
	"POG", "Kreygasm", "PepeLaugh", "pepeLaugh", "EZ", "GG", "gg", "WOW",
	"OMG", "omg", "monkaS", "Clap", "W", NULL};
static const char *const hit_prefix[] = {"jaja", "jeje", "jsjs", "ajaj", "haha",
					 "kkkk", "xdd", "jajs", NULL};

bool clip_chat_is_hit(const char *text)
{
	char tok[64];
	const char *p = text;
	if (!text)
		return false;
	if (strstr(text, "!!!"))
		return true;
	while (*p) {
		while (*p == ' ')
			p++;
		size_t n = 0;
		while (p[n] && p[n] != ' ')
			n++;
		if (n > 0 && n < sizeof(tok)) {
			memcpy(tok, p, n);
			tok[n] = 0;
			for (int i = 0; hit_exact[i]; i++)
				if (strcmp(tok, hit_exact[i]) == 0)
					return true;
			char low[64];
			for (size_t i = 0; i <= n; i++)
				low[i] = (char)tolower((unsigned char)tok[i]);
			for (int i = 0; hit_prefix[i]; i++)
				if (strncmp(low, hit_prefix[i], strlen(hit_prefix[i])) == 0)
					return true;
		}
		p += n;
	}
	return false;
}

int clip_irc_parse(const char *line, char *text, size_t text_size)
{
	if (text_size)
		text[0] = 0;
	if (!line)
		return 0;
	if (line[0] == '@') { /* etiquetas IRCv3 */
		const char *sp = strchr(line, ' ');
		if (!sp)
			return 0;
		line = sp + 1;
	}
	if (strncmp(line, "PING", 4) == 0)
		return 2;
	const char *pm = strstr(line, " PRIVMSG #");
	if (!pm)
		return 0;
	const char *msg = strstr(pm + 10, " :");
	if (!msg)
		return 0;
	msg += 2;
	size_t n = strcspn(msg, "\r\n");
	if (text_size) {
		if (n >= text_size)
			n = text_size - 1;
		memcpy(text, msg, n);
		text[n] = 0;
	}
	return 1;
}

bool clip_channel_clean(const char *in, char *out, size_t out_size)
{
	if (!in || out_size < 2)
		return false;
	const char *p = strstr(in, "twitch.tv/");
	p = p ? p + 10 : in;
	while (*p == ' ' || *p == '#' || *p == '@')
		p++;
	size_t n = 0;
	for (; *p && *p != '/' && *p != '?' && *p != ' '; p++) {
		char ch = (char)tolower((unsigned char)*p);
		if (!(isalnum((unsigned char)ch) || ch == '_'))
			return false;
		if (n + 1 >= out_size || n >= 25)
			return false;
		out[n++] = ch;
	}
	out[n] = 0;
	return n > 0;
}

/* ---------- palabra de activacion ---------- */

void clip_text_normalize(const char *in, char *out, size_t out_size)
{
	size_t o = 0;
	bool space = true;
	if (!out_size)
		return;
	for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p && o + 1 < out_size; p++) {
		char ch = 0;
		if (*p == 0xC3 && p[1]) {
			unsigned char b = p[1] | 0x20; /* mayusculas -> minusculas */
			p++;
			switch (b) {
			case 0xA1: case 0xA0: case 0xA4: case 0xA2: ch = 'a'; break;
			case 0xA9: case 0xA8: case 0xAB: case 0xAA: ch = 'e'; break;
			case 0xAD: case 0xAC: case 0xAF: case 0xAE: ch = 'i'; break;
			case 0xB3: case 0xB2: case 0xB6: case 0xB4: ch = 'o'; break;
			case 0xBA: case 0xB9: case 0xBC: case 0xBB: ch = 'u'; break;
			case 0xB1: ch = 'n'; break;
			case 0xA7: ch = 'c'; break;
			default: ch = 0;
			}
		} else if (isalnum(*p) && *p < 0x80) {
			ch = (char)tolower(*p);
		}
		if (ch) {
			out[o++] = ch;
			space = false;
		} else if (!space) {
			out[o++] = ' ';
			space = true;
		}
	}
	if (o && out[o - 1] == ' ')
		o--;
	out[o] = 0;
}

bool clip_trigger_match(const char *phrases, const char *text)
{
	char t[1024], hay[1030], ph[256], one[256], needle[262];
	if (!phrases || !text)
		return false;
	clip_text_normalize(text, t, sizeof(t));
	snprintf(hay, sizeof(hay), " %s ", t);
	const char *p = phrases;
	while (*p) {
		size_t n = strcspn(p, ",");
		if (n >= sizeof(ph))
			n = sizeof(ph) - 1;
		memcpy(ph, p, n);
		ph[n] = 0;
		clip_text_normalize(ph, one, sizeof(one));
		if (one[0]) {
			snprintf(needle, sizeof(needle), " %s ", one);
			if (strstr(hay, needle))
				return true;
		}
		p += n;
		if (*p == ',')
			p++;
	}
	return false;
}

/* ---------- motor ---------- */

void clip_engine_init(struct clip_engine *e, const struct clip_engine_cfg *cfg)
{
	memset(e, 0, sizeof(*e));
	e->cfg = *cfg;
	if (e->cfg.hold <= 0.0)
		e->cfg.hold = 3.0;
	e->last_trigger = -1e9;
	for (int i = 0; i < CLIP_SIG_COUNT; i++)
		e->sig_t[i] = -1e9;
}

void clip_engine_set(struct clip_engine *e, enum clip_signal s, float score,
		     double t)
{
	if ((int)s < 0 || s >= CLIP_SIG_COUNT)
		return;
	/* se queda con el valor mas alto mientras dure */
	if (t - e->sig_t[s] > e->cfg.hold || score >= e->sig[s]) {
		e->sig[s] = score;
		e->sig_t[s] = t;
	}
}

static float sig_now(const struct clip_engine *e, int s, double t)
{
	return t - e->sig_t[s] <= e->cfg.hold ? e->sig[s] : 0.0f;
}

float clip_engine_score(const struct clip_engine *e, double t)
{
	float v = sig_now(e, CLIP_SIG_VOZ, t), c = sig_now(e, CLIP_SIG_CHAT, t);
	float hi = v > c ? v : c, lo = v > c ? c : v;
	return hi + 0.5f * lo;
}

static void start_pending(struct clip_engine *e, double t, const char *reason,
			  float score)
{
	e->last_trigger = t;
	e->pending = true;
	e->save_at = t + e->cfg.reaction;
	e->pending_score = score;
	snprintf(e->pending_reason, sizeof(e->pending_reason), "%s", reason);
	for (int i = 0; i < CLIP_SIG_COUNT; i++) {
		e->sig[i] = 0.0f;
		e->sig_t[i] = -1e9;
	}
}

bool clip_engine_force(struct clip_engine *e, const char *reason, double t)
{
	if (t - e->last_trigger < 3.0)
		return false;
	if (e->pending) {
		e->ready = true;
		e->ready_score = e->pending_score;
		snprintf(e->ready_reason, sizeof(e->ready_reason), "%s", e->pending_reason);
	}
	start_pending(e, t, reason, 1.0f);
	return true;
}

bool clip_engine_tick(struct clip_engine *e, double t, char *reason,
		      size_t reason_size, float *score)
{
	if (e->ready) {
		e->ready = false;
		if (reason_size)
			snprintf(reason, reason_size, "%s", e->ready_reason);
		if (score)
			*score = e->ready_score;
		return true;
	}
	if (e->pending) {
		if (t < e->save_at)
			return false;
		e->pending = false;
		if (reason_size)
			snprintf(reason, reason_size, "%s", e->pending_reason);
		if (score)
			*score = e->pending_score;
		return true;
	}
	if (t - e->last_trigger < e->cfg.cooldown)
		return false;
	float s = clip_engine_score(e, t);
	if (s < e->cfg.threshold)
		return false;
	char why[96] = "";
	if (sig_now(e, CLIP_SIG_VOZ, t) >= 0.25f)
		snprintf(why, sizeof(why), "voz fuerte");
	if (sig_now(e, CLIP_SIG_CHAT, t) >= 0.25f)
		snprintf(why + strlen(why), sizeof(why) - strlen(why), "%spico de chat",
			 why[0] ? " + " : "");
	start_pending(e, t, why[0] ? why : "momento", s);
	if (e->cfg.reaction <= 0.0)
		return clip_engine_tick(e, t, reason, reason_size, score);
	return false;
}
