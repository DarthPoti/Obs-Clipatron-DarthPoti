/* Clipatron by DarthPoti - guardado de clips con el buffer de repeticion
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * El buffer de repeticion de OBS guarda en memoria los ultimos segundos del
 * directo. Cuando Clipatron detecta un momento, espera unos segundos para
 * captar la reaccion y le pide a OBS que lo guarde. Despues renombra el
 * archivo con la fecha y el motivo y lo apunta en Clipatron-registro.csv,
 * en la misma carpeta que tus grabaciones. */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <util/platform.h>
#include <util/threading.h>
#include <util/dstr.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include "replay.h"
#ifdef _WIN32
#include <windows.h>
#endif

static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static int waiting_save = 0; /* guardados pedidos por Clipatron sin terminar */
static char pending_reason[96];
static float pending_score = 0.0f;
static volatile long autostart_count = 0;
static volatile bool inited = false;

struct save_req {
	char reason[96];
	float score;
};

static bool advanced_mode(config_t *c)
{
	const char *mode = config_get_string(c, "Output", "Mode");
	return mode && astrcmpi(mode, "Advanced") == 0;
}

int clip_replay_configured_seconds(bool *enabled)
{
	config_t *c = obs_frontend_get_profile_config();
	if (!c) {
		if (enabled)
			*enabled = false;
		return 0;
	}
	const char *sec = advanced_mode(c) ? "AdvOut" : "SimpleOutput";
	if (enabled)
		*enabled = config_get_bool(c, sec, "RecRB");
	return (int)config_get_int(c, sec, "RecRBTime");
}

bool clip_replay_set_seconds(int seconds)
{
	config_t *c = obs_frontend_get_profile_config();
	if (!c || seconds < 5)
		return false;
	const char *sec = advanced_mode(c) ? "AdvOut" : "SimpleOutput";
	config_set_int(c, sec, "RecRBTime", seconds);
	return config_save_safe(c, "tmp", NULL) == CONFIG_SUCCESS;
}

bool clip_replay_active(void)
{
	return obs_frontend_replay_buffer_active();
}

static void start_if_needed(void)
{
	bool enabled = false;
	clip_replay_configured_seconds(&enabled);
	if (!enabled) {
		blog(LOG_WARNING,
		     "[Clipatron] el buffer de repeticion esta desactivado. "
		     "Activalo en Ajustes > Salida > Buffer de repeticion.");
		return;
	}
	if (!obs_frontend_replay_buffer_active()) {
		obs_frontend_replay_buffer_start();
		blog(LOG_INFO, "[Clipatron] buffer de repeticion encendido");
	}
}

static void save_task(void *param)
{
	struct save_req *r = param;
	if (!obs_frontend_replay_buffer_active()) {
		blog(LOG_WARNING,
		     "[Clipatron] momento detectado (%s) pero el buffer de "
		     "repeticion esta apagado: no se puede guardar",
		     r->reason);
		if (autostart_count > 0)
			start_if_needed();
		bfree(r);
		return;
	}
	pthread_mutex_lock(&mtx);
	waiting_save++;
	snprintf(pending_reason, sizeof(pending_reason), "%s", r->reason);
	pending_score = r->score;
	pthread_mutex_unlock(&mtx);
	obs_frontend_replay_buffer_save();
	bfree(r);
}

void clip_replay_request(const char *reason, float score)
{
	struct save_req *r = bzalloc(sizeof(*r));
	snprintf(r->reason, sizeof(r->reason), "%s", reason ? reason : "momento");
	r->score = score;
	blog(LOG_INFO, "[Clipatron] guardando clip: %s (puntuacion %.2f)", r->reason, score);
	if (!inited) { /* sin interfaz de OBS (pruebas) */
		bfree(r);
		return;
	}
	obs_queue_task(OBS_TASK_UI, save_task, r, false);
}

/* "voz fuerte + pico de chat" -> "voz fuerte + pico de chat" sin simbolos raros */
static void safe_name(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (const unsigned char *p = (const unsigned char *)in; *p && o + 1 < size; p++) {
		if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
		    (*p >= '0' && *p <= '9') || *p == ' ' || *p == '+' || *p == '-' || *p >= 0x80)
			out[o++] = (char)*p;
	}
	out[o] = 0;
}

