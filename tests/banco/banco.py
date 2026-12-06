#!/usr/bin/env python3
# Censortron by DarthPoti - banco de pruebas del reconocimiento
# Reproduce lo que hace el filtro de audio (Vosk + comparador) sobre muchos
# audios y mide: palabras tapadas, pitidos sin motivo y tiempo de reaccion.
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Uso: banco.py --vosk libvosk.so --modelo carpeta --manifiesto lista.tsv
#        [--sens 2] [--retardos 1500,2000,2500,3000] [--salida informe.json]
# El manifiesto es un TSV: ruta_al_audio <TAB> texto <TAB> grupo (opcional)
import argparse, ctypes, json, os, re, statistics, subprocess, sys, time, wave
import numpy as np
from censura import Comparador, RAIZ

V = ctypes.c_void_p
CHUNK = 1600  # 100 ms a 16 kHz, igual que el filtro
PRE, POST = 0.08, 0.06


def cargar_vosk(ruta):
    lib = ctypes.CDLL(ruta)
    lib.vosk_model_new.restype = V; lib.vosk_model_new.argtypes = [ctypes.c_char_p]
    lib.vosk_recognizer_new.restype = V; lib.vosk_recognizer_new.argtypes = [V, ctypes.c_float]
    lib.vosk_recognizer_set_words.argtypes = [V, ctypes.c_int]
    lib.vosk_recognizer_set_partial_words.argtypes = [V, ctypes.c_int]
    lib.vosk_recognizer_accept_waveform_s.argtypes = [V, ctypes.POINTER(ctypes.c_short), ctypes.c_int]
    lib.vosk_recognizer_free.argtypes = [V]
    for f in ["vosk_recognizer_result", "vosk_recognizer_final_result", "vosk_recognizer_partial_result"]:
        getattr(lib, f).restype = ctypes.c_char_p; getattr(lib, f).argtypes = [V]
    lib.vosk_set_log_level(-1)
    return lib


