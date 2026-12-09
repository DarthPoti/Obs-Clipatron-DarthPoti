/* Clipatron by DarthPoti - clips y marcadores en Twitch
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Usa la API oficial de Twitch (Helix). La cuenta se conecta con el
 * "device code flow": Twitch da un codigo, el streamer lo confirma en
 * twitch.tv/activate y el plugin recibe un permiso que guarda en su carpeta
 * de configuracion. Es un cliente publico: no hay secreto que guardar. */
#include <obs-module.h>
#include <util/bmem.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "twitch.h"
#include "http.h"
#include "version.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

#define T_(s) obs_module_text(s)
#define SCOPES "clips:edit channel:manage:broadcast"
#define ID_URL "https://id.twitch.tv/oauth2"
#define HELIX "https://api.twitch.tv/helix"

enum login_state { LOGIN_NONE, LOGIN_WAITING, LOGIN_OK };

struct job {
	char reason[96];
	char title[141];
	int seconds;
	bool marker;
};

#define MAX_JOBS 4

static pthread_mutex_t mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker;
static bool worker_ok = false;
static os_event_t *wake = NULL;
static volatile bool stopping = false;

/* todo protegido por mtx */
static char *access_token = NULL, *refresh_token = NULL;
static char user_id[32] = "", login_name[64] = "";
static enum login_state lstate = LOGIN_NONE;
static bool want_login = false;
static char user_code[32] = "", device_code[128] = "", verify_url[256] = "";
static double login_deadline = 0, login_interval = 5, login_next = 0;
static char last_msg[256] = "";
static bool last_msg_warn = false;
static struct job jobs[MAX_JOBS];
static obs_source_t *watchers[16];
static int nwatchers = 0;
static int njobs = 0;

/* Pide a OBS que vuelva a pintar los ajustes de los filtros abiertos.
 * Solo desde el hilo de Twitch y nunca con mtx cogido: OBS vuelve a pedir
 * los ajustes (y el estado, que coge mtx) en el mismo momento. */
static void notify(void)
{
	obs_source_t *list[16];
	pthread_mutex_lock(&mtx);
	int n = 0;
	for (int i = 0; i < nwatchers; i++) {
		obs_source_t *src = obs_source_get_ref(watchers[i]);
		if (src)
			list[n++] = src;
	}
	pthread_mutex_unlock(&mtx);
	for (int i = 0; i < n; i++) {
		obs_source_update_properties(list[i]);
		obs_source_release(list[i]);
	}
}

void clip_twitch_watch(obs_source_t *src, bool on)
{
	pthread_mutex_lock(&mtx);
	if (on && nwatchers < 16) {
		watchers[nwatchers++] = src;
	} else if (!on) {
		for (int i = 0; i < nwatchers; i++) {
			if (watchers[i] == src) {
				watchers[i] = watchers[--nwatchers];
				break;
			}
		}
	}
	pthread_mutex_unlock(&mtx);
}

static double now_s(void)
{
	return (double)os_gettime_ns() / 1e9;
}

static const char *client_id(void)
{
	const char *env = getenv("CLIPATRON_TWITCH_CLIENT_ID");
	return env && *env ? env : CLIPATRON_TWITCH_CLIENT_ID;
}

static void set_msg_quiet(bool warn, const char *fmt, const char *arg)
{
	pthread_mutex_lock(&mtx);
	snprintf(last_msg, sizeof(last_msg), fmt, arg ? arg : "");
	last_msg_warn = warn;
	pthread_mutex_unlock(&mtx);
}

/* desde el hilo de Twitch: ademas repinta los ajustes */
static void set_msg(bool warn, const char *fmt, const char *arg)
{
	set_msg_quiet(warn, fmt, arg);
	notify();
}

/* ---------- guardar el permiso ---------- */

static char *store_path(void)
{
	return obs_module_config_path("twitch.json");
}

