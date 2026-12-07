# Imágenes de la guía (by DarthPoti)

Las imágenes de `data/guia/es` y `data/guia/en` (1120×520, se muestran a 560×260) se generan con:

```
python3 gen.py 1.4.0      # crea los .html (es-*, en-*) con la versión de la portada de novedades
node render.js ../../data/guia   # los convierte en PNG con Playwright
```

Necesita en esta carpeta las fuentes Oswald y Share Tech Mono (licencia OFL, las del logo) y
`censortron-icono.svg` y `censortron-horizontal-fondo-oscuro.svg` de `assets/`.
Después conviene reducir los PNG a 256 colores para que pesen poco.
En cada versión nueva, regenera al menos `novedades.png` con el número de versión.
