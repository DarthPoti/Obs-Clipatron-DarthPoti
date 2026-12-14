/*
 * Clipatron by DarthPoti - filtro de audio que detecta los mejores momentos
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Se pone en la fuente del microfono. No cambia el audio: solo escucha.
 *  - Palabra de activacion: la dices y se guarda el clip (Vosk, sin internet).
 *  - Voz fuerte: gritos o subidas de voz respecto a tu voz normal.
 *  - Chat de Twitch: picos de mensajes y oleadas de risas (LUL, KEKW, jaja).
 * Un motor suma las senales y, si pasan del umbral, guarda el clip con el
 * buffer de repeticion de OBS unos segundos despues (para captar la reaccion).
 */
#include <obs-module.h>
#include <media-io/audio-resampler.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "vosk_api.h"
#include "detect.h"
#include "chat.h"
#include "replay.h"
#include "twitch.h"

#define T_(s) obs_module_text(s)
#define REC_RATE 16000
#define REC_QUEUE_LEN (REC_RATE * 4)
#define REC_CHUNK 1600 /* 100 ms */
/* palabras parecidas a las de activacion habituales y muy frecuentes */
#define DECOYS "clic,chip,lista,listo,si,no,que,vale,bien,mira,dale,venga,eso,esto,vamos,tio,bueno"
/* palabras de enlace: con una frase de activacion (por ejemplo «marca eso»)
 * dejan que el modelo oiga «la marca» como lo que es y no fuerce la frase */
#define DECOYS_FRASE "el,la,los,las,lo,le,de,a,en,un,una,y,me,te,se,mi,tu"

extern void clipatron_add_info(obs_properties_t *props, const char *text);

enum { DEST_PC = 0, DEST_TWITCH = 1, DEST_AMBOS = 2 };
enum { PREC_ESTRICTA = 0, PREC_EQUILIBRADA = 1, PREC_PERMISIVA = 2 };

/* palabra oida por un reconocedor, con su tiempo dentro del audio */
struct heard {
	char w[48];
	double s, e, conf;
};
/* activacion oida por el reconocedor de escucha, pendiente de contrastar */
struct pending_hit {
	bool used;
	char phrase[128]; /* frase normalizada */
	char text[160];
	double s, e, conf;
};
#define HEARD_MAX 128
#define PENDING_MAX 4

struct clipatron {
	obs_source_t *source;

	/* ajustes (protegidos por mtx) */
	pthread_mutex_t mtx;
	bool trigger_on, voice_on, chat_on, autostart, paused;
	char *phrases;
	char *model_path;
	char *channel;
	enum clip_sens sens;
	enum clip_chat_activity activity;
	struct clip_engine engine;
	struct clip_chatrate chatrate;
	char vocab_status[512];
	char prev_text[128]; /* ultimo texto final oido (solo hilo de voz) */
	double prev_time;
	int precision; /* PREC_* */
	int destino; /* DEST_* */
	int duracion;
	bool tw_marker;
	char tw_title[141];

	/* audio (solo hilo de audio) */
	struct clip_voldet vol;
	audio_resampler_t *resampler;
	uint32_t sample_rate;
	float *mono;
	size_t mono_cap;

	/* reconocedor de voz */
	pthread_t rec_thread;
	bool rec_thread_ok;
	os_event_t *wake;
	volatile bool stop;
	volatile bool reload_model, rebuild_grammar;
	pthread_mutex_t q_mtx;
	int16_t *queue;
	size_t q_head, q_count;
	VoskModel *model;
	/* Dos reconocedores oyen el mismo audio (solo hilo de voz):
	 * - rec ("escucha"): conoce tus frases y poco mas. No se le escapa tu
	 *   palabra, pero tambien cree oirla donde no esta.
	 * - rec_b ("contraste"): conoce ademas el vocabulario normal. Si en ese
	 *   mismo instante oye con claridad otra cosa, la activacion no cuenta. */
	VoskRecognizer *rec, *rec_b;
	double stream_t;  /* segundos de audio dados a los dos */
	double b_done;    /* hasta donde ha cerrado resultados rec_b */
	struct heard heard[HEARD_MAX];
	size_t heard_n;   /* total anadidas (indice circular) */
	struct pending_hit pend[PENDING_MAX];
	char *loaded_model_path;

	/* motor */
	pthread_t eng_thread;
	bool eng_thread_ok;

	/* chat */
	struct clip_chat *chat;
	char chat_channel[32];

	obs_hotkey_id hk_clip;
	obs_hotkey_pair_id hk_pause;
	bool hk_done; /* atajos ya registrados en la fuente del micro */
	bool autostart_ref;
};

static double now_s(void)
{
	return (double)os_gettime_ns() / 1e9;
}

static const char *cp_get_name(void *unused)
{
	(void)unused;
	return T_("Clipatron");
}

/* ---------- palabra de activacion (Vosk) ---------- */

/* minusculas ASCII; las letras con tilde se dejan como estan (el modelo
 * las tiene en minuscula) */
/* cuantas entradas tiene la gramatica (cuenta las comas de separacion) */
static size_t count_words(const char *grm)
{
	size_t n = 1;
	for (const char *c = grm; *c; c++)
		if (c[0] == '"' && c[1] == ',')
			n++;
	return n;
}

static void lower_ascii(char *s)
{
	for (; *s; s++)
		if (*s >= 'A' && *s <= 'Z')
			*s = (char)(*s - 'A' + 'a');
}

/* Construye la gramatica ["frase 1", "frase 2", "[unk]"] y comprueba que el
 * modelo conoce cada palabra. Devuelve NULL si no queda ninguna frase. */
