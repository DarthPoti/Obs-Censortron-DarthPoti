# Banco de pruebas de Censortron by DarthPoti

Mide el reconocimiento igual que lo hace el filtro de audio (Vosk + comparador):

- **tapadas**: palabras de la lista que detecta.
- **a tiempo N**: las que se detectan antes de que salgan con un retardo de N ms.
- **sin motivo/h**: pitidos por hora en frases que no tienen palabras de la lista.
- **reacción**: segundos desde que termina la palabra hasta que el filtro lo sabe.

## Uso

```
# audios sinteticos (espeak-ng) con ruido y musica, mientras no haya voces reales
python3 tests/banco/sinteticas.py /tmp/banco/sint 200
# medir (libvosk y modelo de un paquete compilado)
python3 tests/banco/banco.py --vosk .../libvosk.so --modelo .../modelo-es \
  --manifiesto /tmp/banco/sint/manifiesto.tsv --sens 2 --salida informe.json
```

El manifiesto es un TSV: `ruta_audio<TAB>texto<TAB>grupo`. Sirve para cualquier
corpus de voz con transcripcion (OpenSLR, Common Voice, MLS...).
