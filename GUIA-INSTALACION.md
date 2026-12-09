# Guía de instalación de Clipatron by DarthPoti

Autor: DarthPoti · Versión 1.0.0-beta.1

## 1. Instalar

### Windows
1. Cierra OBS Studio.
2. Descarga `Clipatron-X.Y.Z-windows-x64-instalador.exe` de la página de Releases y ábrelo.
3. Si Windows muestra «Windows protegió su PC», pulsa **Más información → Ejecutar de todas formas** (el instalador aún no tiene firma digital).
4. Comprueba que la carpeta es la de OBS (normalmente `C:\Program Files\obs-studio`) y pulsa Instalar.

> Instalación manual: descomprime el `.zip` y copia sus carpetas `obs-plugins` y `data` dentro de la carpeta de OBS.

### macOS
1. Cierra OBS. Descarga `Clipatron-X.Y.Z-macos.zip` y descomprímelo.
2. Haz doble clic en `instalar.command`.
3. Si macOS dice que no se puede abrir y ofrece «Trasladar a la papelera» (el plugin aún no está firmado con un certificado de pago de Apple; no es un virus): pulsa **Hecho**, abre **Ajustes del Sistema › Privacidad y seguridad**, pulsa **Abrir igualmente** junto al aviso y vuelve a abrir `instalar.command`. Más detalles en `LEEME-PRIMERO.txt`.

### Linux
1. Cierra OBS. Descarga `Clipatron-X.Y.Z-linux-x86_64.tar.gz` y descomprímelo.
2. Ejecuta `./instalar.sh`. Se instala en `~/.config/obs-studio/plugins/clipatron`.
3. La versión Flatpak de OBS no carga plugins externos de esta forma.

## 2. Activar el buffer de repetición

Clipatron guarda los clips con el buffer de repetición de OBS:

1. **Ajustes › Salida**. En modo Sencillo, sección **Buffer de repetición**; en modo Avanzado, pestaña **Grabación**.
2. Marca **Activar el buffer de repetición** y pon **70 segundos** (60 de clip + 10 de reacción).
3. Acepta. Si OBS lo pide, reinícialo.

Los clips se guardan en la misma carpeta que tus grabaciones.

## 3. Poner el filtro

1. En el Mezclador de audio, engranaje o tres puntos de tu micrófono → **Filtros**.
2. **+** → **Clipatron by DarthPoti**. Ponlo solo en una fuente: tu micrófono.
3. Revisa los ajustes:
   - **Qué hacer al detectar un momento**: duración del clip y margen para la reacción. Si el buffer es más corto de lo necesario, pulsa «Ajustar el buffer».
   - **Palabras o frases de activación**: escribe las tuyas, palabras sueltas o frases enteras separadas por comas (como «clip, marca eso, menuda jugada»). Solo reacciona a eso; una frase salta solo si la dices entera. Si sale un aviso de que el modelo de voz no la conoce, elige otra. Pruébala diciéndola en voz alta.
   - **Voz fuerte y gritos** (apagado de serie): marca la casilla del grupo si quieres clips cuando gritas. Sensibilidad Media.
   - **Chat de Twitch** (apagado de serie): marca la casilla, escribe tu nombre de canal y la actividad normal de tu chat (o Automático).
   - **Cuándo guardar**: si salen demasiados clips, baja la sensibilidad o sube la pausa; si se escapan momentos, súbela.

## 4. Clips en Twitch (opcional)

1. En el filtro, en «Dónde guardar el clip», elige «En mi canal de Twitch» o «En mi PC y en Twitch».
2. Pulsa «Conectar con Twitch». Se abre twitch.tv/activate en tu navegador: comprueba el código y pulsa «Autorizar».
3. En unos segundos el filtro pone «Conectado a Twitch como …». Clipatron nunca ve tu contraseña; puedes desconectar la cuenta con el botón del filtro o en twitch.tv › Ajustes › Conexiones.
4. Twitch solo crea clips mientras estás en directo (máximo 60 s). El enlace aparece en el filtro y en tu panel de creador › Clips. Si marcas «Poner también un marcador en el VOD», lo encontrarás en el vídeo del directo.

La guía con imágenes se puede volver a abrir en Herramientas › CodePoti › Clipatron › Guía de uso.

## 5. Otros idiomas

El modelo de voz incluido es de español. Para otro idioma, descarga un modelo pequeño de https://alphacephei.com/vosk/models, descomprímelo y elige su carpeta en **Carpeta del modelo de voz**.

## 6. Problemas

- **No se guarda nada**: comprueba que el buffer de repetición está activado y encendido (botón «Iniciar buffer de repetición» en Controles). Mira el registro de OBS (Ayuda › Archivos de registro) y busca `[Clipatron]`.
- **La palabra de activación no salta**: dila clara y sola. Prueba otra palabra o varias separadas por comas.
- **El chat no conecta**: escribe solo el nombre del canal (sin espacios). Clipatron se reconecta solo si se corta internet.