static char *build_grammar(struct clipatron *cp, const char *phrases, bool big)
{
	struct dstr g = {0}, unknown = {0};
	int ok_phrases = 0;
	dstr_copy(&g, "[");
	const char *p = phrases ? phrases : "";
	while (*p) {
		size_t n = strcspn(p, ",");
		char *ph = bstrdup_n(p, n);
		/* quita espacios de los extremos */
		char *s = ph;
		while (*s == ' ')
			s++;
		size_t l = strlen(s);
		while (l && s[l - 1] == ' ')
			s[--l] = 0;
		lower_ascii(s);
		bool all_known = *s != 0;
		for (const char *w = s; *w;) {
			size_t wl = strcspn(w, " ");
			if (wl) {
				char *word = bstrdup_n(w, wl);
				if (cp->model && vosk_model_find_word(cp->model, word) < 0) {
					all_known = false;
					if (unknown.len)
						dstr_cat(&unknown, ", ");
					dstr_cat(&unknown, word);
				}
				bfree(word);
			}
			w += wl;
			while (*w == ' ')
				w++;
		}
		if (all_known && !strchr(s, '"') && !strchr(s, '\\')) {
			dstr_catf(&g, "%s\"%s\"", ok_phrases ? ", " : "", s);
			ok_phrases++;
		}
		bfree(ph);
		p += n;
		if (*p == ',')
			p++;
	}
	if (ok_phrases) {
		/* senuelos que no sean una de tus frases. Si hay frases de varias
		 * palabras, se anaden palabras de enlace y cada palabra suelta de
		 * tus frases: asi una frase dicha a medias no se completa sola (la
		 * frase entera se sigue reconociendo, porque se compara el texto) */
		struct dstr all = {0}, added = {0};
		dstr_copy(&all, DECOYS);
		if (strchr(phrases, ' ')) {
			dstr_cat(&all, "," DECOYS_FRASE ",");
			for (const char *c = phrases; *c; c++)
				dstr_cat_ch(&all, *c == ' ' ? ',' : *c);
		}
		/* vocabulario normal del espanol (las ~3000 palabras mas usadas):
		 * sin el, el modelo solo conocia tu palabra y unas pocas mas, y al
		 * oir cualquier otra cosa elegia tu palabra (con «handicap», un
		 * clip falso cada minuto). Con el, lo que dices se reconoce como
		 * lo que es. Medido con 600 frases reales: de 101 falsos en 300
		 * frases a 0, y la palabra de verdad sigue saltando (98 de 102). */
		char *vf = big ? obs_module_file("vocabulario-es.txt") : NULL;
		char *vocab = vf ? os_quick_read_utf8_file(vf) : NULL;
		bfree(vf);
		if (!big) {
			/* el reconocedor de escucha va sin vocabulario */
		} else if (vocab) {
			dstr_cat(&all, ",");
			for (const char *c = vocab; *c; c++)
				dstr_cat_ch(&all, (*c == '\n' || *c == '\r' || *c == ' ') ? ',' : *c);
			bfree(vocab);
		} else {
			blog(LOG_WARNING, "[Clipatron] falta vocabulario-es.txt: puede haber clips falsos");
		}
		dstr_copy(&added, ",");
		const char *dec = all.array;
		while (dec && *dec) {
			size_t dn = strcspn(dec, ",");
			char *d = bstrdup_n(dec, dn);
			lower_ascii(d);
			struct dstr key = {0};
			dstr_printf(&key, ",%s,", d);
			if (*d && !strstr(added.array, key.array) && !clip_trigger_match(phrases, d) &&
			    !strchr(d, '"') && !strchr(d, '\\') &&
			    (!cp->model || vosk_model_find_word(cp->model, d) >= 0)) {
				dstr_catf(&g, ", \"%s\"", d);
				dstr_catf(&added, "%s,", d);
			}
			dstr_free(&key);
			bfree(d);
			dec += dn;
			while (*dec == ',')
				dec++;
		}
		dstr_free(&all);
		dstr_free(&added);
	}
	dstr_cat(&g, ok_phrases ? ", \"[unk]\"]" : "]");

	pthread_mutex_lock(&cp->mtx);
	if (!cp->model)
		snprintf(cp->vocab_status, sizeof(cp->vocab_status), "%s", T_("Trigger.SinModelo"));
	else if (unknown.len)
		snprintf(cp->vocab_status, sizeof(cp->vocab_status), T_("Trigger.Desconocida"),
			 unknown.array);
	else if (!ok_phrases)
		snprintf(cp->vocab_status, sizeof(cp->vocab_status), "%s", T_("Trigger.Vacia"));
	else
		snprintf(cp->vocab_status, sizeof(cp->vocab_status), "%s", T_("Trigger.Ok"));
	pthread_mutex_unlock(&cp->mtx);
	if (unknown.len && !big)
		blog(LOG_WARNING, "[Clipatron] el modelo de voz no conoce: %s", unknown.array);
	dstr_free(&unknown);
	if (!ok_phrases) {
		dstr_free(&g);
		return NULL;
	}
	return g.array;
}

static void free_recognizers(struct clipatron *cp);

static void load_model(struct clipatron *cp)
{
	pthread_mutex_lock(&cp->mtx);
	char *mp = bstrdup(cp->model_path);
	cp->reload_model = false;
	pthread_mutex_unlock(&cp->mtx);
	if (cp->model && cp->loaded_model_path && mp && strcmp(mp, cp->loaded_model_path) == 0) {
		bfree(mp);
		return;
	}
	free_recognizers(cp);
	if (cp->model) {
		vosk_model_free(cp->model);
		cp->model = NULL;
	}
	bfree(cp->loaded_model_path);
	cp->loaded_model_path = mp;
	if (!mp || !*mp)
		return;
	cp->model = vosk_model_new(mp);
	if (cp->model)
		blog(LOG_INFO, "[Clipatron] modelo de voz cargado: %s", mp);
	else
		blog(LOG_ERROR, "[Clipatron] no se pudo cargar el modelo de voz en '%s'", mp);
	cp->rebuild_grammar = true;
}

static void free_recognizers(struct clipatron *cp)
{
	if (cp->rec)
		vosk_recognizer_free(cp->rec);
	if (cp->rec_b)
		vosk_recognizer_free(cp->rec_b);
	cp->rec = cp->rec_b = NULL;
	cp->stream_t = cp->b_done = 0.0;
	cp->heard_n = 0;
	memset(cp->pend, 0, sizeof(cp->pend));
	cp->prev_text[0] = 0;
}

static void rebuild_recognizer(struct clipatron *cp)
{
	cp->rebuild_grammar = false;
	free_recognizers(cp);
	pthread_mutex_lock(&cp->mtx);
	char *phrases = bstrdup(cp->phrases);
	pthread_mutex_unlock(&cp->mtx);
	char *grm = build_grammar(cp, phrases, false);
	char *grm_b = build_grammar(cp, phrases, true);
	if (cp->model && grm && grm_b) {
		cp->rec = vosk_recognizer_new_grm(cp->model, (float)REC_RATE, grm);
		cp->rec_b = vosk_recognizer_new_grm(cp->model, (float)REC_RATE, grm_b);
		if (cp->rec && cp->rec_b) {
			/* tiempos y confianza por palabra */
			vosk_recognizer_set_words(cp->rec, 1);
			vosk_recognizer_set_words(cp->rec_b, 1);
			blog(LOG_INFO, "[Clipatron] palabra de activacion: \"%s\" (vocabulario de contraste: %d palabras)",
			     phrases, (int)count_words(grm_b));
		} else {
			free_recognizers(cp);
		}
	}
	bfree(grm);
	bfree(grm_b);
	bfree(phrases);
}

