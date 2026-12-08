/* Clipatron by DarthPoti - puente con la parte Qt (guia y menu CodePoti)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * En Windows la parte Qt va en clipatron-guia.dll (compilada con MSVC como el
 * Qt de OBS) y el plugin, compilado con MinGW, solo la llama en C. En macOS
 * y Linux va dentro del propio plugin. */
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include "qtbridge.h"

struct qt_fns {
	ct_guide_qt_show_fn show;
	ct_codepoti_menu_add_fn menu_add;
	ct_codepoti_menu_check_fn menu_check;
};

#ifdef _WIN32
#include <windows.h>
static const struct qt_fns *qt(void)
{
	static struct qt_fns f;
	static bool tried = false;
	if (tried)
		return &f;
	tried = true;
	char *rel = obs_module_file("clipatron-guia.dll");
	/* obs_module_file da una ruta relativa con '/': LoadLibraryEx con
	 * LOAD_WITH_ALTERED_SEARCH_PATH necesita una ruta absoluta con '\\' */
	char *path = rel ? os_get_abs_path_ptr(rel) : NULL;
	if (path) {
		for (char *c = path; *c; c++)
			if (*c == '/')
				*c = '\\';
		int n = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
		wchar_t *w = bzalloc(sizeof(wchar_t) * (n > 0 ? n : 1));
		MultiByteToWideChar(CP_UTF8, 0, path, -1, w, n);
		HMODULE h = LoadLibraryExW(w, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		DWORD err = h ? 0 : GetLastError();
		if (!h)
			h = LoadLibraryW(w);
		bfree(w);
		if (h) {
			f.show = (ct_guide_qt_show_fn)(void *)GetProcAddress(h, "ct_guide_qt_show");
			f.menu_add = (ct_codepoti_menu_add_fn)(void *)GetProcAddress(h, "ct_codepoti_menu_add");
			f.menu_check = (ct_codepoti_menu_check_fn)(void *)GetProcAddress(h, "ct_codepoti_menu_check");
		}
		if (!f.show)
			blog(LOG_WARNING, "[Clipatron] no se pudo cargar la parte Qt (%s, error %lu/%lu)", path,
			     (unsigned long)err, (unsigned long)GetLastError());
	}
	bfree(path);
	bfree(rel);
	return &f;
}
#elif defined(CT_NO_QT)
static const struct qt_fns *qt(void)
{
	static const struct qt_fns f = {NULL, NULL, NULL};
	return &f;
}
#else
static const struct qt_fns *qt(void)
{
	static const struct qt_fns f = {ct_guide_qt_show, ct_codepoti_menu_add, ct_codepoti_menu_check};
	return &f;
}
#endif

ct_guide_qt_show_fn clip_qt_guide_fn(void)
{
	return qt()->show;
}

void *clip_menu_add(const char *text, const char *flat, int checked, void (*cb)(void *), void *data)
{
	const struct qt_fns *f = qt();
	void *mw = obs_frontend_get_main_window();
	if (f->menu_add && mw) {
		void *item = f->menu_add(CT_GUIDE_ABI, mw, "clipatron", "Clipatron", text, checked, cb, data);
		if (item)
			return item;
	}
	obs_frontend_add_tools_menu_item(flat, cb, data);
	return NULL;
}

void clip_menu_check(void *item, bool checked)
{
	const struct qt_fns *f = qt();
	if (item && f->menu_check)
		f->menu_check(item, checked ? 1 : 0);
}
