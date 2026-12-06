# Censortron by DarthPoti - construye los conjuntos de prueba
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys, re, random, collections, glob
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import pyarrow.parquet as pq
from censura import Comparador, RAIZ
W = os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")); OUT = W + "/sets"
os.makedirs(OUT, exist_ok=True)
random.seed(42)
comp = Comparador(RAIZ + "/data/palabras.txt", RAIZ + "/data/palabras_seguras.txt", "/tmp")
rx = re.compile(r"[\wáéíóúüñ]+")
def ents(t): return [e for a, b, e in comp.buscar([(w, 0, 0) for w in rx.findall(t.lower())], 1)]

# A: MLS con palabras, max 20 por entrada, sin repetir demasiado lector
filas = [l.rstrip("\n").split("\t") for l in open(W + "/data/mlsall/con_palabras.tsv", encoding="utf-8")]
random.shuffle(filas)
por_ent = collections.Counter(); A = []
for f in filas:
    e = ents(f[1])
    if not e or any(por_ent[x] >= 20 for x in e): continue
    for x in e: por_ent[x] += 1
    A.append((W + "/data/mlsall/" + f[0], f[1], "real-audiolibros"))
# B: limpias. MLS 400 + acentos
filas = [l.rstrip("\n").split("\t") for l in open(W + "/data/mlsall/limpias.tsv", encoding="utf-8")]
random.shuffle(filas)
B = [(W + "/data/mlsall/" + f[0], f[1], "limpia-audiolibros") for f in filas[:400]]
extra_A = []
os.makedirs(W + "/data/acentos", exist_ok=True)
for p in sorted(glob.glob(W + "/dl/hf/*.parquet")):
    n = os.path.basename(p)[:-8]
    t = pq.read_table(p).to_pylist()
    random.shuffle(t)
    k = 0
    for i, r in enumerate(t):
        ruta = f"{W}/data/acentos/{n}_{i}.wav"
        e = ents(r["text"])
        if e or k < 160:
            open(ruta, "wb").write(r["audio"]["bytes"])
            if e: extra_A.append((ruta, r["text"], "real-acento-" + n.split("_")[0]))
            else: B.append((ruta, r["text"], "limpia-" + n.split("_")[0])); k += 1
NOMBRE = {"ar": "argentinian", "cl": "chilean", "co": "colombian", "pe": "peruvian", "pr": "puertorican", "ve": "venezuelan"}
for d in sorted(glob.glob(W + "/dl/slr/es_*")):
    if not os.path.isdir(d) or not os.path.exists(d + "/line_index.tsv"): continue
    pais = NOMBRE[os.path.basename(d).split("_")[1]]
    t = [l.rstrip("\n").split("\t") for l in open(d + "/line_index.tsv", encoding="utf-8") if "\t" in l]
    random.shuffle(t); k = 0
    for f in t:
        ruta = f"{d}/{f[0]}.wav"
        if not os.path.exists(ruta): continue
        e = ents(f[1])
        if e: extra_A.append((ruta, f[1], "real-acento-" + pais))
        elif k < 160: B.append((ruta, f[1], "limpia-" + pais)); k += 1
for nombre, filas in (("A_palabrotas_reales", A + extra_A), ("B_limpias", B)):
    with open(f"{OUT}/{nombre}.tsv", "w", encoding="utf-8") as m:
        for r in filas: m.write("\t".join(r) + "\n")
    print(nombre, len(filas), collections.Counter(r[2] for r in filas))
print("entradas en A:", len(por_ent))
