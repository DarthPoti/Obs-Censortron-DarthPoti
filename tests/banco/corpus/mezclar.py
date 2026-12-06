# Censortron by DarthPoti - mezcla voces con musica (MUSAN) o ruido a SNR fija
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys, random, glob, subprocess, wave
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from sinteticas import ruido
S = os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/sets"; OUT = S + "/mezclas"; os.makedirs(OUT, exist_ok=True)
random.seed(9); rng = np.random.default_rng(9)
musica = sorted(glob.glob(os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/dl/musan/musan/music/*/*.wav"))
ruidos = sorted(glob.glob(os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/dl/musan/musan/noise/*/*.wav"))
def leer(r):
    x = subprocess.run(["ffmpeg", "-v", "error", "-i", r, "-ac", "1", "-ar", "16000", "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(x, dtype=np.int16).astype(np.float64)
def fondo(n, tipo):
    if tipo == "musica" or (tipo == "ruido" and ruidos):
        f = leer(random.choice(musica if tipo == "musica" else ruidos))
        if len(f) < n: f = np.tile(f, n // max(len(f), 1) + 1)
        o = random.randint(0, len(f) - n); return f[o:o + n]
    return ruido(n, "rosa", rng)
def fila(m): return [l.rstrip("\n").split("\t") for l in open(f"{S}/{m}.tsv", encoding="utf-8")]
A = fila("A_palabrotas_reales"); C = fila("C_neuronales"); B = fila("B_limpias")
random.shuffle(A); random.shuffle(B)
C = [f for i, f in enumerate(C) if not f[1].startswith(tuple(x[:10] for x in []))]
trabajo = [(f, "con") for f in A[:240]] + [(f, "con") for f in C] + [(f, "sin") for f in B[:300]]
man = open(f"{S}/D_con_fondo.tsv", "w", encoding="utf-8")
for i, (f, k) in enumerate(trabajo):
    v = leer(f[0]); tipo = random.choice(["musica", "musica", "ruido"]); snr = random.choice([10, 5])
    r = fondo(len(v), tipo)
    pv, pr = np.mean(v ** 2), np.mean(r ** 2) + 1e-9
    m = v + r * np.sqrt(pv / (pr * 10 ** (snr / 10)))
    m = np.clip(m / max(1.0, np.abs(m).max() / 30000), -32768, 32767).astype(np.int16)
    ruta = f"{OUT}/d{i:04d}.wav"
    with wave.open(ruta, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(m.tobytes())
    origen = f[2].split("-")[0]
    man.write(f"{ruta}\t{f[1]}\tfondo-{tipo}-{snr}dB-{origen}\n")
print(len(trabajo))
