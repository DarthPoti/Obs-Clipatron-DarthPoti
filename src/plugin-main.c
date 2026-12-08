/*
 * Clipatron by DarthPoti - plugin de OBS que detecta los mejores momentos
 * del directo y guarda clips automaticamente
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <obs-module.h>
#include <util/dstr.h>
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
	char *logo = obs_module_file("logo-clipatron.png");
	if (!logo) {
		obs_properties_add_text(props, "info", text, OBS_TEXT_INFO);
		return;
	}
	struct dstr s = {0};
	dstr_printf(&s,
		    "<table><tr><td><img src=\"file://%s%s\" width=\"48\" "
		    "height=\"48\"></td><td style=\"padding-left:10px;"
		    "vertical-align:middle\">%s</td></tr></table>",
		    logo[0] == '/' ? "" : "/", logo, text);
	obs_properties_add_text(props, "info", s.array, OBS_TEXT_INFO);
	dstr_free(&s);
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
