/* Clipatron by DarthPoti - pruebas de los detectores y el motor (sin OBS)
 * gcc -O1 -Wall -o test_detect tests/test_detect.c src/detect.c -lm
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/detect.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

static int fails = 0, total = 0;
#define CHECK(cond, ...)                                  \
	do {                                              \
		total++;                                  \
		if (!(cond)) {                            \
			fails++;                          \
			printf("FALLO linea %d: ", __LINE__); \
			printf(__VA_ARGS__);              \
			printf("\n");                     \
		}                                         \
	} while (0)

static float db2rms(float db) { return powf(10.0f, db / 20.0f); }

static void test_volume(void)
{
	struct clip_voldet v;
	clip_voldet_init(&v);
	float maxs = 0;
	/* 30 s hablando normal a -25 dB con pausas de silencio */
	for (int i = 0; i < 3000; i++) {
		float db = (i % 100) < 70 ? -25.0f + (float)((i * 7) % 5) : -70.0f;
		float s = clip_voldet_feed(&v, db2rms(db), 0.01, CLIP_SENS_MEDIA);
		if (s > maxs) maxs = s;
	}
	CHECK(maxs < 0.05f, "hablar normal no debe puntuar (max %.2f)", maxs);
	CHECK(fabsf(v.voice_db + 23.0f) < 3.0f, "voz aprendida %.1f dB", v.voice_db);
	/* grito de 1 s a -3 dB (unos 20 dB por encima) */
	maxs = 0;
	for (int i = 0; i < 100; i++) {
		float s = clip_voldet_feed(&v, db2rms(-3.0f), 0.01, CLIP_SENS_MEDIA);
		if (s > maxs) maxs = s;
	}
	CHECK(maxs > 0.8f, "un grito debe puntuar alto (%.2f)", maxs);
	/* en sensibilidad baja ese grito puntua menos */
	struct clip_voldet b;
	clip_voldet_init(&b);
	for (int i = 0; i < 1000; i++)
		clip_voldet_feed(&b, db2rms(-25.0f), 0.01, CLIP_SENS_BAJA);
	float sb = 0;
	for (int i = 0; i < 100; i++) {
		float s = clip_voldet_feed(&b, db2rms(-10.0f), 0.01, CLIP_SENS_BAJA);
		if (s > sb) sb = s;
	}
	CHECK(sb < 0.3f, "sensibilidad baja ignora subidas de 15 dB (%.2f)", sb);
	/* microfono muy bajo: no hay grito por debajo de -35 dB */
	struct clip_voldet q;
	clip_voldet_init(&q);
	for (int i = 0; i < 1000; i++)
		clip_voldet_feed(&q, db2rms(-60.0f + 15.0f), 0.01, CLIP_SENS_ALTA);
	float sq = clip_voldet_feed(&q, db2rms(-38.0f), 0.5, CLIP_SENS_ALTA);
	CHECK(sq == 0.0f, "nada por debajo de -35 dB (%.2f)", sq);
}