/* Lee {"result":[{"conf","start","end","word"}...],"text":"..."} */
static size_t parse_result(const char *json, struct heard *out, size_t max, char *text, size_t text_size)
{
	size_t n = 0;
	if (text_size)
		text[0] = 0;
	obs_data_t *d = obs_data_create_from_json(json);
	if (!d)
		return 0;
	if (text_size)
		snprintf(text, text_size, "%s", obs_data_get_string(d, "text"));
	obs_data_array_t *res = obs_data_get_array(d, "result");
	size_t total = res ? obs_data_array_count(res) : 0;
	for (size_t i = 0; i < total && n < max; i++) {
		obs_data_t *it = obs_data_array_item(res, i);
		clip_text_normalize(obs_data_get_string(it, "word"), out[n].w, sizeof(out[n].w));
		out[n].s = obs_data_get_double(it, "start");
		out[n].e = obs_data_get_double(it, "end");
		out[n].conf = obs_data_get_double(it, "conf");
		obs_data_release(it);
		if (out[n].w[0])
			n++;
	}
	obs_data_array_release(res);
	obs_data_release(d);
	return n;
}

/* Parte una frase normalizada en palabras (modifica ph). */
static size_t split_words(char *ph, char **tok, size_t max)
{
	size_t nt = 0;
	for (char *c = ph; *c && nt < max;) {
		while (*c == ' ')
			c++;
		if (!*c)
			break;
		tok[nt++] = c;
		while (*c && *c != ' ')
			c++;
		if (*c)
			*c++ = 0;
	}
	return nt;
}

/* Busca tus frases enteras en las palabras de un resultado. Devuelve true
 * con la mejor coincidencia: su confianza (la de su palabra mas dudosa),
 * cuando empieza y acaba, y la frase. */
static bool find_trigger(const char *phrases, const struct heard *w, size_t nw, struct pending_hit *hit)
{
	bool found = false;
	const char *p = phrases ? phrases : "";
	while (*p) {
		size_t n = strcspn(p, ",");
		char raw[256], ph[256], copy[256];
		if (n >= sizeof(raw))
			n = sizeof(raw) - 1;
		memcpy(raw, p, n);
		raw[n] = 0;
		clip_text_normalize(raw, ph, sizeof(ph));
		snprintf(copy, sizeof(copy), "%s", ph);
		char *tok[16];
		size_t nt = split_words(copy, tok, 16);
		for (size_t i = 0; nt && i + nt <= nw; i++) {
			double m = 1.0;
			size_t k = 0;
			for (; k < nt; k++) {
				if (strcmp(w[i + k].w, tok[k]) != 0)
					break;
				if (w[i + k].conf < m)
					m = w[i + k].conf;
			}
			if (k == nt && (!found || m > hit->conf)) {
				found = true;
				hit->conf = m;
				hit->s = w[i].s;
				hit->e = w[i + nt - 1].e;
				snprintf(hit->phrase, sizeof(hit->phrase), "%.127s", ph);
			}
		}
		p += strcspn(p, ",");
		if (*p == ',')
			p++;
	}
	return found;
}

static void fire_trigger(struct clipatron *cp, const char *text, const char *detail)
{
	pthread_mutex_lock(&cp->mtx);
	bool ok = !cp->paused && cp->trigger_on;
	bool fired = ok && clip_engine_force(&cp->engine, "palabra de activacion", now_s());
	pthread_mutex_unlock(&cp->mtx);
	if (fired)
		blog(LOG_INFO, "[Clipatron] momento detectado: palabra de activacion (\"%s\"%s)", text, detail);
}

/* Resultado final del reconocedor de escucha: si trae una de tus frases,
 * queda pendiente de contrastar. Solo se miran resultados finales (cuando
 * acabas la frase o haces una pausa): mientras hablas el reconocedor
 * prueba hipotesis que luego descarta, y con ellas salian clips falsos. */
static void on_listen_result(struct clipatron *cp, const char *json)
{
	struct heard w[64];
	char text[512];
	size_t nw = parse_result(json, w, 64, text, sizeof(text));
	if (!text[0])
		return;
	if (getenv("CLIPATRON_DEBUG"))
		blog(LOG_INFO, "[Clipatron] oido: %s", text);
	pthread_mutex_lock(&cp->mtx);
	char *phrases = bstrdup(cp->phrases);
	pthread_mutex_unlock(&cp->mtx);
	struct pending_hit hit = {0};
	if (find_trigger(phrases, w, nw, &hit)) {
		hit.used = true;
		snprintf(hit.text, sizeof(hit.text), "%.150s", text);
		size_t slot = 0;
		for (size_t i = 0; i < PENDING_MAX; i++)
			if (!cp->pend[i].used) {
				slot = i;
				break;
			}
		cp->pend[slot] = hit;
		cp->prev_text[0] = 0;
	} else {
		/* una pausa a mitad de frase («marca... eso») parte lo oido en
		 * dos: se compara tambien con el final anterior si fue hace poco.
		 * Ahi no hay tiempos que contrastar y cuenta directamente. */
		double t_now = now_s();
		char both[1100];
		bool joined = cp->prev_text[0] && t_now - cp->prev_time < 2.5;
		if (joined)
			snprintf(both, sizeof(both), "%s %s", cp->prev_text, text);
		if (joined && clip_trigger_match(phrases, both)) {
			cp->prev_text[0] = 0;
			fire_trigger(cp, both, ", frase con pausa");
		} else {
			const char *tail = text;
			size_t tl = strlen(tail);
			if (tl >= sizeof(cp->prev_text)) /* basta con el final */
				tail += tl - (sizeof(cp->prev_text) - 1);
			snprintf(cp->prev_text, sizeof(cp->prev_text), "%.127s", tail);
			cp->prev_time = t_now;
		}
	}
	bfree(phrases);
}

/* Resultado final del reconocedor de contraste: se apuntan sus palabras. */
static void on_contrast_result(struct clipatron *cp, const char *json)
{
	struct heard w[64];
	size_t nw = parse_result(json, w, 64, NULL, 0);
	for (size_t i = 0; i < nw; i++)
		cp->heard[cp->heard_n++ % HEARD_MAX] = w[i];
	cp->b_done = cp->stream_t;
}

