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

## Detectores que compara (`--modo`)

- `actual`: lo que hacía la beta 3 (reconocedor completo; tapa con parciales exactos y con finales).
- `ventanas`: detector rápido. Cada `--salto` s vuelve a reconocer solo el último `--ventana` s
  (`--sin-gramatica` = con el modelo completo, que es lo que usa el plugin desde la beta 4).
- `mixto`: los dos a la vez.

El tiempo de cálculo se mide con el tiempo de CPU del hilo, así que se pueden lanzar varios a la vez.

## Corpus de voces reales (`corpus/`)

```
corpus/descargar.sh          # ~25 GB: MLS español, acentos (Google/OpenSLR), MUSAN, voces piper
python3 corpus/construir.py  # A_palabrotas_reales.tsv y B_limpias.tsv
python3 corpus/neuronales.py # C_neuronales.tsv (pip install piper-tts)
python3 corpus/mezclar.py    # D_con_fondo.tsv (música y ruido a 10 y 5 dB)
python3 corpus/etiquetar.py libvosk.so modelo sets/*.tsv   # envocab / fueravocab / limpia
corpus/correr.sh NOMBRE sets/TODO.tsv --modo ventanas --sin-gramatica --conf 0
python3 corpus/resumen.py $BANCO/resultados/NOMBRE.json
```

## Resultados (2026-12-06, 3.739 audios, Vosk small es 0.42 ajustado)

| Bloque | Beta 3, retardo 3 s | Detector rápido, retardo 1,5 s |
| --- | --- | --- |
| Frases reales (audiolibros, 68 lectores + acentos), palabra que el modelo conoce | 81,0 % a tiempo | **88,3 %** |
| Voces neuronales España/México/Argentina | 72,6 % | 71,9 % |
| Con música o ruido de fondo (10 y 5 dB) | 64,5 % | 65,8 % |
| Pitidos sin motivo en habla real limpia (6 acentos) | 11,5 por hora | **6,1 por hora** |
| Pitidos sin motivo con música/ruido | 18,1 por hora | **7,0 por hora** |
| Reacción (p90, desde el final de la palabra) | 1,94 s | **0,44 s** |
| CPU (un núcleo del servidor de pruebas) | 10 % | 37 % |

Con 1,5 s, la beta 3 solo tapaba a tiempo el 24 %. Detalle por grupo en `resultados-*.json`.

**Límite conocido:** 130 de las 295 palabras de la lista no están en el vocabulario del modelo
pequeño (weón, culiao, pelotudo, malparido, gilipuertas...). Esas solo se pillan por parecido
fonético y se tapan poco (27 % en voz real), con cualquier retardo.
