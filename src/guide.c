/*
 * Clipatron by DarthPoti - guia de instalacion y uso
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * La primera vez que se abre OBS despues de instalar o actualizar
 * Clipatron aparece una guia corta, paso a paso, con ventanas del propio
 * sistema (Windows, macOS y Linux). Se puede volver a ver en
 * Herramientas > Clipatron: guia de instalacion y uso.
 */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/threading.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "guide.h"
#include "version.h"

#define GUIDE_STEPS 7

static volatile bool guide_open = false;

/* Muestra un paso. Devuelve true para seguir, false para cerrar la guia. */
#if defined(_WIN32)
#include <windows.h>
static wchar_t *wide(const char *s)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	wchar_t *w = bmalloc(sizeof(wchar_t) * (n > 0 ? n : 1));
	if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n))
		w[0] = 0;
	return w;
}
static bool show_step(const char *title, const char *text, bool last)
{
	struct dstr t = {0};
	dstr_printf(&t, "%s\n\n%s", text, obs_module_text(last ? "Guia.PieFinal" : "Guia.PieWin"));
	wchar_t *wt = wide(t.array), *wc = wide(title);
	int r = MessageBoxW(NULL, wt, wc,
			    (last ? MB_OK : MB_OKCANCEL) | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
	bfree(wt);
	bfree(wc);
	dstr_free(&t);
	return r == IDOK;
}
#else
#include <sys/wait.h>
#include <unistd.h>
/* ejecuta un programa y devuelve su codigo de salida y lo que escribe */
static int run_capture(char *const argv[], char *out, size_t outsz)
{
	int fd[2];
	if (pipe(fd) != 0)
		return -1;
	pid_t pid = fork();
	if (pid == 0) {
		/* zenity rechaza textos con tildes si el sistema no usa UTF-8 */
		const char *lc = getenv("LC_ALL");
		if (!lc || !*lc)
			lc = getenv("LANG");
		if (!lc || (!strstr(lc, "UTF-8") && !strstr(lc, "utf8")))
			setenv("LC_ALL", "C.UTF-8", 1);
		dup2(fd[1], 1);
		close(fd[0]);
		execvp(argv[0], argv);
		_exit(127);
	}
	close(fd[1]);
	int st = 0;
	if (pid > 0) {
		ssize_t n = read(fd[0], out, outsz - 1);
		out[n > 0 ? n : 0] = 0;
		waitpid(pid, &st, 0);
	}
	close(fd[0]);
	return pid > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
static bool show_step(const char *title, const char *text, bool last)
{
	const char *next = obs_module_text("Guia.Siguiente");
	const char *close = obs_module_text(last ? "Guia.Terminar" : "Guia.Cerrar");
	char out[256] = {0};
#ifdef __APPLE__
	struct dstr esc = {0}, script = {0};
	dstr_copy(&esc, text);
	dstr_replace(&esc, "\\", "\\\\");
	dstr_replace(&esc, "\"", "\\\"");
	if (last)
		dstr_printf(&script,
			    "button returned of (display dialog \"%s\" with title \"%s\" buttons {\"%s\"} "
			    "default button 1)",
			    esc.array, title, close);
	else
		dstr_printf(&script,
			    "button returned of (display dialog \"%s\" with title \"%s\" buttons {\"%s\", \"%s\"} "
			    "default button 2 cancel button 1)",
			    esc.array, title, close, next);
	char *argv[] = {"osascript", "-e", script.array, NULL};
	int code = run_capture(argv, out, sizeof(out));
	dstr_free(&esc);
	dstr_free(&script);
	return !last && code == 0 && strstr(out, next) != NULL;
#else
	struct dstr t = {0}, ti = {0}, ok = {0}, no = {0};
	dstr_printf(&t, "--text=%s", text);
	dstr_printf(&ti, "--title=%s", title);
	dstr_printf(&ok, "--ok-label=%s", last ? close : next);
	dstr_printf(&no, "--cancel-label=%s", close);
	char *argv_q[] = {"zenity", "--question", "--no-markup", "--width=460", ti.array, t.array, ok.array, no.array, NULL};
	char *argv_i[] = {"zenity", "--info", "--no-markup", "--width=460", ti.array, t.array, ok.array, NULL};
	int code = run_capture(last ? argv_i : argv_q, out, sizeof(out));
	if (code == 127 || code < 0) {
		/* sin zenity (KDE): kdialog */
		char *kq[] = {"kdialog", "--title", (char *)title, "--yesno", (char *)text, "--yes-label",
			      (char *)next, "--no-label", (char *)close, NULL};
		char *ki[] = {"kdialog", "--title", (char *)title, "--msgbox", (char *)text, NULL};
		code = run_capture(last ? ki : kq, out, sizeof(out));
	}
	if (code == 127 || code < 0) {
		/* sin ventanas disponibles: la guia queda en el registro */
		blog(LOG_INFO, "[Clipatron] %s: %s", title, text);
		code = 0;
	}
	dstr_free(&t);
	dstr_free(&ti);
	dstr_free(&ok);
	dstr_free(&no);
	return !last && code == 0;
#endif
}
#endif

/* Tras una actualizacion, la guia empieza con las novedades de la version
 * (Guia.Novedades en el idioma de OBS: se reescribe en cada version). */
static bool guide_after_update = false;

static void *guide_thread(void *param)
{
	(void)param;
	os_set_thread_name("clipatron-guia");
	int first = 1;
	if (guide_after_update) {
		struct dstr title = {0}, text = {0};
		dstr_printf(&title, "Clipatron by DarthPoti - %s %s", obs_module_text("Guia.TituloNovedades"),
			    CLIPATRON_VERSION);
		dstr_printf(&text, "%s\n\n%s", obs_module_text("Guia.Novedades"),
			    obs_module_text("Guia.RepasoTrasNovedades"));
		bool go = show_step(title.array, text.array, false);
		dstr_free(&title);
		dstr_free(&text);
		guide_after_update = false;
		if (!go)
			first = GUIDE_STEPS + 1;
		else
			first = 2; /* la bienvenida sobra: ya lo tenia instalado */
	}
	for (int i = first; i <= GUIDE_STEPS; i++) {
		char key[32], tkey[32];
		snprintf(key, sizeof(key), "Guia.%d", i);
		snprintf(tkey, sizeof(tkey), "Guia.Titulo%d", i);
		struct dstr title = {0};
		dstr_printf(&title, "Clipatron by DarthPoti (%d/%d) - %s", i, GUIDE_STEPS, obs_module_text(tkey));
		bool go = show_step(title.array, obs_module_text(key), i == GUIDE_STEPS);
		dstr_free(&title);
		if (!go)
			break;
	}
	guide_open = false;
	return NULL;
}

static void start_guide(void)
{
	if (guide_open)
		return;
	guide_open = true;
	pthread_t th;
	if (pthread_create(&th, NULL, guide_thread, NULL) == 0)
		pthread_detach(th);
	else
		guide_open = false;
}

static void menu_guide(void *data)
{
	(void)data;
	start_guide();
}

/* La guia sale una vez por version instalada (primera instalacion y cada
 * actualizacion). Se recuerda en la carpeta de ajustes del plugin. */
static bool guide_seen_mark(void)
{
	char *dir = obs_module_config_path("");
	char *path = obs_module_config_path("estado.json");
	bool seen = false;
	if (dir && path) {
		os_mkdirs(dir);
		obs_data_t *d = obs_data_create_from_json_file(path);
		if (!d)
			d = obs_data_create();
		const char *prev = obs_data_get_string(d, "guia_version");
		seen = strcmp(prev, CLIPATRON_VERSION) == 0;
		/* habia otra version guardada: es una actualizacion */
		guide_after_update = !seen && *prev;
		if (!seen) {
			obs_data_set_string(d, "guia_version", CLIPATRON_VERSION);
			obs_data_save_json_safe(d, path, "tmp", "bak");
		}
		obs_data_release(d);
	}
	bfree(dir);
	bfree(path);
	return seen;
}

static void on_event(enum obs_frontend_event ev, void *data)
{
	(void)data;
	if (ev == OBS_FRONTEND_EVENT_FINISHED_LOADING && !guide_seen_mark())
		start_guide();
}

void clipatron_guide_init(void)
{
	obs_frontend_add_tools_menu_item(obs_module_text("Menu.Guia"), menu_guide, NULL);
	obs_frontend_add_event_callback(on_event, NULL);
}

void clipatron_guide_shutdown(void)
{
	obs_frontend_remove_event_callback(on_event, NULL);
}