static void save_tokens(void)
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *path = store_path();
	if (!path)
		return;
	obs_data_t *d = obs_data_create();
	pthread_mutex_lock(&mtx);
	if (refresh_token) {
		obs_data_set_string(d, "access_token", access_token ? access_token : "");
		obs_data_set_string(d, "refresh_token", refresh_token);
		obs_data_set_string(d, "user_id", user_id);
		obs_data_set_string(d, "login", login_name);
	}
	pthread_mutex_unlock(&mtx);
	obs_data_save_json_safe(d, path, "tmp", "bak");
	obs_data_release(d);
	bfree(path);
}

static void load_tokens(void)
{
	char *path = store_path();
	if (!path)
		return;
	obs_data_t *d = obs_data_create_from_json_file_safe(path, "bak");
	bfree(path);
	if (!d)
		return;
	const char *rt = obs_data_get_string(d, "refresh_token");
	pthread_mutex_lock(&mtx);
	if (rt && *rt) {
		refresh_token = bstrdup(rt);
		access_token = bstrdup(obs_data_get_string(d, "access_token"));
		snprintf(user_id, sizeof(user_id), "%s", obs_data_get_string(d, "user_id"));
		snprintf(login_name, sizeof(login_name), "%s", obs_data_get_string(d, "login"));
		lstate = LOGIN_OK;
	}
	pthread_mutex_unlock(&mtx);
	obs_data_release(d);
}

static void clear_tokens(void)
{
	pthread_mutex_lock(&mtx);
	bfree(access_token);
	bfree(refresh_token);
	access_token = refresh_token = NULL;
	user_id[0] = login_name[0] = 0;
	lstate = LOGIN_NONE;
	pthread_mutex_unlock(&mtx);
	save_tokens();
}

/* ---------- ayuda ---------- */

static obs_data_t *parse(const char *json)
{
	return json && *json ? obs_data_create_from_json(json) : NULL;
}

#ifdef _WIN32
static void *browser_thread(void *param)
{
	wchar_t *w = param;
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	HINSTANCE h = ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
	if ((INT_PTR)h <= 32)
		blog(LOG_WARNING, "[Clipatron] no se pudo abrir el navegador (error %d)", (int)(INT_PTR)h);
	CoUninitialize();
	bfree(w);
	return NULL;
}
#endif

static void open_browser(const char *url)
{
#ifdef _WIN32
	int n = MultiByteToWideChar(CP_UTF8, 0, url, -1, NULL, 0);
	wchar_t *w = bzalloc(sizeof(wchar_t) * (n > 0 ? n : 1));
	MultiByteToWideChar(CP_UTF8, 0, url, -1, w, n);
	pthread_t th;
	if (pthread_create(&th, NULL, browser_thread, w) == 0)
		pthread_detach(th);
	else
		bfree(w);
#else
#ifdef __APPLE__
	char *argv[] = {"open", (char *)url, NULL};
#else
	char *argv[] = {"xdg-open", (char *)url, NULL};
#endif
	pid_t pid;
	if (posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ) == 0)
		waitpid(pid, NULL, 0);
#endif
}

/* Comprueba el permiso y saca el id de usuario. */
static bool validate(const char *token)
{
	struct dstr h = {0};
	dstr_printf(&h, "Authorization: OAuth %s\r\n", token);
	long st = 0;
	char *r = clip_http("GET", ID_URL "/validate", h.array, NULL, &st);
	dstr_free(&h);
	bool ok = false;
	obs_data_t *d = st == 200 ? parse(r) : NULL;
	if (d) {
		pthread_mutex_lock(&mtx);
		snprintf(user_id, sizeof(user_id), "%s", obs_data_get_string(d, "user_id"));
		snprintf(login_name, sizeof(login_name), "%s", obs_data_get_string(d, "login"));
		pthread_mutex_unlock(&mtx);
		ok = user_id[0] != 0;
		obs_data_release(d);
	}
	bfree(r);
	return ok;
}