/* Contrasta una activacion pendiente con lo que oyo el otro reconocedor
 * en ese mismo instante.
 *   suya:  confianza con la que el de contraste oyo tambien tu frase (-1 no)
 *   otra:  confianza con la que oyo OTRA palabra en ese hueco (0 = nada)
 * Medido con 8 palabras, 224 min de habla real sin ellas y 432 voces de
 * prueba diciendolas (clips falsos / aciertos con voces de prueba):
 *   sin contraste 116 / 88 %; permisiva 25 / 84 %; equilibrada 4 / 78 %;
 *   estricta 1 / 63 %. Con habla real las tres aciertan 28-29 de 30. */
static void decide_hit(struct clipatron *cp, struct pending_hit *h)
{
	char copy[128];
	char *tok[16];
	snprintf(copy, sizeof(copy), "%s", h->phrase);
	size_t nt = split_words(copy, tok, 16);
	double tokc[16];
	for (size_t k = 0; k < nt; k++)
		tokc[k] = -1.0;
	double other = 0.0, len = h->e - h->s;
	if (len < 0.05)
		len = 0.05;
	size_t have = cp->heard_n < HEARD_MAX ? cp->heard_n : HEARD_MAX;
	for (size_t i = 0; i < have; i++) {
		const struct heard *b = &cp->heard[i];
		double ov = (h->e < b->e ? h->e : b->e) - (h->s > b->s ? h->s : b->s);
		if (ov <= 0.0)
			continue;
		bool mine = false;
		for (size_t k = 0; k < nt; k++)
			if (strcmp(b->w, tok[k]) == 0) {
				mine = true;
				if (b->conf > tokc[k])
					tokc[k] = b->conf;
			}
		if (!mine) {
			double f = 2.0 * ov / len;
			double c = b->conf * (f < 1.0 ? f : 1.0);
			if (c > other)
				other = c;
		}
	}
	double own = nt ? 1.0 : -1.0;
	for (size_t k = 0; k < nt; k++)
		if (tokc[k] < own)
			own = tokc[k];
	pthread_mutex_lock(&cp->mtx);
	int prec = cp->precision;
	pthread_mutex_unlock(&cp->mtx);
	bool ok;
	if (prec == PREC_ESTRICTA)
		ok = own >= 0.5;
	else if (prec == PREC_PERMISIVA)
		ok = own >= 0.4 || other < 0.6;
	else
		ok = own >= 0.4 || (h->conf >= 0.95 && other < 0.5);
	char detail[96];
	snprintf(detail, sizeof(detail), ", confianza %.2f, contraste %.2f, otra %.2f", h->conf, own, other);
	if (ok)
		fire_trigger(cp, h->text, detail);
	else
		blog(LOG_INFO, "[Clipatron] palabra de activacion dudosa, no cuenta (\"%s\"%s)", h->text, detail);
	h->used = false;
}

static void feed_recognizers(struct clipatron *cp, const int16_t *chunk, size_t got)
{
	if (vosk_recognizer_accept_waveform_s(cp->rec, chunk, (int)got) == 1)
		on_listen_result(cp, vosk_recognizer_result(cp->rec));
	bool b_final = vosk_recognizer_accept_waveform_s(cp->rec_b, chunk, (int)got) == 1;
	cp->stream_t += (double)got / REC_RATE;
	if (b_final)
		on_contrast_result(cp, vosk_recognizer_result(cp->rec_b));
	for (size_t i = 0; i < PENDING_MAX; i++) {
		struct pending_hit *h = &cp->pend[i];
		if (!h->used)
			continue;
		if (cp->b_done < h->e + 0.05) {
			/* el de contraste aun no ha cerrado ese trozo: se espera
			 * hasta 2,5 s y entonces se le pide que cierre */
			if (cp->stream_t - h->e < 2.5)
				continue;
			on_contrast_result(cp, vosk_recognizer_final_result(cp->rec_b));
		}
		decide_hit(cp, h);
	}
}

static void *rec_thread(void *data)
{
	struct clipatron *cp = data;
	int16_t chunk[REC_CHUNK];
	os_set_thread_name("clipatron-voz");
	vosk_set_log_level(-1);
	load_model(cp);
	rebuild_recognizer(cp);
	while (!cp->stop) {
		os_event_timedwait(cp->wake, 100);
		if (cp->stop)
			break;
		if (cp->reload_model)
			load_model(cp);
		if (cp->rebuild_grammar)
			rebuild_recognizer(cp);
		for (;;) {
			/* sin reconocedor (modelo cargando) el audio se queda en la cola
			 * (guarda los ultimos 4 s) en vez de tirarse a medias */
			if (!cp->rec)
				break;
			pthread_mutex_lock(&cp->q_mtx);
			size_t got = cp->q_count < REC_CHUNK ? cp->q_count : REC_CHUNK;
			for (size_t i = 0; i < got; i++)
				chunk[i] = cp->queue[(cp->q_head + i) % REC_QUEUE_LEN];
			cp->q_head = (cp->q_head + got) % REC_QUEUE_LEN;
			cp->q_count -= got;
			pthread_mutex_unlock(&cp->q_mtx);
			if (!got)
				break;
			feed_recognizers(cp, chunk, got);
		}
	}
	return NULL;
}

static void push_to_recognizer(struct clipatron *cp, const float *mono, uint32_t frames)
{
	uint8_t *out[MAX_AV_PLANES] = {0};
	uint32_t out_frames = 0;
	uint64_t ts = 0;
	const uint8_t *in[MAX_AV_PLANES] = {(const uint8_t *)mono};
	if (!cp->resampler) {
		struct resample_info src = {cp->sample_rate, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_MONO};
		struct resample_info dst = {REC_RATE, AUDIO_FORMAT_16BIT, SPEAKERS_MONO};
		cp->resampler = audio_resampler_create(&dst, &src);
		if (!cp->resampler)
			return;
	}
	if (!audio_resampler_resample(cp->resampler, out, &out_frames, &ts, in, frames))
		return;
	const int16_t *s = (const int16_t *)out[0];
	pthread_mutex_lock(&cp->q_mtx);
	if (cp->q_count + out_frames > REC_QUEUE_LEN)
		cp->q_count = 0; /* va con retraso: se descarta lo viejo */
	for (uint32_t i = 0; i < out_frames; i++) {
		cp->queue[(cp->q_head + cp->q_count) % REC_QUEUE_LEN] = s[i];
		cp->q_count++;
	}
	pthread_mutex_unlock(&cp->q_mtx);
	os_event_signal(cp->wake);
}