static void test_chat(void)
{
	CHECK(clip_chat_is_hit("KEKW"), "KEKW");
	CHECK(clip_chat_is_hit("jajajaja que bueno"), "jajaja");
	CHECK(clip_chat_is_hit("JAJAJA"), "JAJAJA");
	CHECK(clip_chat_is_hit("vaya jugada LUL"), "LUL");
	CHECK(clip_chat_is_hit("increible!!!"), "!!!");
	CHECK(!clip_chat_is_hit("hola que tal"), "hola no es hit");
	CHECK(!clip_chat_is_hit("Lulu ha llegado"), "Lulu no es LUL");

	char txt[128];
	CHECK(clip_irc_parse(":ana!ana@ana.tmi.twitch.tv PRIVMSG #darthpoti :hola LUL\r\n", txt, sizeof(txt)) == 1 &&
		      strcmp(txt, "hola LUL") == 0, "PRIVMSG -> '%s'", txt);
	CHECK(clip_irc_parse("@badge-info=;color=#FF0000 :a!a@a.tmi.twitch.tv PRIVMSG #x :con: dos puntos", txt, sizeof(txt)) == 1 &&
		      strcmp(txt, "con: dos puntos") == 0, "con etiquetas -> '%s'", txt);
	CHECK(clip_irc_parse("PING :tmi.twitch.tv", txt, sizeof(txt)) == 2, "PING");
	CHECK(clip_irc_parse(":tmi.twitch.tv 001 justinfan123 :Welcome, GLHF!", txt, sizeof(txt)) == 0, "001");

	char ch[32];
	CHECK(clip_channel_clean("https://www.twitch.tv/DarthPoti", ch, sizeof(ch)) && strcmp(ch, "darthpoti") == 0, "url -> %s", ch);
	CHECK(clip_channel_clean(" #Darth_Poti ", ch, sizeof(ch)) && strcmp(ch, "darth_poti") == 0, "# -> %s", ch);
	CHECK(!clip_channel_clean("", ch, sizeof(ch)), "vacio");
	CHECK(!clip_channel_clean("nombre con espacios!", ch, sizeof(ch)) || strcmp(ch, "nombre") == 0, "espacios");

	/* chat medio (60 msg/min): ritmo normal sin pico */
	struct clip_chatrate c;
	clip_chatrate_init(&c);
	float maxs = 0;
	for (int s = 0; s < 120; s++) {
		clip_chatrate_add(&c, s + 0.1, false);
		if (s % 2 == 0) clip_chatrate_add(&c, s + 0.6, false);
		float sc = clip_chatrate_score(&c, s + 0.9, CLIP_CHAT_MEDIO);
		if (sc > maxs) maxs = sc;
	}
	CHECK(maxs == 0.0f, "ritmo normal no puntua (%.2f)", maxs);
	/* pico: 6 mensajes por segundo durante 5 s con risas */
	for (int s = 120; s < 125; s++)
		for (int k = 0; k < 6; k++)
			clip_chatrate_add(&c, s + k * 0.15, k % 2 == 0);
	float peak = clip_chatrate_score(&c, 124.95, CLIP_CHAT_MEDIO);
	CHECK(peak > 0.9f, "pico de chat puntua alto (%.2f)", peak);
	/* el mismo pico en un chat muy activo no es nada */
	float big = clip_chatrate_score(&c, 124.96, CLIP_CHAT_MUY_ACTIVO);
	CHECK(big < 0.4f, "en chat muy activo 36 msg en 5 s no es pico (%.2f)", big);

	/* modo automatico aprende el ritmo */
	struct clip_chatrate a;
	clip_chatrate_init(&a);
	for (int s = 0; s < 300; s++) {
		for (int k = 0; k < 2; k++)
			clip_chatrate_add(&a, s + k * 0.4, false);
		clip_chatrate_score(&a, s + 0.95, CLIP_CHAT_AUTO);
	}
	double base = clip_chat_base_rate(&a, CLIP_CHAT_AUTO);
	CHECK(base > 100 && base < 140, "automatico aprende ~120 msg/min (%.0f)", base);
	float sa = clip_chatrate_score(&a, 300.5, CLIP_CHAT_AUTO);
	CHECK(sa == 0.0f, "ritmo aprendido no puntua (%.2f)", sa);
}