static bool take_tokens(const char *json)
{
	obs_data_t *d = parse(json);
	if (!d)
		return false;
	const char *at = obs_data_get_string(d, "access_token");
	const char *rt = obs_data_get_string(d, "refresh_token");
	bool ok = at && *at;
	if (ok) {
		pthread_mutex_lock(&mtx);
		bfree(access_token);
		access_token = bstrdup(at);
		if (rt && *rt) {
			bfree(refresh_token);
			refresh_token = bstrdup(rt);
		}
		pthread_mutex_unlock(&mtx);
	}
	obs_data_release(d);
	return ok;
}

/* Renueva el permiso caducado. Devuelve false si Twitch ya no lo acepta. */
static bool refresh(void)
{
	pthread_mutex_lock(&mtx);
	char *rt = refresh_token ? clip_url_encode(refresh_token) : NULL;
	pthread_mutex_unlock(&mtx);
	if (!rt)
		return false;
	struct dstr body = {0};
	dstr_printf(&body, "client_id=%s&grant_type=refresh_token&refresh_token=%s", client_id(), rt);
	bfree(rt);
	long st = 0;
	char *r = clip_http("POST", ID_URL "/token",
			    "Content-Type: application/x-www-form-urlencoded\r\n", body.array, &st);
	dstr_free(&body);
	bool ok = st == 200 && take_tokens(r);
	bfree(r);
	if (ok) {
		save_tokens();
	} else if (st == 400 || st == 401) {
		blog(LOG_WARNING, "[Clipatron] Twitch ya no acepta el permiso: vuelve a conectar la cuenta");
		clear_tokens();
		set_msg(true, "%s", T_("Twitch.Caducado"));
	}
	return ok;
}

/* Peticion a Helix con el permiso; si ha caducado lo renueva y repite. */
static char *helix(const char *method, const char *url, const char *ctype, const char *body, long *st)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		pthread_mutex_lock(&mtx);
		struct dstr h = {0};
		dstr_printf(&h, "Authorization: Bearer %s\r\nClient-Id: %s\r\n",
			    access_token ? access_token : "", client_id());
		pthread_mutex_unlock(&mtx);
		if (ctype)
			dstr_catf(&h, "Content-Type: %s\r\n", ctype);
		char *r = clip_http(method, url, h.array, body, st);
		dstr_free(&h);
		if (*st != 401 || attempt == 1)
			return r;
		bfree(r);
		if (!refresh())
			return NULL;
	}
	return NULL;
}

static void api_message(const char *json, char *out, size_t size)
{
	obs_data_t *d = parse(json);
	snprintf(out, size, "%s", d ? obs_data_get_string(d, "message") : "");
	if (d)
		obs_data_release(d);
}

/* ---------- conectar la cuenta ---------- */

static void login_begin(void)
{
	blog(LOG_INFO, "[Clipatron] Twitch: pidiendo codigo de conexion");
	struct dstr body = {0};
	char *sc = clip_url_encode(SCOPES);
	dstr_printf(&body, "client_id=%s&scopes=%s", client_id(), sc);
	bfree(sc);
	long st = 0;
	char *r = clip_http("POST", ID_URL "/device",
			    "Content-Type: application/x-www-form-urlencoded\r\n", body.array, &st);
	dstr_free(&body);
	obs_data_t *d = st == 200 ? parse(r) : NULL;
	if (!d) {
		blog(LOG_WARNING, "[Clipatron] Twitch no dio codigo de conexion (HTTP %ld): %s", st, r ? r : "sin conexion");
		set_msg(true, "%s", T_("Twitch.ErrorConexion"));
		pthread_mutex_lock(&mtx);
		lstate = refresh_token ? LOGIN_OK : LOGIN_NONE;
		pthread_mutex_unlock(&mtx);
		bfree(r);
		return;
	}
	pthread_mutex_lock(&mtx);
	snprintf(user_code, sizeof(user_code), "%s", obs_data_get_string(d, "user_code"));
	snprintf(device_code, sizeof(device_code), "%s", obs_data_get_string(d, "device_code"));
	snprintf(verify_url, sizeof(verify_url), "%s", obs_data_get_string(d, "verification_uri"));
	double interval = (double)obs_data_get_int(d, "interval");
	login_interval = interval >= 1 ? interval : 5;
	double exp = (double)obs_data_get_int(d, "expires_in");
	login_deadline = now_s() + (exp > 0 ? exp : 1800);
	login_next = now_s() + login_interval;
	lstate = LOGIN_WAITING;
	last_msg[0] = 0;
	pthread_mutex_unlock(&mtx);
	notify();
	pthread_mutex_lock(&mtx);
	char url[256];
	snprintf(url, sizeof(url), "%s", verify_url);
	pthread_mutex_unlock(&mtx);
	obs_data_release(d);
	bfree(r);
	blog(LOG_INFO, "[Clipatron] conectar Twitch: abre %s y confirma el codigo", url);
	if (*url)
		open_browser(url);
}