/* ---------- audio ---------- */

static struct obs_audio_data *cp_filter_audio(void *data, struct obs_audio_data *audio)
{
	struct clipatron *cp = data;
	uint32_t frames = audio->frames;
	size_t ch = audio_output_get_channels(obs_get_audio());
	if (!frames || !ch)
		return audio;
	if (cp->mono_cap < frames) {
		cp->mono = brealloc(cp->mono, frames * sizeof(float));
		cp->mono_cap = frames;
	}
	double sum = 0.0;
	for (uint32_t i = 0; i < frames; i++) {
		float m = 0.0f;
		for (size_t c = 0; c < ch; c++) {
			const float *p = (const float *)audio->data[c];
			if (p)
				m += p[i];
		}
		m /= (float)ch;
		cp->mono[i] = m;
		sum += (double)m * m;
	}
	float rms = (float)sqrt(sum / frames);

	pthread_mutex_lock(&cp->mtx);
	bool voice = cp->voice_on && !cp->paused;
	bool trig = cp->trigger_on && !cp->paused;
	enum clip_sens sens = cp->sens;
	pthread_mutex_unlock(&cp->mtx);

	float s = clip_voldet_feed(&cp->vol, rms, (double)frames / cp->sample_rate, sens);
	if (voice && s > 0.0f) {
		pthread_mutex_lock(&cp->mtx);
		clip_engine_set(&cp->engine, CLIP_SIG_VOZ, s, now_s());
		pthread_mutex_unlock(&cp->mtx);
	}
	if (trig)
		push_to_recognizer(cp, cp->mono, frames);
	return audio;
}

/* ---------- chat ---------- */

static void on_chat(void *param, const char *text)
{
	struct clipatron *cp = param;
	bool hit = clip_chat_is_hit(text);
	pthread_mutex_lock(&cp->mtx);
	clip_chatrate_add(&cp->chatrate, now_s(), hit);
	pthread_mutex_unlock(&cp->mtx);
}

static void update_chat(struct clipatron *cp)
{
	char clean[32] = "";
	pthread_mutex_lock(&cp->mtx);
	bool want = cp->chat_on && cp->channel && clip_channel_clean(cp->channel, clean, sizeof(clean));
	pthread_mutex_unlock(&cp->mtx);
	if (!want)
		clean[0] = 0;
	if (strcmp(clean, cp->chat_channel) == 0)
		return;
	if (cp->chat) {
		clip_chat_stop(cp->chat);
		cp->chat = NULL;
	}
	snprintf(cp->chat_channel, sizeof(cp->chat_channel), "%s", clean);
	if (clean[0]) {
		pthread_mutex_lock(&cp->mtx);
		clip_chatrate_init(&cp->chatrate);
		pthread_mutex_unlock(&cp->mtx);
		cp->chat = clip_chat_start(clean, on_chat, cp);
	}
}

/* ---------- motor ---------- */

static void hk_clip(void *data, obs_hotkey_id id, obs_hotkey_t *hk, bool pressed);
static bool hk_on(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk, bool pressed);
static bool hk_off(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk, bool pressed);

/* Atajos en la fuente a la que esta puesto el filtro (el micro): salen en
 * Ajustes > Atajos de teclado bajo el nombre del micro y se guardan con el.
 * El padre no se conoce al crear el filtro, por eso se hace desde el hilo. */
static void register_hotkeys(struct clipatron *cp)
{
	if (cp->hk_done)
		return;
	obs_source_t *parent = obs_filter_get_parent(cp->source);
	if (!parent)
		return;
	cp->hk_done = true;
	cp->hk_clip = obs_hotkey_register_source(parent, "clipatron.clip", T_("Atajo.Clip"), hk_clip, cp);
	cp->hk_pause = obs_hotkey_pair_register_source(parent, "clipatron.activar", T_("Atajo.Activar"),
						       "clipatron.pausar", T_("Atajo.Pausar"), hk_on, hk_off, cp, cp);
	blog(cp->hk_clip != OBS_INVALID_HOTKEY_ID ? LOG_INFO : LOG_WARNING,
	     "[Clipatron] atajos de teclado en \"%s\"%s", obs_source_get_name(parent),
	     cp->hk_clip != OBS_INVALID_HOTKEY_ID ? "" : " (no se pudieron registrar)");
}

static void *eng_thread(void *data)
{
	struct clipatron *cp = data;
	os_set_thread_name("clipatron-motor");
	while (!cp->stop) {
		os_sleep_ms(100);
		register_hotkeys(cp);
		double t = now_s();
		char why[96];
		float score = 0.0f;
		pthread_mutex_lock(&cp->mtx);
		if (cp->chat_on && cp->chat && !cp->paused) {
			float c = clip_chatrate_score(&cp->chatrate, t, cp->activity);
			if (c > 0.0f)
				clip_engine_set(&cp->engine, CLIP_SIG_CHAT, c, t);
		}
		bool was_pending = cp->engine.pending;
		bool fire = clip_engine_tick(&cp->engine, t, why, sizeof(why), &score);
		bool started = !was_pending && cp->engine.pending;
		char started_why[96];
		snprintf(started_why, sizeof(started_why), "%s", cp->engine.pending_reason);
		float started_score = cp->engine.pending_score;
		double wait = cp->engine.cfg.reaction;
		int dest = cp->destino, dur = cp->duracion;
		bool marker = cp->tw_marker;
		char title[141];
		snprintf(title, sizeof(title), "%s", cp->tw_title);
		pthread_mutex_unlock(&cp->mtx);
		if (started && strcmp(started_why, "palabra de activacion") != 0)
			blog(LOG_INFO, "[Clipatron] momento detectado: %s (puntuacion %.2f); se guarda en %.0f s",
			     started_why, started_score, wait);
		if (fire && dest != DEST_TWITCH)
			clip_replay_request(why, score);
		if (fire && dest != DEST_PC) {
			blog(LOG_INFO, "[Clipatron] pidiendo clip en Twitch: %s", why);
			clip_twitch_request(why, dur, title, marker);
		}
	}
	return NULL;
}

/* ---------- ajustes ---------- */

static float threshold_for(int level)
{
	static const float th[3] = {1.0f, 0.8f, 0.6f};
	return th[level >= 0 && level <= 2 ? level : 1];
}

