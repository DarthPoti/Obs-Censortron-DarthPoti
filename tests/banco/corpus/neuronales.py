# Censortron by DarthPoti - frases de directo con voces neuronales (piper)
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import os, sys, random, wave, glob
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from sinteticas import PLANTILLAS, LIMPIAS, palabras_lista
from piper import PiperVoice, SynthesisConfig
OUT = os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/sets/neuronales"; os.makedirs(OUT, exist_ok=True)
random.seed(5)
lista = palabras_lista()
man = open(os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/sets/C_neuronales.tsv", "w", encoding="utf-8")
for mp in sorted(glob.glob(os.environ.get("BANCO", os.path.expanduser("~/banco-censortron")) + "/voces/*.onnx")):
    v = PiperVoice.load(mp)
    nombre = os.path.basename(mp).split("-")[0] + "-" + os.path.basename(mp).split("-")[1]
    acento = nombre.split("_")[1].split("-")[0].lower()  # ES / MX / AR
    nsp = v.config.num_speakers
    for i in range(40):
        spk = i % nsp if nsp > 1 else None
        if i % 4 == 3: texto = random.choice(LIMPIAS)
        else: texto = random.choice(PLANTILLAS).format(w=random.choice(lista))
        cfg = SynthesisConfig(speaker_id=spk, length_scale=random.choice([0.85, 1.0, 1.15]))
        ruta = f"{OUT}/{nombre}_{i}.wav"
        with wave.open(ruta, "wb") as w:
            v.synthesize_wav(texto, w, syn_config=cfg)
        man.write(f"{ruta}\t{texto}\tneuronal-{acento}\n")
    print(nombre, flush=True)