static void login_poll(void)
{
	pthread_mutex_lock(&mtx);
	char *dc = clip_url_encode(device_code);
	bool expired = now_s() > login_deadline;
	pthread_mutex_unlock(&mtx);
	if (expired) {
		bfree(dc);
		pthread_mutex_lock(&mtx);
		lstate = refresh_token ? LOGIN_OK : LOGIN_NONE;
		pthread_mutex_unlock(&mtx);
		set_msg(true, "%s", T_("Twitch.CodigoCaducado"));
		return;
	}
	char *sc = clip_url_encode(SCOPES);
	struct dstr body = {0};
	dstr_printf(&body,
		    "client_id=%s&scopes=%s&device_code=%s&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
		    client_id(), sc, dc);
	bfree(sc);
	bfree(dc);
	long st = 0;
	char *r = clip_http("POST", ID_URL "/token",
			    "Content-Type: application/x-www-form-urlencoded\r\n", body.array, &st);
	dstr_free(&body);
	if (st == 200 && take_tokens(r)) {
		pthread_mutex_lock(&mtx);
		char *at = bstrdup(access_token);
		pthread_mutex_unlock(&mtx);
		bool ok = validate(at);
		bfree(at);
		pthread_mutex_lock(&mtx);
		lstate = ok ? LOGIN_OK : LOGIN_NONE;
		user_code[0] = device_code[0] = 0;
		pthread_mutex_unlock(&mtx);
		notify();
		if (ok) {
			save_tokens();
			set_msg(false, "", NULL);
			blog(LOG_INFO, "[Clipatron] cuenta de Twitch conectada: %s", login_name);
		} else {
			set_msg(true, "%s", T_("Twitch.ErrorConexion"));
		}
	} else if (st == 400 && r && strstr(r, "authorization_pending")) {
		/* aun no lo ha confirmado */
	} else if (st == 0) {
		/* sin red: se reintenta */
	} else {
		blog(LOG_WARNING, "[Clipatron] Twitch rechazo la conexion (HTTP %ld): %s", st, r ? r : "");
		pthread_mutex_lock(&mtx);
		lstate = refresh_token ? LOGIN_OK : LOGIN_NONE;
		user_code[0] = device_code[0] = 0;
		pthread_mutex_unlock(&mtx);
		set_msg(true, "%s", T_("Twitch.Rechazado"));
	}
	bfree(r);
	pthread_mutex_lock(&mtx);
	login_next = now_s() + login_interval;
	pthread_mutex_unlock(&mtx);
}

/* ---------- clips y marcadores ---------- */

static void json_escape(const char *in, char *out, size_t size)
{
	size_t o = 0;
	for (const unsigned char *p = (const unsigned char *)in; *p && o + 7 < size; p++) {
		if (*p == '"' || *p == '\\') {
			out[o++] = '\\';
			out[o++] = (char)*p;
		} else if (*p < 0x20) {
			o += (size_t)snprintf(out + o, size - o, "\\u%04x", *p);
		} else {
			out[o++] = (char)*p;
		}
	}
	out[o] = 0;
}