static void cp_update(void *data, obs_data_t *settings)
{
	struct clipatron *cp = data;
	const char *phrases = obs_data_get_string(settings, "palabra");
	const char *model = obs_data_get_string(settings, "modelo");
	bool trigger_on = obs_data_get_bool(settings, "palabra_activa");

	pthread_mutex_lock(&cp->mtx);
	bool phrases_changed = !cp->phrases || strcmp(cp->phrases, phrases) != 0;
	bool model_changed = !cp->model_path || strcmp(cp->model_path, model) != 0;
	bfree(cp->phrases);
	cp->phrases = bstrdup(phrases);
	bfree(cp->model_path);
	cp->model_path = bstrdup(model);
	bfree(cp->channel);
	cp->channel = bstrdup(obs_data_get_string(settings, "canal"));
	cp->trigger_on = trigger_on;
	cp->voice_on = obs_data_get_bool(settings, "voz_activa");
	cp->chat_on = obs_data_get_bool(settings, "chat_activo");
	cp->sens = (enum clip_sens)obs_data_get_int(settings, "voz_sensibilidad");
	cp->precision = (int)obs_data_get_int(settings, "precision");
	cp->activity = (enum clip_chat_activity)obs_data_get_int(settings, "chat_actividad");
	bool autostart = obs_data_get_bool(settings, "auto_buffer");
	cp->destino = (int)obs_data_get_int(settings, "destino");
	cp->duracion = (int)obs_data_get_int(settings, "duracion_s");
	cp->tw_marker = obs_data_get_bool(settings, "twitch_marcador");
	snprintf(cp->tw_title, sizeof(cp->tw_title), "%s", obs_data_get_string(settings, "twitch_titulo"));
	cp->engine.cfg.threshold = threshold_for((int)obs_data_get_int(settings, "sensibilidad"));
	cp->engine.cfg.cooldown = (double)obs_data_get_int(settings, "pausa_s");
	cp->engine.cfg.reaction = (double)obs_data_get_int(settings, "reaccion_s");
	pthread_mutex_unlock(&cp->mtx);

	if (autostart != cp->autostart_ref) {
		clip_replay_autostart_ref(autostart);
		cp->autostart_ref = autostart;
	}
	if (model_changed)
		cp->reload_model = true;
	if (phrases_changed)
		cp->rebuild_grammar = true;
	os_event_signal(cp->wake);
	update_chat(cp);
}

static void cp_defaults(obs_data_t *s)
{
	obs_data_set_default_bool(s, "palabra_activa", true);
	obs_data_set_default_string(s, "palabra", "clip");
	char *model = obs_module_file("modelo-es");
	obs_data_set_default_string(s, "modelo", model ? model : "");
	bfree(model);
	obs_data_set_default_bool(s, "voz_activa", false);
	obs_data_set_default_int(s, "voz_sensibilidad", CLIP_SENS_MEDIA);
	obs_data_set_default_bool(s, "chat_activo", false);
	obs_data_set_default_string(s, "canal", "");
	obs_data_set_default_int(s, "chat_actividad", CLIP_CHAT_AUTO);
	obs_data_set_default_int(s, "sensibilidad", 1);
	obs_data_set_default_int(s, "precision", PREC_EQUILIBRADA);
	obs_data_set_default_int(s, "pausa_s", 30);
	obs_data_set_default_int(s, "duracion_s", 60);
	obs_data_set_default_int(s, "reaccion_s", 10);
	obs_data_set_default_bool(s, "auto_buffer", true);
	obs_data_set_default_int(s, "destino", DEST_PC);
	obs_data_set_default_bool(s, "twitch_marcador", true);
	obs_data_set_default_string(s, "twitch_titulo", "");
}

/* Los botones de OBS solo repintan los ajustes que ya hay: hay que
 * cambiar aqui el texto de estado y que botones se ven. */
static void twitch_refresh_props(obs_properties_t *props)
{
	char status[512];
	bool warn = clip_twitch_status(status, sizeof(status));
	obs_property_t *st = obs_properties_get(props, "estado_twitch");
	if (st) {
		obs_property_set_description(st, status);
		obs_property_text_set_info_type(st, warn ? OBS_TEXT_INFO_WARNING : OBS_TEXT_INFO_NORMAL);
	}
	bool on = clip_twitch_connected();
	obs_property_t *in = obs_properties_get(props, "twitch_entrar");
	obs_property_t *out = obs_properties_get(props, "twitch_salir");
	if (in)
		obs_property_set_visible(in, !on);
	if (out)
		obs_property_set_visible(out, on);
}

static bool twitch_login_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)p;
	(void)data;
	clip_twitch_login();
	twitch_refresh_props(props);
	return true;
}

static bool twitch_logout_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)p;
	(void)data;
	clip_twitch_logout();
	twitch_refresh_props(props);
	return true;
}

static bool twitch_refresh_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)p;
	(void)data;
	twitch_refresh_props(props);
	return true;
}

static bool destino_changed(obs_properties_t *props, obs_property_t *p, obs_data_t *settings)
{
	(void)p;
	int dest = (int)obs_data_get_int(settings, "destino");
	obs_property_t *g = obs_properties_get(props, "g_twitch");
	if (g)
		obs_property_set_visible(g, dest != DEST_PC);
	return true;
}

