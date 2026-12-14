# Historial de versiones

## 1.0.1 - 2026-12-14
- Arreglado: el atajo «Clipatron: guardar clip ahora» no aparecía en Ajustes › Atajos de teclado después de reiniciar OBS (solo salían «activar» y «pausar detección»). OBS no deja registrar atajos sueltos en los filtros guardados en la escena.
- Los tres atajos de Clipatron salen ahora bajo el nombre de tu micro (la fuente que lleva el filtro) y se guardan con él. Para encontrarlos, escribe «Clipatron» en el buscador de Atajos de teclado.
- Si ya tenías teclas asignadas a «activar/pausar detección», hay que volver a asignarlas una vez.

## 1.0.0 - 2026-12-14
Primera versión estable de Clipatron by DarthPoti. Es la beta 1.0.0-beta.1 dada por buena, sin cambios de funcionamiento.

- Nuevo: «Dónde guardar el clip»: en tu PC, en tu canal de Twitch o en los dos.
- Conexión con tu cuenta de Twitch con un código (twitch.tv/activate), sin contraseñas. Se puede desconectar cuando quieras.
- El clip de Twitch dura lo mismo que el del PC (máximo 60 s, el límite de Twitch) y puede llevar un título.
- Opcional: marcador en el VOD con el motivo del clip.
- Guía nueva en una ventana dentro de OBS con imágenes y botones Atrás y Siguiente, igual que en el resto de plugins by DarthPoti (Herramientas › CodePoti › Clipatron › Guía de uso).
- Logo e imagen de cabecera de Clipatron.
- De serie solo se activa la palabra de activación; «Voz fuerte y gritos» y «Chat de Twitch» vienen apagados y se activan con su casilla. La guía explica cómo.
- Reconocimiento de la palabra mucho más fiable: dos escuchas a la vez, una que no pierde tu palabra y otra que la contrasta con el vocabulario normal del español; solo cuenta al acabar la frase. Ajuste nuevo «Precisión al oír la palabra» (Estricta, Equilibrada, Permisiva). En habla real sin la palabra, los clips falsos bajan de uno cada 2 minutos a uno por hora (Equilibrada).
- Cada vez que dices la palabra de activación sale un clip, aunque la repitas mientras se guarda el anterior.
- Varias palabras o frases de activación separadas por comas (por ejemplo «clip, marca eso, menuda jugada»).

## 1.0.0-beta.1 - 2026-12-09
Versión beta pública de Clipatron by DarthPoti: ya tiene todo lo que llevará la 1.0.0 y falta terminar de probarla en directos reales. Si algo falla, cuéntalo en Issues.

- Nuevo: «Dónde guardar el clip»: en tu PC, en tu canal de Twitch o en los dos.
- Conexión con tu cuenta de Twitch con un código (twitch.tv/activate), sin contraseñas. Se puede desconectar cuando quieras.
- El clip de Twitch dura lo mismo que el del PC (máximo 60 s, el límite de Twitch) y puede llevar un título.
- Opcional: marcador en el VOD con el motivo del clip.
- Guía nueva en una ventana dentro de OBS con imágenes y botones Atrás y Siguiente, igual que en el resto de plugins by DarthPoti (Herramientas › CodePoti › Clipatron › Guía de uso).
- Logo e imagen de cabecera de Clipatron.
- De serie solo se activa la palabra de activación; «Voz fuerte y gritos» y «Chat de Twitch» vienen apagados y se activan con su casilla. La guía explica cómo.
- Reconocimiento de la palabra mucho más fiable: dos escuchas a la vez, una que no pierde tu palabra y otra que la contrasta con el vocabulario normal del español; solo cuenta al acabar la frase. Ajuste nuevo «Precisión al oír la palabra» (Estricta, Equilibrada, Permisiva). En habla real sin la palabra, los clips falsos bajan de uno cada 2 minutos a uno por hora (Equilibrada).
- Cada vez que dices la palabra de activación sale un clip, aunque la repitas mientras se guarda el anterior.
- Varias palabras o frases de activación separadas por comas (por ejemplo «clip, marca eso, menuda jugada»).

## 0.1.0-beta.3 - 2026-12-08
- Arreglado: en Windows OBS se cerraba de golpe al guardar un clip (al apuntarlo en Clipatron-registro.csv).
- La compilación de Windows ahora falla si se vuelve a usar la función que lo provocaba.

## 0.1.0-beta.2 - 2026-12-07
- Arreglado: en Windows OBS no cargaba el plugin («clipatron: Error» en el Gestor de plugins). Faltaba enlazar la biblioteca de red de Windows que usa el chat de Twitch.
- La compilación de Windows ahora falla si vuelve a pasar algo así, en vez de generar un plugin que no carga.

## 0.1.0-beta.1 - 2026-12-07
Primera versión de prueba de Clipatron by DarthPoti.

- Filtro de audio «Clipatron by DarthPoti» para el micrófono (no cambia el sonido).
- Palabra de activación elegible (varias separadas por comas), reconocida en tu equipo con Vosk. Avisa si el modelo de voz no conoce la palabra.
- Detección de gritos y subidas de voz respecto a tu voz normal, con sensibilidad Baja, Media o Alta.
- Lectura anónima del chat de Twitch: picos de mensajes y oleadas de risas, con actividad del chat elegible (Automático o de menos de 10 a más de 300 mensajes por minuto).
- Guarda el clip con el buffer de repetición de OBS tras un margen para la reacción, lo renombra con la fecha y el motivo y lo apunta en Clipatron-registro.csv.
- Enciende el buffer al empezar el directo, avisa si es más corto que el clip y lo ajusta con un botón.
- Atajos: guardar clip ahora, activar y pausar la detección.
- Guía al instalar y al actualizar, y actualizador desde GitHub Releases.