static void do_job(const struct job *j)
{
	pthread_mutex_lock(&mtx);
	bool have = refresh_token != NULL;
	char uid[32];
	snprintf(uid, sizeof(uid), "%s", user_id);
	pthread_mutex_unlock(&mtx);
	if (!have || !uid[0]) {
		blog(LOG_WARNING, "[Clipatron] clip en Twitch omitido: no hay cuenta de Twitch conectada");
		return;
	}

	int secs = j->seconds < 5 ? 5 : (j->seconds > 60 ? 60 : j->seconds);
	struct dstr url = {0};
	dstr_printf(&url, HELIX "/clips?broadcaster_id=%s&duration=%d", uid, secs);
	if (j->title[0]) {
		char *t = clip_url_encode(j->title);
		dstr_catf(&url, "&title=%s", t);
		bfree(t);
	}
	long st = 0;
	char *r = helix("POST", url.array, NULL, NULL, &st);
	dstr_free(&url);
	obs_data_t *d = (st == 200 || st == 202) ? parse(r) : NULL;
	obs_data_array_t *arr = d ? obs_data_get_array(d, "data") : NULL;
	obs_data_t *item = arr && obs_data_array_count(arr) ? obs_data_array_item(arr, 0) : NULL;
	if (item) {
		const char *id = obs_data_get_string(item, "id");
		struct dstr link = {0};
		dstr_printf(&link, "https://clips.twitch.tv/%s", id);
		blog(LOG_INFO, "[Clipatron] clip creado en Twitch (%s): %s  editar: %s", j->reason,
		     link.array, obs_data_get_string(item, "edit_url"));
		set_msg(false, T_("Twitch.UltimoClip"), link.array);
		dstr_free(&link);
		obs_data_release(item);
	} else if (st != 0 || r) {
		char m[160];
		api_message(r, m, sizeof(m));
		blog(LOG_WARNING, "[Clipatron] Twitch no creo el clip (HTTP %ld): %s", st, m);
		if (st == 404)
			set_msg(true, "%s", T_("Twitch.NoDirecto"));
		else if (st == 403)
			set_msg(true, "%s", T_("Twitch.SinPermiso"));
		else
			set_msg(true, T_("Twitch.Error"), m[0] ? m : "?");
	} else {
		blog(LOG_WARNING, "[Clipatron] Twitch no creo el clip: sin conexion");
		set_msg(true, "%s", T_("Twitch.ErrorConexion"));
	}
	if (arr)
		obs_data_array_release(arr);
	if (d)
		obs_data_release(d);
	bfree(r);

	if (!j->marker || st == 404)
		return;
	char desc[160], esc[400];
	snprintf(desc, sizeof(desc), "Clipatron: %s", j->reason);
	json_escape(desc, esc, sizeof(esc));
	struct dstr body = {0};
	dstr_printf(&body, "{\"user_id\":\"%s\",\"description\":\"%s\"}", uid, esc);
	r = helix("POST", HELIX "/streams/markers", "application/json", body.array, &st);
	dstr_free(&body);
	if (st == 200)
		blog(LOG_INFO, "[Clipatron] marcador puesto en el VOD de Twitch (%s)", j->reason);
	else {
		char m[160];
		api_message(r, m, sizeof(m));
		blog(LOG_WARNING, "[Clipatron] no se pudo poner el marcador (HTTP %ld): %s", st, m);
	}
	bfree(r);
}

/* ---------- hilo ---------- */

