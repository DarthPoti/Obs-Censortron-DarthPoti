# Censortron by DarthPoti - banco de pruebas
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# resume un resultado en 5 bloques: reales en vocab, fuera de vocab, neuronales, con fondo, limpias
import json, sys, math, statistics
for f in sys.argv[1:]:
    d = json.load(open(f)); G = d["bruto"]
    def blo(pred):
        e = t = s = fp = 0; at = {}; rx = []
        for n, g in G.items():
            if not pred(n): continue
            e += g["esperadas"]; t += g["tapadas"]; s += g["segundos"]; fp += g["sin_motivo"]; rx += g["reaccion"]
            for k, v in g["a_tiempo"].items(): at[k] = at.get(k, 0) + v
        rx.sort(); e1 = max(e, 1)
        p90 = rx[min(len(rx)-1, math.ceil(0.9*len(rx))-1)] if rx else float("nan")
        return f"tapa {100*t/e1:5.1f}% | a 1,5s {100*at.get('1500',0)/e1:5.1f}% | a 3s {100*at.get('3000',0)/e1:5.1f}% | pitidos sin motivo/h {fp/max(s/3600,1e-9):6.1f} | reacción p90 {p90:.2f}s"
    print(f"== {f.split('/')[-1]}  CPU {100*d['cpu']:.0f}%")
    for nom, p in [("reales (vocab)", lambda n: n.startswith("real") and n.endswith("|envocab")),
                   ("reales (fuera vocab)", lambda n: n.startswith("real") and n.endswith("fueravocab")),
                   ("neuronales (vocab)", lambda n: n.startswith("neuronal") and n.endswith("|envocab")),
                   ("neuronales (fuera)", lambda n: n.startswith("neuronal") and n.endswith("fueravocab")),
                   ("con fondo (vocab)", lambda n: n.startswith("fondo") and n.endswith("|envocab")),
                   ("limpias reales", lambda n: n.startswith("limpia")),
                   ("limpias con fondo", lambda n: n.startswith("fondo") and n.endswith("limpia"))]:
        print(f"  {nom:22s} {blo(p)}")
