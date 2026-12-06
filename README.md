# Clipatron by DarthPoti

**Plugin gratuito y de código abierto para OBS Studio que detecta los mejores momentos de tu directo y guarda el clip solo.**

Autor: DarthPoti · Licencia GPL-3.0-or-later · Windows, macOS y Linux · OBS 30 o superior

> Versión de prueba (beta). Funciona en tu ordenador, sin cuentas ni servicios de pago.

## Qué hace

Pones el filtro **Clipatron by DarthPoti** en tu micrófono y, durante el directo, guarda un clip cuando:

- **Dices tu palabra de activación** (por defecto «clip»; la eliges tú). Reconocimiento de voz local con Vosk, sin internet.
- **Gritas o subes mucho la voz**: aprende cómo hablas normalmente y salta cuando te pasas de eso.
- **El chat de Twitch explota**: picos de mensajes y oleadas de risas (LUL, KEKW, jajaja...). Lee el chat como espectador anónimo, sin tu cuenta.

Una señal muy fuerte basta; dos medias juntas (grito + chat) también. Clipatron espera unos segundos para captar la reacción y guarda el clip con el **buffer de repetición** de OBS en tu carpeta de grabaciones, con la fecha y el motivo en el nombre (`Clipatron 2026-12-06 21-15-03 - voz fuerte + pico de chat.mkv`). Cada clip queda apuntado en `Clipatron-registro.csv`.

## Ajustes

| Ajuste | Por defecto |
| --- | --- |
| Duración del clip | 60 s |
| Margen para la reacción | 10 s (el buffer necesita 70 s; Clipatron te avisa y lo ajusta con un botón) |
| Encender el buffer al empezar el directo | Sí |
| Palabra de activación | «clip» (puedes poner varias separadas por comas) |
| Sensibilidad de la voz | Media |
| Canal de Twitch | (el tuyo) |
| Actividad normal del chat | Automático, o de «menos de 10» a «más de 300» mensajes por minuto |
| Sensibilidad general | Media |
| Pausa mínima entre clips | 30 s (la palabra de activación y el atajo funcionan siempre) |

Atajos de teclado: «Clipatron: guardar clip ahora» y «Clipatron: activar/pausar detección».

## Instalación

Descarga la última versión en [Releases](https://github.com/DarthPoti/Obs-Clipatron-DarthPoti/releases) y sigue la [guía de instalación](GUIA-INSTALACION.md). Al abrir OBS por primera vez aparece una guía paso a paso (también en Herramientas › Clipatron: guía de instalación y uso).

## Próximamente

- Crear el clip también en Twitch (con tu cuenta) y marcador en el vídeo del directo.
- Detectar risas con un modelo de sonido, eventos del canal y pantallas de victoria por juego.

## Compilar

Ver `scripts/` y `.github/workflows/release.yml` (C puro: MinGW para Windows, clang para macOS, gcc para Linux). Pruebas: `tests/test_detect.c` (detectores) y `tests/e2e.sh` (OBS real con voces sintéticas y un chat simulado).