static void *worker_main(void *param)
{
	(void)param;
	os_set_thread_name("clipatron-twitch");
	blog(LOG_INFO, "[Clipatron] Twitch: listo (%s)", *client_id() ? "app configurada" : "sin app");
	load_tokens();
	bool validated = false;
	while (!stopping) {
		os_event_timedwait(wake, 500);
		if (stopping)
			break;
		pthread_mutex_lock(&mtx);
		bool start = want_login;
		want_login = false;
		bool poll = lstate == LOGIN_WAITING && now_s() >= login_next;
		struct job j;
		bool have_job = njobs > 0;
		if (have_job) {
			j = jobs[0];
			memmove(jobs, jobs + 1, sizeof(jobs[0]) * (size_t)(njobs - 1));
			njobs--;
		}
		bool check = !validated && lstate == LOGIN_OK;
		char *at = check && access_token ? bstrdup(access_token) : NULL;
		pthread_mutex_unlock(&mtx);

		if (check) {
			/* al arrancar: comprobar que el permiso guardado sigue valiendo */
			validated = true;
			if (!at || !validate(at)) {
				if (refresh()) {
					pthread_mutex_lock(&mtx);
					char *nt = bstrdup(access_token);
					pthread_mutex_unlock(&mtx);
					validate(nt);
					bfree(nt);
					save_tokens();
				}
			}
			bfree(at);
		}
		if (start)
			login_begin();
		if (poll)
			login_poll();
		if (have_job)
			do_job(&j);
		pthread_mutex_lock(&mtx);
		bool more = njobs > 0;
		pthread_mutex_unlock(&mtx);
		if (more)
			os_event_signal(wake);
	}
	return NULL;
}

void clip_twitch_init(void)
{
	stopping = false;
	if (os_event_init(&wake, OS_EVENT_TYPE_AUTO) != 0)
		return;
	worker_ok = pthread_create(&worker, NULL, worker_main, NULL) == 0;
}

void clip_twitch_shutdown(void)
{
	stopping = true;
	if (worker_ok) {
		os_event_signal(wake);
		pthread_join(worker, NULL);
		worker_ok = false;
	}
	if (wake) {
		os_event_destroy(wake);
		wake = NULL;
	}
	pthread_mutex_lock(&mtx);
	bfree(access_token);
	bfree(refresh_token);
	access_token = refresh_token = NULL;
	pthread_mutex_unlock(&mtx);
}

void clip_twitch_login(void)
{
	if (!*client_id()) {
		set_msg_quiet(true, "%s", T_("Twitch.SinClientId"));
		return;
	}
	blog(LOG_INFO, "[Clipatron] Twitch: boton Conectar pulsado%s", worker_ok ? "" : " (hilo NO iniciado)");
	pthread_mutex_lock(&mtx);
	want_login = true;
	pthread_mutex_unlock(&mtx);
	if (wake)
		os_event_signal(wake);
}

void clip_twitch_logout(void)
{
	clear_tokens();
	set_msg_quiet(false, "", NULL);
	blog(LOG_INFO, "[Clipatron] cuenta de Twitch desconectada");
}

bool clip_twitch_connected(void)
{
	pthread_mutex_lock(&mtx);
	bool ok = lstate == LOGIN_OK;
	pthread_mutex_unlock(&mtx);
	return ok;
}

bool clip_twitch_status(char *out, size_t size)
{
	bool warn = false;
	pthread_mutex_lock(&mtx);
	struct dstr t = {0};
	if (!*client_id()) {
		dstr_copy(&t, T_("Twitch.SinClientId"));
		warn = true;
	} else if (lstate == LOGIN_WAITING) {
		dstr_printf(&t, T_("Twitch.Codigo"), user_code);
	} else if (lstate == LOGIN_OK) {
		dstr_printf(&t, T_("Twitch.Conectado"), login_name[0] ? login_name : "?");
	} else {
		dstr_copy(&t, T_("Twitch.NoConectado"));
		warn = true;
	}
	if (last_msg[0]) {
		dstr_cat(&t, "\n");
		dstr_cat(&t, last_msg);
		warn = warn || last_msg_warn;
	}
	snprintf(out, size, "%s", t.array ? t.array : "");
	dstr_free(&t);
	pthread_mutex_unlock(&mtx);
	return warn;
}

void clip_twitch_request(const char *reason, int seconds, const char *title, bool marker)
{
	pthread_mutex_lock(&mtx);
	if (njobs < MAX_JOBS) {
		struct job *j = &jobs[njobs++];
		snprintf(j->reason, sizeof(j->reason), "%s", reason ? reason : "");
		snprintf(j->title, sizeof(j->title), "%s", title ? title : "");
		j->seconds = seconds;
		j->marker = marker;
	}
	pthread_mutex_unlock(&mtx);
	if (wake)
		os_event_signal(wake);
}
