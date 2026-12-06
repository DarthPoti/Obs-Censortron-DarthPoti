#!/bin/bash
# Censortron by DarthPoti - descarga el corpus de voces para el banco de pruebas
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Necesita ~25 GB libres durante la descarga (luego ~8 GB). Carpeta: $BANCO
set -e
B=${BANCO:-$HOME/banco-censortron}; mkdir -p $B/{dl/mls,dl/hf,dl/slr,dl/musan,dl/whl,models,voces,data}
HF=https://huggingface.co
# Vosk (libreria) y modelo pequeno, ajustado igual que en el plugin
(cd $B/dl/whl && pip download -q --no-deps vosk --platform manylinux_2_12_x86_64 --only-binary=:all: -d . && unzip -q -o vosk-*.whl 'vosk/libvosk.so')
(cd $B/models && curl -sSLO https://alphacephei.com/vosk/models/vosk-model-small-es-0.42.zip && unzip -q vosk-model-small-es-0.42.zip \
  && cp -r vosk-model-small-es-0.42 modelo-ajustado && "$(dirname "$0")/../../../scripts/ajustar-modelo.sh" modelo-ajustado)
# Multilingual LibriSpeech espanol (audiolibros): se filtran frases con palabras de la lista
for i in $(seq -w 0 29); do curl -sSL -o $B/dl/mls/train-$i.parquet $HF/datasets/facebook/multilingual_librispeech/resolve/main/spanish/train-000$i-of-00030.parquet; done
curl -sSL -o $B/dl/mls/test.parquet $HF/datasets/facebook/multilingual_librispeech/resolve/main/spanish/test-00000-of-00001.parquet
python3 "$(dirname "$0")/mls_filtrar.py" $B/data/mlsall $B/dl/mls/*.parquet && rm $B/dl/mls/train-*.parquet
# Acentos (Google crowdsourced, OpenSLR 61/71/72/74/75)
for p in argentinian/male/train-00000-of-00002-920b805572ae222f chilean/female/train-00000-of-00002-b4948fa123a3176b \
         chilean/male/train-00000-of-00003-07d5ac1d67ebead8 colombian/female/train-00000-of-00003-f5351e75d6156066 \
         colombian/male/train-00000-of-00003-5321ea03dacc9bf6; do
  n=$(echo $p | cut -d/ -f1,2 | tr / _)
  curl -sSL -o $B/dl/hf/$n.parquet "$HF/datasets/ylacombe/google-$(echo $p|cut -d/ -f1)-spanish/resolve/main/$(echo $p|cut -d/ -f2-).parquet"
done
for f in 61/es_ar_female 74/es_pr_female 75/es_ve_male; do b=$(basename $f)
  curl -sSL -o $B/dl/slr/$b.zip https://openslr.elda.org/resources/$f.zip && unzip -q -o $B/dl/slr/$b.zip -d $B/dl/slr/$b && rm $B/dl/slr/$b.zip; done
# Musica (MUSAN, OpenSLR 17)
curl -sSL https://openslr.elda.org/resources/17/musan.tar.gz | tar xz -C $B/dl/musan --wildcards 'musan/music/*' 'musan/noise/*'
# Voces neuronales (piper) de Espana, Mexico y Argentina
for p in es_AR/daniela/high/es_AR-daniela-high es_ES/carlfm/x_low/es_ES-carlfm-x_low es_ES/davefx/medium/es_ES-davefx-medium \
         es_ES/mls_10246/low/es_ES-mls_10246-low es_ES/mls_9972/low/es_ES-mls_9972-low es_ES/sharvard/medium/es_ES-sharvard-medium \
         es_MX/ald/medium/es_MX-ald-medium es_MX/claude/high/es_MX-claude-high; do
  for e in onnx onnx.json; do curl -sSL -o $B/voces/$(basename $p).$e $HF/rhasspy/piper-voices/resolve/main/es/$p.$e; done; done
echo "Listo. Ahora: construir.py, neuronales.py (pip install piper-tts), mezclar.py y correr.sh"
