#!/usr/bin/env python3
# Censortron by DarthPoti - banco de pruebas del reconocimiento
# Reproduce lo que hace el filtro de audio (Vosk + comparador) sobre muchos
# audios y mide: palabras tapadas, pitidos sin motivo y tiempo de reaccion.
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Uso: banco.py --vosk libvosk.so --modelo carpeta --manifiesto lista.tsv
#        [--sens 2] [--retardos 1500,2000,2500,3000] [--salida informe.json]
#        [--modo actual|ventanas|mixto] [--ventana 1.2] [--salto 0.3] [--conf 0.6]
# El manifiesto es un TSV: ruta_al_audio <TAB> texto <TAB> grupo (opcional)
import argparse, ctypes, json, os, re, statistics, subprocess, sys, time, wave
import numpy as np
from censura import Comparador, RAIZ
import detectores

PRE = 0.08


def leer_audio(ruta):
    """Cualquier formato -> int16 mono 16 kHz (con ffmpeg)."""
    out = subprocess.run(["ffmpeg", "-v", "error", "-i", ruta, "-ac", "1", "-ar", "16000",
                          "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(out, dtype=np.int16)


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
    ap.add_argument("--modo", default="actual", choices=["actual", "ventanas", "mixto"])
    ap.add_argument("--ventana", type=float, default=1.2)
    ap.add_argument("--salto", type=float, default=0.3)
    ap.add_argument("--conf", type=float, default=0.6)
    ap.add_argument("--repeticiones", type=int, default=1)
    ap.add_argument("--sens-ventanas", type=int, default=1)
    ap.add_argument("--corte-inicio", action="store_const", const=1, default=0, help="ventanas: ignorar palabras cortadas al principio")
    ap.add_argument("--corte-listo", dest="corte_inicio", action="store_const", const=2,
                    help="ventanas: ignorar la palabra del principio solo si la ventana anterior oyo ahi otra entera")
    ap.add_argument("--unir", action="store_true", help="unir palabras partidas (hijo+puta, re+pito)")
    ap.add_argument("--frecuentes", help="lista de frecuencias (palabra cuenta por linea)")
    ap.add_argument("--n-frecuentes", type=int, default=0)
    ap.add_argument("--sin-gramatica", action="store_true", help="ventanas con el modelo completo")
    ap.add_argument("--fallos", help="TSV con cada palabra no tapada a tiempo y cada pitido sin motivo")
    ap.add_argument("--agrupar", type=int, default=0,
                    help="usar solo las N primeras partes del grupo (separadas por -)")
    a = ap.parse_args()

    tmp = os.environ.get("TMPDIR", "/tmp")
    comp = Comparador(a.lista, a.blanca, tmp)
    lib = detectores.cargar_vosk(a.vosk)
    modelo = lib.vosk_model_new(a.modelo.encode())
    grm = None
    if a.modo != "actual" and not a.sin_gramatica:
        grm = detectores.gramatica(lib, modelo, a.lista, a.blanca, a.frecuentes, a.n_frecuentes)
    retardos = [int(x) for x in a.retardos.split(",")]

    filas = [l.rstrip("\n").split("\t") for l in open(a.manifiesto, encoding="utf-8") if l.strip()]
    if a.max:
        filas = filas[:a.max]
    base = os.path.dirname(os.path.abspath(a.manifiesto))
    grupos = {}
    total_cpu = total_audio = 0.0
    fallos = open(a.fallos, "w", encoding="utf-8") if a.fallos else None
    for n, f in enumerate(filas):
        ruta, texto = f[0], f[1]
        grupo = f[2] if len(f) > 2 else "general"
        if a.agrupar:
            grupo = "-".join(grupo.split("-")[:a.agrupar])
        if not os.path.isabs(ruta):
            ruta = os.path.join(base, ruta)
        audio = leer_audio(ruta)
        dets, cpu, dur = detectores.detectar(lib, modelo, comp, audio, a.sens, a.modo, grm,
                                             a.ventana, a.salto, a.conf, a.repeticiones,
                                             a.sens_ventanas, a.corte_inicio, a.unir)
        total_cpu += cpu; total_audio += dur
        esp = esperadas(comp, texto)
        g = grupos.setdefault(grupo, {"clips": 0, "segundos": 0.0, "esperadas": 0, "tapadas": 0,
                                      "sin_motivo": 0, "a_tiempo": {r: 0 for r in retardos},
                                      "reaccion": []})
        g["clips"] += 1; g["segundos"] += dur; g["esperadas"] += len(esp)
        pend = list(esp)
        for d in sorted(dets, key=lambda d: d["inicio"]):
            igual = next((e for e in pend if e == d["entrada"]), None) or \
                next((e for e in pend if comp.parecidas(e, d["entrada"])), None)
            if igual is not None:
                pend.remove(igual)
                g["tapadas"] += 1
                g["reaccion"].append(d["aviso"] - d["fin"])
                for r in retardos:
                    # a tiempo si el aviso llega antes de que salga el comienzo
                    if d["aviso"] + 0.02 <= d["inicio"] - PRE + r / 1000.0:
                        g["a_tiempo"][r] += 1
                if fallos and d["aviso"] + 0.02 > d["inicio"] - PRE + 1.5:
                    tarde = d["aviso"] + 0.02 - (d["inicio"] - PRE + 1.5)
                    fallos.write(f"tarde\t{d['entrada']}\t{grupo}\t{ruta}\t{tarde:.2f}s tarde, "
                                 f"dura {d['fin'] - d['inicio']:.2f}s, por {d['origen']}\t{texto}\n")
            else:
                g["sin_motivo"] += 1
                if fallos:
                    fallos.write(f"sobra\t{d['entrada']}\t{grupo}\t{ruta}\t{texto}\n")
        if fallos:
            for e in pend:
                fallos.write(f"falta\t{e}\t{grupo}\t{ruta}\t{texto}\n")
        if (n + 1) % 25 == 0:
            print(f"  {n + 1}/{len(filas)} audios", file=sys.stderr)

    informe = {"modo": a.modo, "sensibilidad": a.sens, "cpu_por_segundo_de_audio": total_cpu / max(total_audio, 1e-9),
               "grupos": {}}
    print(f"\nModo {a.modo}. Sensibilidad {a.sens}. CPU: {100 * informe['cpu_por_segundo_de_audio']:.1f} % de un nucleo")
    cab = "grupo".ljust(22) + " clips  esperadas  tapadas  " + "  ".join(f"a tiempo {r}" for r in retardos) + "  sin motivo/h  reaccion p50/p90"
    print(cab)
    for nombre, g in sorted(grupos.items()):
        e = max(g["esperadas"], 1)
        rx = sorted(g["reaccion"])
        p50 = statistics.median(rx) if rx else float("nan")
        p90 = rx[min(len(rx) - 1, int(np.ceil(0.9 * len(rx))) - 1)] if rx else float("nan")
        fph = g["sin_motivo"] / max(g["segundos"] / 3600, 1e-9)
        res = {"clips": g["clips"], "horas": g["segundos"] / 3600, "esperadas": g["esperadas"],
               "tapadas_pct": 100 * g["tapadas"] / e,
               "a_tiempo_pct": {r: 100 * v / e for r, v in g["a_tiempo"].items()},
               "sin_motivo": g["sin_motivo"], "sin_motivo_por_hora": fph,
               "reaccion_p50": p50, "reaccion_p90": p90,
               "bruto": {"segundos": g["segundos"], "tapadas": g["tapadas"],
                         "a_tiempo": g["a_tiempo"], "reaccion": g["reaccion"]}}
        informe["grupos"][nombre] = res
        print(nombre.ljust(22) + f" {g['clips']:5d}  {g['esperadas']:9d}  {res['tapadas_pct']:6.1f}%  " +
              "  ".join(f"{res['a_tiempo_pct'][r]:10.1f}%" for r in retardos) +
              f"  {fph:12.1f}  {p50:5.2f}/{p90:5.2f} s")
    if a.salida:
        json.dump(informe, open(a.salida, "w"), indent=1, ensure_ascii=False)


if __name__ == "__main__":
    main()
