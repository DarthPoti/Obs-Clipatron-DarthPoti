/* Clipatron by DarthPoti - detectores y motor de puntuacion (C puro, sin OBS)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Todo lo de este archivo se puede probar sin OBS (tests/test_detect.c).
 * Los tiempos se pasan en segundos (double) para que las pruebas puedan
 * simular minutos de directo en milisegundos. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* ---------- volumen de la voz ---------- */

/* Sensibilidad: cuantos dB por encima de tu voz normal cuenta como grito */
enum clip_sens { CLIP_SENS_BAJA = 0, CLIP_SENS_MEDIA = 1, CLIP_SENS_ALTA = 2 };

struct clip_voldet {
	float short_db;    /* nivel de los ultimos ~0,3 s */
	float voice_db;    /* nivel normal de tu voz (mediana del ultimo minuto) */
	float hist[61];    /* tiempo hablando en cada nivel, de -60 a 0 dB */
	double t_active;   /* segundos de voz acumulados para aprender */
};

void clip_voldet_init(struct clip_voldet *v);
/* rms: valor eficaz del bloque (0..1); dur: duracion del bloque en s.
 * Devuelve la puntuacion de 0 a 1 de "grito / subida de voz". */
float clip_voldet_feed(struct clip_voldet *v, float rms, double dur,
		       enum clip_sens sens);

/* ---------- chat de Twitch ---------- */

/* Actividad tipica del chat (mensajes por minuto). AUTO aprende sola. */
enum clip_chat_activity {
	CLIP_CHAT_AUTO = 0,
	CLIP_CHAT_MUY_TRANQUILO = 1, /* menos de 10 */
	CLIP_CHAT_TRANQUILO = 2,     /* 10 a 30 */
	CLIP_CHAT_MEDIO = 3,         /* 30 a 100 */
	CLIP_CHAT_ACTIVO = 4,        /* 100 a 300 */
	CLIP_CHAT_MUY_ACTIVO = 5,    /* mas de 300 */
};

#define CLIP_CHAT_SLOTS 64 /* segundos guardados */

struct clip_chatrate {
	long slot_sec[CLIP_CHAT_SLOTS];
	int msgs[CLIP_CHAT_SLOTS];
	int hits[CLIP_CHAT_SLOTS]; /* mensajes con risa o hype */
	double auto_rate;          /* media aprendida, mensajes/minuto */
	double t_learn;            /* segundos aprendiendo */
	double last_t;
};

void clip_chatrate_init(struct clip_chatrate *c);
void clip_chatrate_add(struct clip_chatrate *c, double t, bool hit);
/* Puntuacion de 0 a 1 del pico de chat en el instante t. */
float clip_chatrate_score(struct clip_chatrate *c, double t,
			  enum clip_chat_activity act);
/* mensajes por minuto que se consideran normales para ese ajuste */
double clip_chat_base_rate(const struct clip_chatrate *c,
			   enum clip_chat_activity act);

/* true si el mensaje contiene risas o hype (LUL, KEKW, jajaja, Pog...) */
bool clip_chat_is_hit(const char *text);

/* Analiza una linea IRC de Twitch.
 * Devuelve 1 si es un mensaje del chat (copia el texto en text),
 * 2 si es un PING (hay que responder PONG), 0 en otro caso. */
int clip_irc_parse(const char *line, char *text, size_t text_size);

/* Limpia el nombre del canal: minusculas, sin '#', sin URL.
 * Devuelve false si no queda un nombre valido. */
bool clip_channel_clean(const char *in, char *out, size_t out_size);

/* ---------- palabra de activacion ---------- */

/* Normaliza para comparar: minusculas, sin tildes, espacios simples.
 * Funciona con UTF-8 (letras latinas habituales). */
void clip_text_normalize(const char *in, char *out, size_t out_size);
/* true si alguna de las frases (separadas por comas) aparece en text,
 * como palabras completas. Ambos se normalizan. */
bool clip_trigger_match(const char *phrases, const char *text);


/* ---------- motor ---------- */

enum clip_signal { CLIP_SIG_VOZ = 0, CLIP_SIG_CHAT = 1, CLIP_SIG_COUNT };

struct clip_engine_cfg {
	float threshold;     /* puntuacion para disparar (0,6 / 0,8 / 1,0) */
	double cooldown;     /* pausa minima entre clips, s */
	double reaction;     /* espera tras el momento para captar la reaccion, s */
	double hold;         /* cuanto vale una senal despues de verla, s */
};

struct clip_engine {
	struct clip_engine_cfg cfg;
	float sig[CLIP_SIG_COUNT];
	double sig_t[CLIP_SIG_COUNT];
	double last_trigger;
	bool pending;
	double save_at;
	float pending_score;
	char pending_reason[96];
	/* clip anterior que se guarda ya porque llego otra palabra de
	 * activacion mientras esperaba la reaccion */
	bool ready;
	float ready_score;
	char ready_reason[96];
};

void clip_engine_init(struct clip_engine *e, const struct clip_engine_cfg *cfg);
void clip_engine_set(struct clip_engine *e, enum clip_signal s, float score,
		     double t);
/* Disparo directo (palabra de activacion o atajo). Si ya habia un clip
 * esperando la reaccion, ese se guarda ya y empieza otro: cada palabra es
 * un clip. false si se repite en menos de 3 s (la misma palabra oida dos
 * veces). */
bool clip_engine_force(struct clip_engine *e, const char *reason, double t);
/* Puntuacion combinada actual: la senal mas fuerte + la mitad de la otra */
float clip_engine_score(const struct clip_engine *e, double t);
/* Llamar a menudo. Devuelve true cuando toca guardar el clip; entonces
 * reason y score describen el momento. */
bool clip_engine_tick(struct clip_engine *e, double t, char *reason,
		      size_t reason_size, float *score);
