# Imágenes de la guía (by DarthPoti)

Las imágenes de `data/guia/es` y `data/guia/en` (1120×520, se muestran a 560×260) se generan con:

```
python3 gen.py 1.0.0             # crea los .html (es-*, en-*) con la versión de la portada de novedades
node render.js ../../data/guia   # los convierte en PNG con Playwright
```

Después conviene reducir los PNG a 256 colores para que pesen poco.
En cada versión nueva, regenera al menos `novedades.png` (y cambia sus tres líneas en `gen.py`).
La cabecera de GitHub y el icono están en `tools/marca` (`python3 marca.py && node render.js`).
