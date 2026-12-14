<p align="center"><img src="assets/clipatron-social-preview-1280x640.png" alt="Clipatron by DarthPoti" width="720"></p>

# Clipatron by DarthPoti

**Plugin gratuito y de código abierto para OBS Studio que detecta los mejores momentos de tu directo y guarda el clip solo.**

Autor: DarthPoti · Licencia GPL-3.0-or-later · Windows, macOS y Linux · OBS 30 o superior

> Versión 1.0 estable y totalmente funcional. Gratis y sin servicios de pago. Más plugins en [codepoti.com](https://codepoti.com).

## Qué hace

Pones el filtro **Clipatron by DarthPoti** en tu micrófono y, durante el directo, guarda un clip cuando:

- **Dices tu palabra o frase de activación** (por defecto «clip»; la eliges tú). Pueden ser palabras sueltas o frases enteras, varias separadas por comas, como «clip, marca eso, menuda jugada». Reconocimiento de voz local con Vosk, sin internet.

Y, si los activas (vienen apagados de serie):

- **Gritas o subes mucho la voz**: aprende cómo hablas normalmente y salta cuando te pasas de eso.
- **El chat de Twitch explota**: picos de mensajes y oleadas de risas (LUL, KEKW, jajaja...). Lee el chat como espectador anónimo, sin tu cuenta.

Una señal muy fuerte basta; dos medias juntas (grito + chat) también. Clipatron espera unos segundos para captar la reacción y guarda el clip **en tu PC, en tu canal de Twitch o en los dos** (tú eliges).

**En tu PC** lo guarda con el **buffer de repetición** de OBS en tu carpeta de grabaciones, con la fecha y el motivo en el nombre (`Clipatron 2026-12-06 21-15-03 - voz fuerte + pico de chat.mkv`). Cada clip queda apuntado en `Clipatron-registro.csv`.

**En Twitch** crea el clip en tu canal con la API oficial (hasta 60 s, solo mientras estás en directo) y, si quieres, pone un marcador en el VOD con el motivo. Conectas tu cuenta una vez con un código en twitch.tv/activate: Clipatron nunca ve tu contraseña y puedes desconectarla cuando quieras.

## Ajustes

| Ajuste | Por defecto |
| --- | --- |
| Dónde guardar el clip | En mi PC (también: en Twitch, o en los dos) |
| Duración del clip | 60 s (en Twitch, máximo 60 s) |
| Margen para la reacción | 10 s (el buffer necesita 70 s; Clipatron te avisa y lo ajusta con un botón) |
| Encender el buffer al empezar el directo | Sí |
| Palabra de activación | «clip» (puedes poner varias separadas por comas) |
| Sensibilidad de la voz | Media |
| Canal de Twitch | (el tuyo) |
| Actividad normal del chat | Automático, o de «menos de 10» a «más de 300» mensajes por minuto |
| Sensibilidad general | Media |
| Pausa mínima entre clips | 30 s (la palabra de activación y el atajo funcionan siempre) |
| Título del clip de Twitch | Vacío = el título de tu directo |
| Marcador en el VOD | Sí |

Atajos de teclado: «Clipatron: guardar clip ahora» y «Clipatron: activar/pausar detección». En Ajustes › Atajos de teclado salen bajo el nombre de la fuente que lleva el filtro (tu micro); lo más fácil es escribir «Clipatron» en el buscador.

## Instalación

Descarga la última versión en [Releases](https://github.com/DarthPoti/Obs-Clipatron-DarthPoti/releases) y sigue la [guía de instalación](GUIA-INSTALACION.md). Al abrir OBS por primera vez aparece una guía paso a paso (también en Herramientas › CodePoti › Clipatron › Guía de uso).

## Próximamente

- Detectar risas con un modelo de sonido, eventos del canal y pantallas de victoria por juego.

## Compilar

Ver `scripts/` y `.github/workflows/release.yml` (C puro: MinGW para Windows, clang para macOS, gcc para Linux). Pruebas: `tests/test_detect.c` (detectores) y `tests/e2e.sh` (OBS real con voces sintéticas y un chat simulado).

## Uso de IA (transparencia)

Clipatron se ha desarrollado con ayuda sustancial de un asistente de programación con IA (Claude, de Anthropic). La IA generó, siguiendo mis indicaciones, gran parte del código en C, los scripts de compilación, el instalador, el actualizador, las imágenes de la guía y las pruebas automáticas. Yo (DarthPoti) he definido las funciones y el diseño, he probado el plugin en OBS Studio y me encargo de mantenerlo y de atender los fallos que se reporten.

*Clipatron was developed with substantial help from an AI coding assistant (Anthropic's Claude). Under my direction, AI generated most of the C code, build scripts, installer, updater, guide images and automated tests. I (DarthPoti) defined the features and design, tested it in OBS Studio, and maintain it and handle bug reports.*

## English

Clipatron by DarthPoti is a free, open-source OBS Studio plugin that saves a clip when something great happens on stream: your trigger word, a shout, or a chat spike. Clips are saved on your PC (replay buffer), on your Twitch channel, or both, with an optional VOD marker. Windows, macOS and Linux. Download it from [Releases](https://github.com/DarthPoti/Obs-Clipatron-DarthPoti/releases); more plugins at [codepoti.com](https://codepoti.com).

## Licencia

Copyright © 2026 DarthPoti. Distribuido bajo la licencia GNU GPL versión 3 o posterior (ver [LICENSE](LICENSE)). Los avisos de componentes de terceros que exige su licencia están en [TERCEROS.md](TERCEROS.md).