static void add_twitch_group(obs_properties_t *props)
{
	obs_properties_t *g = obs_properties_create();
	char status[512];
	bool warn = clip_twitch_status(status, sizeof(status));
	obs_property_t *st = obs_properties_add_text(g, "estado_twitch", status, OBS_TEXT_INFO);
	if (warn)
		obs_property_text_set_info_type(st, OBS_TEXT_INFO_WARNING);
	bool on = clip_twitch_connected();
	obs_property_t *b = obs_properties_add_button(g, "twitch_entrar", T_("Twitch.Conectar"), twitch_login_clicked);
	obs_property_set_visible(b, !on);
	b = obs_properties_add_button(g, "twitch_salir", T_("Twitch.Desconectar"), twitch_logout_clicked);
	obs_property_set_visible(b, on);
	obs_properties_add_button(g, "twitch_estado", T_("Twitch.Actualizar"), twitch_refresh_clicked);
	obs_property_t *p = obs_properties_add_text(g, "twitch_titulo", T_("Twitch.Titulo"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("Twitch.Titulo.Ayuda"));
	p = obs_properties_add_bool(g, "twitch_marcador", T_("Twitch.Marcador"));
	obs_property_set_long_description(p, T_("Twitch.Marcador.Ayuda"));
	obs_properties_add_text(g, "twitch_info", T_("Twitch.Info"), OBS_TEXT_INFO);
	obs_properties_add_group(props, "g_twitch", T_("Grupo.Twitch"), OBS_GROUP_NORMAL, g);
}

static bool adjust_buffer_clicked(obs_properties_t *props, obs_property_t *p, void *data)
{
	(void)p;
	struct clipatron *cp = data;
	obs_data_t *s = obs_source_get_settings(cp->source);
	int need = (int)(obs_data_get_int(s, "duracion_s") + obs_data_get_int(s, "reaccion_s"));
	obs_data_release(s);
	if (clip_replay_set_seconds(need))
		blog(LOG_INFO, "[Clipatron] buffer de repeticion ajustado a %d s", need);
	(void)props;
	return true;
}

static void add_buffer_status(obs_properties_t *grp, obs_data_t *settings)
{
	bool enabled = false;
	int secs = clip_replay_configured_seconds(&enabled);
	int need = (int)(obs_data_get_int(settings, "duracion_s") + obs_data_get_int(settings, "reaccion_s"));
	struct dstr t = {0};
	if (!enabled)
		dstr_copy(&t, T_("Buffer.Desactivado"));
	else if (secs < need)
		dstr_printf(&t, T_("Buffer.Corto"), secs, need);
	else
		dstr_printf(&t, T_("Buffer.Ok"), secs, clip_replay_active() ? T_("Buffer.Encendido") : T_("Buffer.Apagado"));
	obs_property_t *st = obs_properties_add_text(grp, "estado_buffer", t.array, OBS_TEXT_INFO);
	if (!enabled || secs < need)
		obs_property_text_set_info_type(st, OBS_TEXT_INFO_WARNING);
	dstr_free(&t);
	if (enabled && secs < need) {
		struct dstr b = {0};
		dstr_printf(&b, T_("Buffer.Ajustar"), need);
		obs_properties_add_button(grp, "ajustar_buffer", b.array, adjust_buffer_clicked);
		dstr_free(&b);
	}
}

static obs_properties_t *cp_properties(void *data)
{
	struct clipatron *cp = data;
	obs_properties_t *props = obs_properties_create();
	obs_data_t *settings = cp ? obs_source_get_settings(cp->source) : obs_data_create();
	clipatron_add_info(props, T_("Info"));

	/* que hacer */
	obs_properties_t *g = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(g, "destino", T_("Destino"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Destino.PC"), DEST_PC);
	obs_property_list_add_int(p, T_("Destino.Twitch"), DEST_TWITCH);
	obs_property_list_add_int(p, T_("Destino.Ambos"), DEST_AMBOS);
	obs_property_set_modified_callback(p, destino_changed);
	obs_properties_add_text(g, "accion_info", T_("Accion.Info"), OBS_TEXT_INFO);
	p = obs_properties_add_int_slider(g, "duracion_s", T_("Duracion"), 15, 120, 5);
	obs_property_int_set_suffix(p, " s");
	p = obs_properties_add_int_slider(g, "reaccion_s", T_("Reaccion"), 0, 30, 1);
	obs_property_int_set_suffix(p, " s");
	obs_property_set_long_description(p, T_("Reaccion.Ayuda"));
	obs_properties_add_bool(g, "auto_buffer", T_("AutoBuffer"));
	add_buffer_status(g, settings);
	obs_properties_add_group(props, "g_accion", T_("Grupo.Accion"), OBS_GROUP_NORMAL, g);
	add_twitch_group(props);
	obs_property_set_visible(obs_properties_get(props, "g_twitch"),
				 obs_data_get_int(settings, "destino") != DEST_PC);

	/* palabra de activacion */
	g = obs_properties_create();
	p = obs_properties_add_text(g, "palabra", T_("Trigger"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("Trigger.Ayuda"));
	p = obs_properties_add_list(g, "precision", T_("Precision"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Precision.Estricta"), PREC_ESTRICTA);
	obs_property_list_add_int(p, T_("Precision.Equilibrada"), PREC_EQUILIBRADA);
	obs_property_list_add_int(p, T_("Precision.Permisiva"), PREC_PERMISIVA);
	obs_property_set_long_description(p, T_("Precision.Ayuda"));
	if (cp) {
		char status[512];
		pthread_mutex_lock(&cp->mtx);
		snprintf(status, sizeof(status), "%s", cp->vocab_status);
		pthread_mutex_unlock(&cp->mtx);
		if (status[0]) {
			obs_property_t *st = obs_properties_add_text(g, "estado_palabra", status, OBS_TEXT_INFO);
			if (strcmp(status, T_("Trigger.Ok")) != 0)
				obs_property_text_set_info_type(st, OBS_TEXT_INFO_WARNING);
		}
	}
	obs_properties_add_path(g, "modelo", T_("Modelo"), OBS_PATH_DIRECTORY, NULL, NULL);
	obs_properties_add_group(props, "palabra_activa", T_("Grupo.Trigger"), OBS_GROUP_CHECKABLE, g);

	/* voz fuerte */
	g = obs_properties_create();
	p = obs_properties_add_list(g, "voz_sensibilidad", T_("Voz.Sensibilidad"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Voz.Baja"), CLIP_SENS_BAJA);
	obs_property_list_add_int(p, T_("Voz.Media"), CLIP_SENS_MEDIA);
	obs_property_list_add_int(p, T_("Voz.Alta"), CLIP_SENS_ALTA);
	obs_property_set_long_description(p, T_("Voz.Ayuda"));
	obs_properties_add_group(props, "voz_activa", T_("Grupo.Voz"), OBS_GROUP_CHECKABLE, g);

	/* chat */
	g = obs_properties_create();
	p = obs_properties_add_text(g, "canal", T_("Chat.Canal"), OBS_TEXT_DEFAULT);
	obs_property_set_long_description(p, T_("Chat.Canal.Ayuda"));
	p = obs_properties_add_list(g, "chat_actividad", T_("Chat.Actividad"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Chat.Auto"), CLIP_CHAT_AUTO);
	obs_property_list_add_int(p, T_("Chat.MuyTranquilo"), CLIP_CHAT_MUY_TRANQUILO);
	obs_property_list_add_int(p, T_("Chat.Tranquilo"), CLIP_CHAT_TRANQUILO);
	obs_property_list_add_int(p, T_("Chat.Medio"), CLIP_CHAT_MEDIO);
	obs_property_list_add_int(p, T_("Chat.Activo"), CLIP_CHAT_ACTIVO);
	obs_property_list_add_int(p, T_("Chat.MuyActivo"), CLIP_CHAT_MUY_ACTIVO);
	obs_property_set_long_description(p, T_("Chat.Actividad.Ayuda"));
	if (cp && cp->chat) {
		struct dstr t = {0};
		dstr_printf(&t, clip_chat_connected(cp->chat) ? T_("Chat.Conectado") : T_("Chat.Conectando"),
			    clip_chat_channel(cp->chat));
		obs_properties_add_text(g, "estado_chat", t.array, OBS_TEXT_INFO);
		dstr_free(&t);
	}
	obs_properties_add_group(props, "chat_activo", T_("Grupo.Chat"), OBS_GROUP_CHECKABLE, g);

	/* disparo */
	g = obs_properties_create();
	p = obs_properties_add_list(g, "sensibilidad", T_("Sensibilidad"), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, T_("Sensibilidad.Baja"), 0);
	obs_property_list_add_int(p, T_("Sensibilidad.Media"), 1);
	obs_property_list_add_int(p, T_("Sensibilidad.Alta"), 2);
	obs_property_set_long_description(p, T_("Sensibilidad.Ayuda"));
	p = obs_properties_add_int_slider(g, "pausa_s", T_("Pausa"), 10, 300, 5);
	obs_property_int_set_suffix(p, " s");
	obs_property_set_long_description(p, T_("Pausa.Ayuda"));
	obs_properties_add_group(props, "g_disparo", T_("Grupo.Disparo"), OBS_GROUP_NORMAL, g);

	obs_data_release(settings);
	return props;
}

/* ---------- atajos ---------- */

static void hk_clip(void *data, obs_hotkey_id id, obs_hotkey_t *hk, bool pressed)
{
	(void)id;
	(void)hk;
	struct clipatron *cp = data;
	if (!pressed)
		return;
	pthread_mutex_lock(&cp->mtx);
	bool ok = clip_engine_force(&cp->engine, "atajo de teclado", now_s());
	pthread_mutex_unlock(&cp->mtx);
	if (ok)
		blog(LOG_INFO, "[Clipatron] momento marcado con el atajo de teclado");
}

static bool hk_set_paused(struct clipatron *cp, bool pressed, bool paused)
{
	if (!pressed)
		return false;
	pthread_mutex_lock(&cp->mtx);
	bool changed = cp->paused != paused;
	cp->paused = paused;
	pthread_mutex_unlock(&cp->mtx);
	if (changed)
		blog(LOG_INFO, "[Clipatron] deteccion %s", paused ? "en pausa" : "activada");
	return changed;
}

static bool hk_on(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk, bool pressed)
{
	(void)id;
	(void)hk;
	return hk_set_paused(data, pressed, false);
}

static bool hk_off(void *data, obs_hotkey_pair_id id, obs_hotkey_t *hk, bool pressed)
{
	(void)id;
	(void)hk;
	return hk_set_paused(data, pressed, true);
}

/* ---------- ciclo de vida ---------- */

static void *cp_create(obs_data_t *settings, obs_source_t *source)
{
	struct clipatron *cp = bzalloc(sizeof(*cp));
	cp->source = source;
	cp->sample_rate = audio_output_get_sample_rate(obs_get_audio());
	pthread_mutex_init(&cp->mtx, NULL);
	pthread_mutex_init(&cp->q_mtx, NULL);
	os_event_init(&cp->wake, OS_EVENT_TYPE_AUTO);
	cp->queue = bzalloc(sizeof(int16_t) * REC_QUEUE_LEN);
	struct clip_engine_cfg cfg = {0.8f, 30.0, 10.0, 3.0};
	clip_engine_init(&cp->engine, &cfg);
	clip_voldet_init(&cp->vol);
	clip_chatrate_init(&cp->chatrate);
	cp_update(cp, settings);
	cp->rec_thread_ok = pthread_create(&cp->rec_thread, NULL, rec_thread, cp) == 0;
	cp->eng_thread_ok = pthread_create(&cp->eng_thread, NULL, eng_thread, cp) == 0;
	clip_twitch_watch(source, true);
	/* Los atajos se registran en la fuente del micro (register_hotkeys), no
	 * en el filtro: OBS carga los filtros como fuentes privadas y en ellas
	 * obs_hotkey_register_source no registra nada. */
	cp->hk_clip = OBS_INVALID_HOTKEY_ID;
	cp->hk_pause = OBS_INVALID_HOTKEY_PAIR_ID;
	return cp;
}

static void cp_destroy(void *data)
{
	struct clipatron *cp = data;
	clip_twitch_watch(cp->source, false);
	cp->stop = true;
	os_event_signal(cp->wake);
	if (cp->rec_thread_ok)
		pthread_join(cp->rec_thread, NULL);
	if (cp->eng_thread_ok)
		pthread_join(cp->eng_thread, NULL);
	/* despues de parar el hilo que los registra */
	if (cp->hk_clip != OBS_INVALID_HOTKEY_ID)
		obs_hotkey_unregister(cp->hk_clip);
	if (cp->hk_pause != OBS_INVALID_HOTKEY_PAIR_ID)
		obs_hotkey_pair_unregister(cp->hk_pause);
	clip_chat_stop(cp->chat);
	if (cp->autostart_ref)
		clip_replay_autostart_ref(false);
	free_recognizers(cp);
	if (cp->model)
		vosk_model_free(cp->model);
	if (cp->resampler)
		audio_resampler_destroy(cp->resampler);
	os_event_destroy(cp->wake);
	pthread_mutex_destroy(&cp->mtx);
	pthread_mutex_destroy(&cp->q_mtx);
	bfree(cp->queue);
	bfree(cp->mono);
	bfree(cp->phrases);
	bfree(cp->model_path);
	bfree(cp->channel);
	bfree(cp->loaded_model_path);
	bfree(cp);
}

struct obs_source_info clipatron_filter_info = {
	.id = "clipatron_audio_filter",
	.type = OBS_SOURCE_TYPE_FILTER,
	.output_flags = OBS_SOURCE_AUDIO,
	.get_name = cp_get_name,
	.create = cp_create,
	.destroy = cp_destroy,
	.update = cp_update,
	.get_defaults = cp_defaults,
	.get_properties = cp_properties,
	.filter_audio = cp_filter_audio,
};
