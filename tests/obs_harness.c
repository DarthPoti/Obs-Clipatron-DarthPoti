/* Clipatron by DarthPoti - prueba con libobs real (Linux, sin interfaz)
 * Carga el modulo, pone el filtro en una fuente que reproduce un WAV de voz
 * y cuenta cuantas veces detecta la palabra de activacion y guarda el clip.
 *
 * uso: harness modulo.so carpeta_data modelo voz.wav esperados [palabra]
 *  esperados: cuantos clips por palabra de activacion deben salir
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <util/threading.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include "../src/wav.h"

static volatile int trigger_logs = 0, save_logs = 0, voice_logs = 0, chat_logs = 0, spike_logs = 0;
static float *wav_data = NULL;
static size_t wav_frames = 0;

static void log_handler(int lvl, const char *fmt, va_list args, void *p)
{
	char buf[4096];
	(void)p;
	vsnprintf(buf, sizeof(buf), fmt, args);
	if (strstr(buf, "[Clipatron] momento detectado: palabra"))
		trigger_logs++;
	if (strstr(buf, "[Clipatron] momento detectado: voz"))
		voice_logs++;
	if (strstr(buf, "[Clipatron] momento detectado: pico de chat"))
		spike_logs++;
	if (strstr(buf, "[Clipatron] leyendo el chat de #"))
		chat_logs++;
	if (strstr(buf, "[Clipatron] guardando clip"))
		save_logs++;
	if (lvl <= LOG_INFO && (strstr(buf, "Clipatron") || strstr(buf, "VoskAPI")))
		printf("%s\n", buf);
}

/* fuente de prueba: 1 s de silencio y despues el WAV */
struct tsrc { obs_source_t *src; pthread_t th; volatile bool stop; };
static const char *ts_name(void *u) { (void)u; return "prueba"; }
static void *ts_thread(void *d)
{
	struct tsrc *t = d;
	float buf[480];
	uint64_t frame = 0;
	uint64_t ts = os_gettime_ns();
	while (!t->stop) {
		for (int i = 0; i < 480; i++, frame++)
			buf[i] = (frame >= 48000 && frame - 48000 < wav_frames) ? wav_data[frame - 48000] : 0.0f;
		struct obs_source_audio a = {0};
		a.data[0] = (uint8_t *)buf;
		a.frames = 480;
		a.speakers = SPEAKERS_MONO;
		a.format = AUDIO_FORMAT_FLOAT;
		a.samples_per_sec = 48000;
		a.timestamp = ts;
		obs_source_output_audio(t->src, &a);
		ts += 10000000;
		os_sleepto_ns(ts);
	}
	return NULL;
}
static void *ts_create(obs_data_t *s, obs_source_t *src)
{
	(void)s;
	struct tsrc *t = bzalloc(sizeof(*t));
	t->src = src;
	pthread_create(&t->th, NULL, ts_thread, t);
	return t;
}
static void ts_destroy(void *d)
{
	struct tsrc *t = d;
	t->stop = true;
	pthread_join(t->th, NULL);
	bfree(t);
}
static struct obs_source_info ts_info = {
	.id = "prueba_voz", .type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_AUDIO, .get_name = ts_name,
	.create = ts_create, .destroy = ts_destroy,
};

int main(int argc, char **argv)
{
	if (argc < 6) {
		fprintf(stderr, "uso: harness modulo.so carpeta_data modelo voz.wav esperados [palabra]\n");
		return 2;
	}
	int want = atoi(argv[5]);
	base_set_log_handler(log_handler, NULL);
	int ch = 0;
	if (!wav_load(argv[4], 48000, &wav_data, &wav_frames, &ch) || ch != 1) {
		printf("WAV no valido (mono)\n");
		return 1;
	}
	printf("voz de prueba: %.1f s\n", wav_frames / 48000.0);
	if (!obs_startup("es-ES", NULL, NULL)) { printf("obs_startup fallo\n"); return 1; }
	struct obs_audio_info ai = {48000, SPEAKERS_STEREO};
	if (!obs_reset_audio(&ai)) { printf("obs_reset_audio fallo\n"); return 1; }
	obs_register_source(&ts_info);

	obs_module_t *mod = NULL;
	int r = obs_open_module(&mod, argv[1], argv[2]);
	if (r != MODULE_SUCCESS || !obs_init_module(mod)) { printf("no se pudo cargar el modulo (%d)\n", r); return 1; }
	printf("modulo cargado\n");

	obs_source_t *src = obs_source_create("prueba_voz", "voz", NULL, NULL);
	obs_data_t *fs = obs_data_create();
	obs_data_set_string(fs, "modelo", argv[3]);
	obs_data_set_string(fs, "palabra", argc > 6 ? argv[6] : "clip");
	/* REACCION=s: espera tras el momento (por defecto 1 s para ir rapido) */
	obs_data_set_int(fs, "reaccion_s", getenv("REACCION") ? atoi(getenv("REACCION")) : 1);
	/* CANAL=nombre: prueba tambien la conexion al chat de Twitch */
	const char *canal = getenv("CANAL");
	obs_data_set_bool(fs, "chat_activo", canal != NULL);
	/* PRECISION=0/1/2: estricta, equilibrada (de serie), permisiva */
	if (getenv("PRECISION"))
		obs_data_set_int(fs, "precision", atoi(getenv("PRECISION")));
	obs_data_set_bool(fs, "voz_activa", true); /* de serie viene apagada */
	obs_data_set_string(fs, "canal", canal ? canal : "");
	obs_source_t *filt = obs_source_create_private("clipatron_audio_filter", "clipatron", fs);
	if (!filt) { printf("no se pudo crear el filtro\n"); return 1; }
	printf("filtro: %s\n", obs_source_get_display_name("clipatron_audio_filter"));
	obs_source_filter_add(src, filt);
	obs_set_output_source(0, src);

	obs_properties_t *props = obs_source_properties(filt);
	int n = 0;
	for (obs_property_t *p = obs_properties_first(props); p; obs_property_next(&p)) n++;
	printf("propiedades: %d\n", n);
	obs_properties_destroy(props);

	/* SEGUNDOS=n: alarga la prueba (para el chat) */
	unsigned ms = (unsigned)(4000 + wav_frames / 48);
	if (getenv("SEGUNDOS"))
		ms = (unsigned)atoi(getenv("SEGUNDOS")) * 1000;
	os_sleep_ms(ms);

	obs_set_output_source(0, NULL);
	obs_source_filter_remove(src, filt);
	obs_source_release(filt);
	obs_source_release(src);
	obs_data_release(fs);
	obs_shutdown();
	printf("palabra de activacion: %d (esperadas %d), voz fuerte: %d, clips pedidos: %d\n",
	       trigger_logs, want, voice_logs, save_logs);
	bool ok = trigger_logs == want && save_logs >= trigger_logs;
	if (getenv("VOZ"))
		ok = ok && voice_logs == atoi(getenv("VOZ"));
	if (canal) {
		printf("chat de Twitch: %s, picos de chat: %d\n", chat_logs ? "conectado" : "SIN CONEXION", spike_logs);
		ok = ok && chat_logs > 0;
		if (getenv("PICOS"))
			ok = ok && spike_logs == atoi(getenv("PICOS"));
	}
	printf(ok ? "PRUEBA OK\n" : "PRUEBA FALLIDA\n");
	return ok ? 0 : 1;
}
