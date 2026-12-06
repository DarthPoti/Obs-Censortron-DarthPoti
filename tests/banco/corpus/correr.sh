#!/bin/bash
# Censortron by DarthPoti - banco de pruebas. Copyright (C) 2026 DarthPoti. GPL-3.0-or-later
# correr.sh NOMBRE MANIFIESTO [opciones de banco.py]  -> resultados/NOMBRE.json (4 trozos en paralelo)
N=$1; M=$2; shift 2
R=${BANCO:-$HOME/banco-censortron}/resultados; mkdir -p $R/tmp
split -n r/4 -d $M $R/tmp/$N.part.
for k in 0 1 2 3; do
  python3 $(dirname "$0")/../banco.py --vosk ${BANCO:-$HOME/banco-censortron}/dl/whl/vosk/libvosk.so \
    --modelo ${BANCO:-$HOME/banco-censortron}/models/modelo-ajustado --manifiesto $R/tmp/$N.part.0$k --salida $R/tmp/$N.$k.json "$@" > /dev/null 2>&1 &
done
wait
python3 "$(dirname "$0")/juntar.py" $R/$N.json $R/tmp/$N.?.json