static void test_trigger(void)
{
	char n[64];
	clip_text_normalize("¡CLÍPALO, Ya!", n, sizeof(n));
	CHECK(strcmp(n, "clipalo ya") == 0, "normalizar -> '%s'", n);
	CHECK(clip_trigger_match("clip", "vaya jugada clip"), "clip al final");
	CHECK(clip_trigger_match("Clip", "CLIP"), "mayusculas");
	CHECK(!clip_trigger_match("clip", "un clipeo raro"), "solo palabra completa");
	CHECK(clip_trigger_match("marca eso, clip", "venga marca eso"), "varias frases");
	CHECK(!clip_trigger_match("marca eso", "marca esto"), "frase distinta");
	CHECK(!clip_trigger_match("", "lo que sea"), "vacio no dispara");
	CHECK(clip_trigger_match("guárdalo", "guardalo"), "tildes");
	CHECK(!clip_trigger_match("clip", "clic"), "clic no es clip");
}

static void test_engine(void)
{
	struct clip_engine_cfg cfg = {0.8f, 30.0, 10.0, 3.0};
	struct clip_engine e;
	clip_engine_init(&e, &cfg);
	char why[96];
	float sc;
	/* senal floja sola: nada */
	clip_engine_set(&e, CLIP_SIG_VOZ, 0.5f, 1.0);
	CHECK(!clip_engine_tick(&e, 1.1, why, sizeof(why), &sc), "0,5 no dispara");
	/* voz media + chat medio: 0,6 + 0,3 = 0,9 -> dispara y guarda 10 s despues */
	clip_engine_set(&e, CLIP_SIG_CHAT, 0.6f, 2.0);
	clip_engine_set(&e, CLIP_SIG_VOZ, 0.6f, 2.0);
	CHECK(!clip_engine_tick(&e, 2.1, why, sizeof(why), &sc), "aun no guarda");
	CHECK(e.pending, "queda pendiente");
	CHECK(!clip_engine_tick(&e, 11.0, why, sizeof(why), &sc), "espera la reaccion");
	CHECK(clip_engine_tick(&e, 12.2, why, sizeof(why), &sc), "guarda a los 10 s");
	CHECK(strcmp(why, "voz fuerte + pico de chat") == 0, "motivo '%s'", why);
	/* pausa entre clips */
	clip_engine_set(&e, CLIP_SIG_VOZ, 1.0f, 20.0);
	CHECK(!clip_engine_tick(&e, 20.1, why, sizeof(why), &sc), "en pausa");
	clip_engine_set(&e, CLIP_SIG_VOZ, 1.0f, 33.0);
	clip_engine_tick(&e, 33.1, why, sizeof(why), &sc);
	CHECK(e.pending, "tras la pausa vuelve a disparar");
	CHECK(clip_engine_tick(&e, 43.2, why, sizeof(why), &sc) && strcmp(why, "voz fuerte") == 0, "motivo '%s'", why);
	/* palabra de activacion: salta la pausa */
	CHECK(clip_engine_force(&e, "palabra de activacion", 45.0), "palabra dispara");
	CHECK(!clip_engine_force(&e, "palabra de activacion", 46.0), "no dos veces seguidas");
	/* otra palabra mientras espera la reaccion: dos clips */
	CHECK(clip_engine_force(&e, "palabra de activacion", 50.0), "segunda palabra dispara");
	CHECK(clip_engine_tick(&e, 50.1, why, sizeof(why), &sc), "el primer clip se guarda ya");
	CHECK(!clip_engine_tick(&e, 50.2, why, sizeof(why), &sc), "el segundo espera la reaccion");
	CHECK(clip_engine_tick(&e, 60.1, why, sizeof(why), &sc) && strcmp(why, "palabra de activacion") == 0, "motivo '%s'", why);
	CHECK(!clip_engine_tick(&e, 61.0, why, sizeof(why), &sc), "solo dos clips");
	/* senales viejas caducan */
	clip_engine_set(&e, CLIP_SIG_VOZ, 1.0f, 100.0);
	CHECK(clip_engine_score(&e, 104.0) == 0.0f, "caduca a los 3 s");
}

int main(void)
{
	test_volume();
	test_chat();
	test_trigger();
	test_engine();
	printf("%d de %d comprobaciones correctas\n", total - fails, total);
	return fails ? 1 : 0;
}