static void write_log(const char *dir, const char *file, const char *reason,
		      float score, const struct tm *tm)
{
	struct dstr path = {0};
	dstr_printf(&path, "%s/Clipatron-registro.csv", dir);
	bool fresh = !os_file_exists(path.array);
	/* Ojo: no usar os_fopen. Su FILE es del C de OBS y cerrarlo con el
	 * nuestro (MinGW/msvcrt) rompia OBS en Windows al guardar el clip. */
	FILE *f = NULL;
#ifdef _WIN32
	wchar_t wpath[1024];
	if (MultiByteToWideChar(CP_UTF8, 0, path.array, -1, wpath, 1024))
		f = _wfopen(wpath, L"ab");
#else
	f = fopen(path.array, "ab");
#endif
	if (f) {
		if (fresh)
			fprintf(f, "\xEF\xBB\xBF" "fecha;hora;archivo;motivo;puntuacion\r\n");
		fprintf(f, "%04d-%02d-%02d;%02d:%02d:%02d;%s;%s;%.2f\r\n", tm->tm_year + 1900,
			tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, file,
			reason, score);
		fclose(f);
	}
	dstr_free(&path);
}

static void on_saved(void)
{
	char reason[96];
	float score;
	pthread_mutex_lock(&mtx);
	bool mine = waiting_save > 0;
	if (mine)
		waiting_save--;
	snprintf(reason, sizeof(reason), "%s", pending_reason);
	score = pending_score;
	pthread_mutex_unlock(&mtx);
	if (!mine)
		return; /* lo guardaste tu a mano: no se toca */

	char *last = obs_frontend_get_last_replay();
	if (!last || !*last) {
		bfree(last);
		return;
	}
	struct dstr dir = {0}, ext = {0}, dst = {0};
	dstr_copy(&dir, last);
	dstr_replace(&dir, "\\", "/");
	char *slash = strrchr(dir.array, '/');
	const char *dot = strrchr(last, '.');
	dstr_copy(&ext, dot ? dot : ".mkv");
	if (slash)
		*slash = 0;
	else
		dstr_copy(&dir, ".");

	time_t now = time(NULL);
	struct tm tm;
#ifdef _WIN32
	localtime_s(&tm, &now);
#else
	localtime_r(&now, &tm);
#endif
	char why[96];
	safe_name(reason, why, sizeof(why));
	dstr_printf(&dst, "%s/Clipatron %04d-%02d-%02d %02d-%02d-%02d - %s%s", dir.array,
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		    why, ext.array);
	const char *final_path = last;
	if (os_rename(last, dst.array) == 0)
		final_path = dst.array;
	else
		blog(LOG_WARNING, "[Clipatron] no se pudo renombrar el clip; se queda como %s", last);
	const char *fname = strrchr(final_path, '/');
	const char *bs = strrchr(final_path, '\\');
	if (bs && (!fname || bs > fname))
		fname = bs;
	fname = fname ? fname + 1 : final_path;
	write_log(dir.array, fname, reason, score, &tm);
	blog(LOG_INFO, "[Clipatron] clip guardado: %s", final_path);
	dstr_free(&dir);
	dstr_free(&ext);
	dstr_free(&dst);
	bfree(last);
}

static void on_event(enum obs_frontend_event ev, void *data)
{
	(void)data;
	switch (ev) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		if (autostart_count > 0)
			start_if_needed();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		if (autostart_count > 0 && obs_frontend_streaming_active())
			start_if_needed();
		break;
	case OBS_FRONTEND_EVENT_REPLAY_BUFFER_SAVED:
		on_saved();
		break;
	default:
		break;
	}
}

static void autostart_task(void *param)
{
	(void)param;
	if (autostart_count > 0 && obs_frontend_streaming_active())
		start_if_needed();
}

void clip_replay_autostart_ref(bool add)
{
	if (add) {
		os_atomic_inc_long(&autostart_count);
		/* si ya estas en directo cuando anades el filtro */
		if (inited)
			obs_queue_task(OBS_TASK_UI, autostart_task, NULL, false);
	} else {
		os_atomic_dec_long(&autostart_count);
	}
}

void clip_replay_init(void)
{
	obs_frontend_add_event_callback(on_event, NULL);
	inited = true;
}

void clip_replay_shutdown(void)
{
	inited = false;
	obs_frontend_remove_event_callback(on_event, NULL);
}
