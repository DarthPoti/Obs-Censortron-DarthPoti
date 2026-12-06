# Censortron by DarthPoti - marca cada audio del manifiesto como limpia, envocab
# (palabras de la lista que el modelo conoce) o fueravocab (solo por parecido)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Uso: etiquetar.py libvosk.so carpeta_modelo manifiesto.tsv [...]
import sys, os, re, collections
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import detectores
from censura import Comparador, RAIZ
lib = detectores.cargar_vosk(sys.argv[1]); m = lib.vosk_model_new(sys.argv[2].encode())
c = Comparador(RAIZ + "/data/palabras.txt", RAIZ + "/data/palabras_seguras.txt", "/tmp")
for f in sys.argv[3:]:
    out = []; cnt = collections.Counter()
    for l in open(f, encoding="utf-8"):
        r = l.rstrip("\n").split("\t")
        e = [e for a, b, e in c.buscar([(w, 0, 0) for w in re.findall(r"[\wáéíóúüñ]+", r[1].lower())], 1)]
        if not e: tag = "limpia"
        elif all(all(lib.vosk_model_find_word(m, x.encode()) >= 0 for x in en.lower().split()) for en in e): tag = "envocab"
        else: tag = "fueravocab"
        r[2] = r[2].split("|")[0] + "|" + tag; cnt[tag] += 1; out.append("\t".join(r))
    open(f, "w", encoding="utf-8").write("\n".join(out) + "\n"); print(f, dict(cnt))
