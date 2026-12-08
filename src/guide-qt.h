/*
 * Clipatron by DarthPoti - ventana de la guia (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Interfaz en C para la ventana de la guia. En macOS y Linux se compila
 * dentro del plugin; en Windows va en clipatron-guia.dll (compilada con
 * MSVC, como el Qt de OBS) y el plugin la carga al abrir la guia.
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(CT_GUIDE_DLL)
#define CT_GUIDE_API __declspec(dllexport)
#else
#define CT_GUIDE_API
#endif

struct ct_guide_page {
	const char *chip;  /* "Paso 2 de 7", "Novedades"... */
	const char *title; /* titulo grande */
	const char *text;  /* texto (\n = salto de linea) */
	const char *image; /* ruta a un .png (puede ser NULL) */
};

struct ct_guide_labels {
	const char *window_title;
	const char *prev;   /* "Atras" */
	const char *next;   /* "Siguiente" */
	const char *close;  /* "Cerrar guia" */
	const char *done;   /* "Entendido" (ultimo paso) */
	const char *footer; /* "Clipatron 1.0.1 by DarthPoti" */
};

#define CT_GUIDE_ABI 1

/* Abre (o trae al frente) la ventana de la guia. parent = ventana principal
 * de OBS (obs_frontend_get_main_window). Llamar desde el hilo de la
 * interfaz. Copia todos los textos. Devuelve 1 si la ha mostrado. */
CT_GUIDE_API int ct_guide_qt_show(int abi, void *parent, const struct ct_guide_labels *labels,
				  const struct ct_guide_page *pages, int count, int start);
typedef int (*ct_guide_qt_show_fn)(int abi, void *parent, const struct ct_guide_labels *labels,
				   const struct ct_guide_page *pages, int count, int start);

#ifdef __cplusplus
}
#endif
