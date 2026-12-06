# Censortron by DarthPoti - extrae de MLS (parquet) los clips con palabras de la lista
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# y una muestra de clips limpios para medir pitidos sin motivo.
import sys, os, re, random
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import pyarrow.parquet as pq
from censura import Comparador, RAIZ
out = sys.argv[1]; files = sys.argv[2:]
os.makedirs(out, exist_ok=True)
comp = Comparador(os.path.join(RAIZ,"data","palabras.txt"), os.path.join(RAIZ,"data","palabras_seguras.txt"), "/tmp")
rx = re.compile(r"[\wáéíóúüñ]+")
random.seed(1)
man_s = open(os.path.join(out, "con_palabras.tsv"), "a", encoding="utf-8")
man_l = open(os.path.join(out, "limpias.tsv"), "a", encoding="utf-8")
for f in files:
    pf = pq.ParquetFile(f)
    ns = nl = 0
    for rg in range(pf.num_row_groups):
        t = pf.read_row_group(rg, columns=["transcript", "speaker_id", "id"]).to_pylist()
        sel = []
        for i, r in enumerate(t):
            pal = [(w, 0, 0) for w in rx.findall(r["transcript"].lower())]
            hits = comp.buscar(pal, 1)
            if hits: sel.append((i, "s"))
            elif random.random() < 0.012: sel.append((i, "l"))
        if not sel: continue
        a = pf.read_row_group(rg, columns=["audio"]).column("audio").to_pylist()
        for i, k in sel:
            r = t[i]; nombre = f"{r['id']}.flac"
            sub = "s" if k == "s" else "l"
            os.makedirs(os.path.join(out, sub), exist_ok=True)
            open(os.path.join(out, sub, nombre), "wb").write(a[i]["bytes"])
            line = f"{sub}/{nombre}\t{r['transcript']}\tmls-{r['speaker_id']}\n"
            (man_s if k == "s" else man_l).write(line)
            if k == "s": ns += 1
            else: nl += 1
    man_s.flush(); man_l.flush()
    print(f, ns, nl, flush=True)
