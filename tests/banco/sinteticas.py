#!/usr/bin/env python3
# Censortron by DarthPoti - genera audios de prueba con voces sinteticas
# (espeak-ng: Espana y Latinoamerica, varias voces y velocidades) y ruido.
# Sirve mientras no haya grabaciones reales; no sustituye a voces humanas.
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Uso: sinteticas.py carpeta_salida [n_frases]
import os, random, re, subprocess, sys
import numpy as np
from censura import RAIZ

PLANTILLAS = [
    "vaya {w} de partida, otra vez me han matado",
    "eres un {w}, no me cubres nunca",
    "qué {w} más grande, tío",
    "no seas {w} y tira para la derecha",
    "me han matado otra vez, {w}",
    "venga va, esto es una {w}, me voy",
    "oye {w}, pásame munición que no tengo",
    "pero qué haces, {w}, que nos matan",
    "{w}, se me ha caído la conexión",
    "mira que eres {w}, ha sido culpa tuya",
]
LIMPIAS = [
    "hola a todos y bienvenidos al directo de hoy",
    "vamos a jugar unas partidas y luego charlamos un rato",
    "la disputa por el primer puesto está muy reñida",
    "he comprado una computadora nueva para jugar",
    "el diputado habló en la radio esta mañana",
    "mi abuela hace un pollo al horno buenísimo",
    "en el monte había cabras por todas partes",
    "esa jugada ha sido de cultura general",
    "voy a por munición al edificio de la izquierda",
    "cuidado que viene uno por detrás del coche",
    "ponte el casco y las botas que vamos al mapa grande",
    "la reputación del equipo está en juego",
    "gracias por la suscripción, eres un crack",
    "me encanta la música de este juego",
    "la pitón se escondió debajo de la roca",
    "compré una concha marina en la playa",
    "el pajarito cantaba en la ventana",
    "hay que calcular bien el tiempo del salto",
    "mamá me llama para cenar, ahora vuelvo",
    "el vergel estaba lleno de flores",
    "pásame el botiquín que me queda poca vida",
    "si ganamos esta ronda subimos de liga",
    "la partida de ayer fue increíble",
    "quiero probar el modo cooperativo con vosotros",
]
VOCES = ["es", "es-419"]
VARIANTES = ["", "+m1", "+m3", "+m5", "+m7", "+f1", "+f2", "+f4", "+klatt", "+croak", "+whisper"]


def palabras_lista():
    out = []
    for l in open(os.path.join(RAIZ, "data", "palabras.txt"), encoding="utf-8-sig"):
        l = re.sub(r"\(.*?\)", "", l.split("#")[0]).strip()
        if l and "*" not in l and len(l.split()) <= 3:
            out.append(l)
    return out


def ruido(n, tipo, rng):
    w = rng.standard_normal(n)
    if tipo == "blanco":
        return w
    f = np.fft.rfft(w)
    k = np.arange(len(f)); k[0] = 1
    if tipo == "rosa":
        f /= np.sqrt(k)
    elif tipo == "marron":
        f /= k
    elif tipo == "musica":
        # acordes que cambian: tonos y armonicos con ritmo
        t = np.arange(n) / 16000.0
        s = np.zeros(n)
        for c in range(0, n, 8000):
            base = rng.choice([110, 131, 147, 165, 196, 220])
            for h in (1, 1.25, 1.5, 2, 3):
                s[c:c + 8000] += np.sin(2 * np.pi * base * h * t[c:c + 8000]) / h
        s *= 0.6 + 0.4 * (np.sin(2 * np.pi * 2 * t) > 0)
        return s + 0.05 * w
    return np.fft.irfft(f, n)


def main():
    out = sys.argv[1]
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 200
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(7)
    random.seed(7)
    lista = palabras_lista()
    man = open(os.path.join(out, "manifiesto.tsv"), "w", encoding="utf-8")
    for i in range(n):
        voz = VOCES[i % 2] + random.choice(VARIANTES)
        vel = random.choice([135, 150, 165, 180, 195])
        if i % 4 == 3:
            texto = random.choice(LIMPIAS)
        else:
            texto = random.choice(PLANTILLAS).format(w=random.choice(lista))
        crudo = os.path.join(out, f"tmp_{i}.wav")
        subprocess.run(["espeak-ng", "-v", voz, "-s", str(vel), "-p", str(random.randint(30, 70)),
                        "-w", crudo, texto], check=True)
        x = subprocess.run(["ffmpeg", "-v", "error", "-i", crudo, "-ac", "1", "-ar", "16000", "-f", "s16le", "-"],
                           capture_output=True, check=True).stdout
        os.remove(crudo)
        v = np.frombuffer(x, dtype=np.int16).astype(np.float64)
        v = np.concatenate([np.zeros(8000), v, np.zeros(8000)])
        cond = ["limpio", "rosa", "musica", "marron"][i % 4 if i % 8 < 4 else (i + 1) % 4]
        snr = random.choice([15, 10, 5])
        if cond != "limpio":
            r = ruido(len(v), cond, rng)
            pv, pr = np.mean(v ** 2), np.mean(r ** 2) + 1e-9
            v = v + r * np.sqrt(pv / (pr * 10 ** (snr / 10)))
            grupo = f"sint-{cond}-{snr}dB"
        else:
            grupo = "sint-limpio"
        v = np.clip(v / max(1.0, np.abs(v).max() / 30000), -32768, 32767).astype(np.int16)
        nombre = f"s{i:04d}.wav"
        import wave
        with wave.open(os.path.join(out, nombre), "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(v.tobytes())
        man.write(f"{nombre}\t{texto}\t{grupo}\n")
    man.close()
    print(f"{n} audios en {out}")


if __name__ == "__main__":
    main()