def leer_audio(ruta):
    """Cualquier formato -> int16 mono 16 kHz (con ffmpeg)."""
    out = subprocess.run(["ffmpeg", "-v", "error", "-i", ruta, "-ac", "1", "-ar", "16000",
                          "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(out, dtype=np.int16)


def detectar(lib, modelo, comp, audio, sens):
    """Simula el hilo del filtro. Devuelve detecciones con el momento (s de
    audio) en que el filtro ya sabria que hay que tapar, contando el tiempo
    de calculo como si fuera en directo."""
    rec = lib.vosk_recognizer_new(modelo, 16000.0)
    lib.vosk_recognizer_set_words(rec, 1)
    lib.vosk_recognizer_set_partial_words(rec, 1)
    dets = {}  # (entrada, inicio redondeado) -> datos
    reloj = 0.0  # cuando termina de procesar el trozo actual (s de directo)
    cpu = 0.0
    n = len(audio)
    pad = np.zeros(16000 * 2, dtype=np.int16)  # 2 s de silencio al final
    datos = np.concatenate([audio, pad])

    def anotar(js, final, ahora):
        o = json.loads(js)
        arr = o.get("result" if final else "partial_result", [])
        pal = [(w["word"], w["start"], w["end"]) for w in arr if w.get("word")]
        for a, b, ent in comp.buscar(pal, sens if final else 1):
            s, e = pal[a][1], pal[b][2]
            k = (ent, round(s, 1))
            d = dets.get(k)
            if d is None:
                # puede ser la misma palabra con inicio algo distinto
                for (ke, ks), dd in dets.items():
                    if ke == ent and abs(ks - s) < 0.35:
                        d = dd; break
            if d is None:
                dets[k] = {"entrada": ent, "inicio": s, "fin": e, "aviso": ahora, "final": final}
            else:
                d["final"] = d["final"] or final
                d["inicio"], d["fin"] = s, e

    for i in range(0, len(datos), CHUNK):
        trozo = datos[i:i + CHUNK]
        llegada = (i + len(trozo)) / 16000.0
        t0 = time.perf_counter()
        ptr = trozo.ctypes.data_as(ctypes.POINTER(ctypes.c_short))
        if lib.vosk_recognizer_accept_waveform_s(rec, ptr, len(trozo)) == 1:
            js, fin = lib.vosk_recognizer_result(rec), True
        else:
            js, fin = lib.vosk_recognizer_partial_result(rec), False
        dt = time.perf_counter() - t0
        cpu += dt
        reloj = max(reloj, llegada) + dt
        anotar(js, fin, reloj)
    anotar(lib.vosk_recognizer_final_result(rec), True, reloj)
    lib.vosk_recognizer_free(rec)
    return [d for d in dets.values() if d["final"]], cpu, n / 16000.0


def esperadas(comp, texto):
    pal = [(w, 0.0, 0.0) for w in re.findall(r"[\wáéíóúüñÁÉÍÓÚÜÑ]+", texto.lower())]
    return [ent for _a, _b, ent in comp.buscar(pal, 1)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vosk", required=True)
    ap.add_argument("--modelo", required=True)
    ap.add_argument("--manifiesto", required=True)
    ap.add_argument("--lista", default=os.path.join(RAIZ, "data", "palabras.txt"))
    ap.add_argument("--blanca", default=os.path.join(RAIZ, "data", "palabras_seguras.txt"))
    ap.add_argument("--sens", type=int, default=2)
    ap.add_argument("--retardos", default="1500,2000,2500,3000")
    ap.add_argument("--salida")
    ap.add_argument("--max", type=int, default=0)
    a = ap.parse_args()

    tmp = os.environ.get("TMPDIR", "/tmp")
    comp = Comparador(a.lista, a.blanca, tmp)
    lib = cargar_vosk(a.vosk)
    modelo = lib.vosk_model_new(a.modelo.encode())
    retardos = [int(x) for x in a.retardos.split(",")]

    filas = [l.rstrip("\n").split("\t") for l in open(a.manifiesto, encoding="utf-8") if l.strip()]
    if a.max:
        filas = filas[:a.max]
    base = os.path.dirname(os.path.abspath(a.manifiesto))
    grupos = {}
    total_cpu = total_audio = 0.0
    for n, f in enumerate(filas):
        ruta, texto = f[0], f[1]
        grupo = f[2] if len(f) > 2 else "general"
        if not os.path.isabs(ruta):
            ruta = os.path.join(base, ruta)
        audio = leer_audio(ruta)
        dets, cpu, dur = detectar(lib, modelo, comp, audio, a.sens)
        total_cpu += cpu; total_audio += dur
        esp = esperadas(comp, texto)
        g = grupos.setdefault(grupo, {"clips": 0, "segundos": 0.0, "esperadas": 0, "tapadas": 0,
                                      "sin_motivo": 0, "a_tiempo": {r: 0 for r in retardos},
                                      "reaccion": []})
        g["clips"] += 1; g["segundos"] += dur; g["esperadas"] += len(esp)
        pend = list(esp)
        for d in sorted(dets, key=lambda d: d["inicio"]):
            if d["entrada"] in pend:
                pend.remove(d["entrada"])
                g["tapadas"] += 1
                g["reaccion"].append(d["aviso"] - d["fin"])
                for r in retardos:
                    # a tiempo si el aviso llega antes de que salga el comienzo
                    if d["aviso"] + 0.02 <= d["inicio"] - PRE + r / 1000.0:
                        g["a_tiempo"][r] += 1
            else:
                g["sin_motivo"] += 1
        if (n + 1) % 25 == 0:
            print(f"  {n + 1}/{len(filas)} audios", file=sys.stderr)

    informe = {"sensibilidad": a.sens, "cpu_por_segundo_de_audio": total_cpu / max(total_audio, 1e-9),
               "grupos": {}}
    print(f"\nSensibilidad {a.sens}. CPU: {100 * informe['cpu_por_segundo_de_audio']:.1f} % de un nucleo")
    cab = "grupo".ljust(22) + " clips  esperadas  tapadas  " + "  ".join(f"a tiempo {r}" for r in retardos) + "  sin motivo/h  reaccion p50/p90"
    print(cab)
    for nombre, g in sorted(grupos.items()):
        e = max(g["esperadas"], 1)
        rx = sorted(g["reaccion"])
        p50 = statistics.median(rx) if rx else float("nan")
        p90 = rx[int(0.9 * (len(rx) - 1))] if rx else float("nan")
        fph = g["sin_motivo"] / max(g["segundos"] / 3600, 1e-9)
        res = {"clips": g["clips"], "horas": g["segundos"] / 3600, "esperadas": g["esperadas"],
               "tapadas_pct": 100 * g["tapadas"] / e,
               "a_tiempo_pct": {r: 100 * v / e for r, v in g["a_tiempo"].items()},
               "sin_motivo": g["sin_motivo"], "sin_motivo_por_hora": fph,
               "reaccion_p50": p50, "reaccion_p90": p90}
        informe["grupos"][nombre] = res
        print(nombre.ljust(22) + f" {g['clips']:5d}  {g['esperadas']:9d}  {res['tapadas_pct']:6.1f}%  " +
              "  ".join(f"{res['a_tiempo_pct'][r]:10.1f}%" for r in retardos) +
              f"  {fph:12.1f}  {p50:5.2f}/{p90:5.2f} s")
    if a.salida:
        json.dump(informe, open(a.salida, "w"), indent=1, ensure_ascii=False)


if __name__ == "__main__":
    main()
