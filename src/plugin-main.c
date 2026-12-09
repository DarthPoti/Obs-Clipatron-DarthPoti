/*
 * Clipatron by DarthPoti - plugin de OBS que detecta los mejores momentos
 * del directo y guarda clips automaticamente
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include <util/dstr.h>
#include <util/platform.h>
#include "version.h"
#include "updater.h"
#include "guide.h"
#include "replay.h"
#include "twitch.h"
#include "qtbridge.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("clipatron", "es-ES")
OBS_MODULE_AUTHOR("DarthPoti")

extern struct obs_source_info clipatron_filter_info;

const char *obs_module_name(void)
{
	return "Clipatron";
}

const char *obs_module_description(void)
{
	return "Clipatron by DarthPoti: guarda clips de los mejores momentos del directo";
}

/* Texto informativo de las propiedades, con el logo delante si existe.
 * OBS muestra este texto como texto enriquecido de Qt, que admite <img>. */
void clipatron_add_info(obs_properties_t *props, const char *text)
{
	/* En Windows obs_module_file da una ruta RELATIVA ("../../data/...") y
	 * con '\\' o espacios ("Program Files"): Qt no encontraba la imagen y
	 * salia el icono de archivo roto. Hace falta una URL file:/// absoluta,
	 * con '/' y los caracteres raros codificados. */
	char *rel = obs_module_file("logo-clipatron.png");
	char *logo = rel ? os_get_abs_path_ptr(rel) : NULL;
	bfree(rel);
	if (!logo) {
		obs_properties_add_text(props, "info", text, OBS_TEXT_INFO);
		return;
	}
	struct dstr url = {0};
	dstr_copy(&url, "file://");
	if (logo[0] != '/')
		dstr_cat(&url, "/"); /* C:/... -> file:///C:/... */
	for (const unsigned char *c = (const unsigned char *)logo; *c; c++) {
		if (*c == '\\')
			dstr_cat_ch(&url, '/');
		else if (*c <= ' ' || *c >= 0x7f || *c == '%' || *c == '#' || *c == '?' || *c == '"' ||
			 *c == '\'' || *c == '<' || *c == '>')
			dstr_catf(&url, "%%%02X", *c);
		else
			dstr_cat_ch(&url, (char)*c);
	}
	struct dstr s = {0};
	dstr_printf(&s,
		    "<table><tr><td><img src=\"%s\" width=\"48\" "
		    "height=\"48\"></td><td style=\"padding-left:10px;"
		    "vertical-align:middle\">%s</td></tr></table>",
		    url.array, text);
	obs_properties_add_text(props, "info", s.array, OBS_TEXT_INFO);
	dstr_free(&s);
	dstr_free(&url);
	bfree(logo);
}

bool obs_module_load(void)
{
	clip_pin_module();
	obs_register_source(&clipatron_filter_info);
	blog(LOG_INFO, "[Clipatron] by DarthPoti, version %s cargado", CLIPATRON_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	clip_replay_init();
	clip_twitch_init();
	clipatron_guide_init();
	clipatron_updater_init();
}

void obs_module_unload(void)
{
	clip_replay_shutdown();
	clip_twitch_shutdown();
	clipatron_guide_shutdown();
	clip_menu_shutdown();
	clipatron_updater_shutdown();
}
