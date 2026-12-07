# Censortron by DarthPoti - detectores que compara el banco de pruebas
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
#
#  actual     : lo que hace el filtro (beta 3): reconocedor completo, tapa con
#               los parciales (coincidencia exacta) y con los finales.
#  ventanas   : detector rapido. Cada SALTO ms vuelve a reconocer solo el
#               ultimo trozo de VENTANA ms con un reconocedor que solo conoce
#               las palabras de la lista (y las de la lista segura) + [unk].
#               No espera a que acabe la frase.
#  mixto      : actual + ventanas a la vez (tapa si cualquiera de los dos avisa).
import ctypes, json, time  # thread_time: tiempo de CPU real aunque haya otros procesos
import numpy as np

V = ctypes.c_void_p
CHUNK = 1600  # 100 ms a 16 kHz, igual que el filtro


def cargar_vosk(ruta):
    lib = ctypes.CDLL(ruta)
    lib.vosk_model_new.restype = V; lib.vosk_model_new.argtypes = [ctypes.c_char_p]
    lib.vosk_model_find_word.argtypes = [V, ctypes.c_char_p]
    lib.vosk_recognizer_new.restype = V; lib.vosk_recognizer_new.argtypes = [V, ctypes.c_float]
    lib.vosk_recognizer_new_grm.restype = V
    lib.vosk_recognizer_new_grm.argtypes = [V, ctypes.c_float, ctypes.c_char_p]
    lib.vosk_recognizer_set_words.argtypes = [V, ctypes.c_int]
    lib.vosk_recognizer_set_partial_words.argtypes = [V, ctypes.c_int]
    lib.vosk_recognizer_accept_waveform_s.argtypes = [V, ctypes.POINTER(ctypes.c_short), ctypes.c_int]
    lib.vosk_recognizer_reset.argtypes = [V]
    lib.vosk_recognizer_free.argtypes = [V]
    for f in ["vosk_recognizer_result", "vosk_recognizer_final_result", "vosk_recognizer_partial_result"]:
        getattr(lib, f).restype = ctypes.c_char_p; getattr(lib, f).argtypes = [V]
    lib.vosk_set_log_level(-1)
    return lib


def gramatica(lib, modelo, lista, blanca, frecuentes=None, n_frecuentes=0):
    """Frases de la lista y de la lista segura que el modelo conoce, mas las
    n_frecuentes palabras mas habituales del idioma (para que el habla normal
    no se confunda con palabras de la lista)."""
    frases = set()
    if frecuentes and n_frecuentes:
        for l in open(frecuentes, encoding="utf-8"):
            w = l.split()[0].lower() if l.split() else ""
            if w.isalpha() and lib.vosk_model_find_word(modelo, w.encode()) >= 0:
                frases.add(w)
                if len(frases) >= n_frecuentes:
                    break
    for ruta in (lista, blanca):
        for l in open(ruta, encoding="utf-8-sig"):
            l = l.split("#")[0].split("(")[0].strip().lower()
            if not l or "*" in l:
                continue
            if all(lib.vosk_model_find_word(modelo, w.encode()) >= 0 for w in l.split()):
                frases.add(l)
    return sorted(frases) + ["[unk]"]


class Registro:
    """Junta avisos de la misma palabra (misma entrada y casi mismo inicio)."""

    def __init__(self):
        self.dets = []

    def poner(self, ent, s, e, ahora, origen):
        for d in self.dets:
            if d["entrada"] == ent and abs(d["inicio"] - s) < 0.35:
                d["inicio"], d["fin"] = min(d["inicio"], s), max(d["fin"], e)
                return
        self.dets.append({"entrada": ent, "inicio": s, "fin": e, "aviso": ahora, "origen": origen})


def unir_partidas(pal, comp, en_vocab):
    """Une dos palabras seguidas casi pegadas cuando juntas forman una palabra
    de la lista ("hijo"+"puta") o una palabra normal que el modelo conoce
    ("re"+"pito" = "repito", "re"+"coger" = "recoger"), para no pitar por el
    trozo ni dejar escapar la palabra entera."""
    out = []
    i = 0
    while i < len(pal):
        if i + 1 < len(pal) and pal[i + 1][1] - pal[i][2] < 0.06:
            j = pal[i][0] + pal[i + 1][0]
            if comp.buscar([(j, 0, 0)], 1) or (en_vocab(j) and not comp.buscar([(pal[i][0], 0, 0)], 1)):
                out.append((j, pal[i][1], pal[i + 1][2]))
                i += 2
                continue
        out.append(pal[i])
        i += 1
    return out


def _palabras(js, clave, desfase=0.0, conf_min=0.0):
    o = json.loads(js)
    out = []
    for w in o.get(clave, []):
        if w.get("word") and w["word"] != "[unk]" and w.get("conf", 1.0) >= conf_min:
            out.append((w["word"], w["start"] + desfase, w["end"] + desfase))
    return out


def detectar(lib, modelo, comp, audio, sens, modo="actual", grm=None,
             ventana=1.2, salto=0.3, conf=0.6, repeticiones=1, sens_ventanas=1, corte_inicio=False, unir=False):
    """Simula el filtro en directo sobre un audio int16 de 16 kHz. Devuelve
    (detecciones, segundos_de_cpu, segundos_de_audio). 'aviso' es el momento
    (s) en que el filtro ya sabria que tiene que tapar, contando el calculo."""
    reg = Registro()
    pad = np.zeros(16000 * 2, dtype=np.int16)
    datos = np.concatenate([audio, pad])
    cpu = 0.0
    usar_completo = modo in ("actual", "mixto")
    usar_ventanas = modo in ("ventanas", "mixto")
    rec = rg = None
    if usar_completo:
        rec = lib.vosk_recognizer_new(modelo, 16000.0)
        lib.vosk_recognizer_set_words(rec, 1)
        lib.vosk_recognizer_set_partial_words(rec, 1)
    if usar_ventanas:
        if grm:
            rg = lib.vosk_recognizer_new_grm(modelo, 16000.0, json.dumps(grm, ensure_ascii=False).encode())
        else:  # ventanas con el modelo completo
            rg = lib.vosk_recognizer_new(modelo, 16000.0)
        lib.vosk_recognizer_set_words(rg, 1)
    reloj = 0.0
    W, H = int(ventana * 16000), int(salto * 16000)
    sig_ventana = W
    cand = []
    servidas = 0  # vosk no reinicia los tiempos con reset: se descuentan
    previas = []  # palabras de la ventana anterior (corte_inicio == 2)

    en_vocab = lambda w: lib.vosk_model_find_word(modelo, w.encode()) >= 0

    def buscar(pal, s, ahora, origen):
        if unir:
            pal = unir_partidas(pal, comp, en_vocab)
        for a, b, ent in comp.buscar(pal, s):
            reg.poner(ent, pal[a][1], pal[b][2], ahora, origen)

    for i in range(0, len(datos), CHUNK):
        trozo = np.ascontiguousarray(datos[i:i + CHUNK])
        fin_trozo = i + len(trozo)
        llegada = fin_trozo / 16000.0
        if rec is not None:
            t0 = time.thread_time()
            ptr = trozo.ctypes.data_as(ctypes.POINTER(ctypes.c_short))
            if lib.vosk_recognizer_accept_waveform_s(rec, ptr, len(trozo)) == 1:
                js, fin = lib.vosk_recognizer_result(rec), True
            else:
                js, fin = lib.vosk_recognizer_partial_result(rec), False
            dt = time.thread_time() - t0
            cpu += dt
            reloj = max(reloj, llegada) + dt
            # parciales: solo coincidencia exacta, como el filtro
            buscar(_palabras(js, "result" if fin else "partial_result"), sens if fin else 1, reloj, "completo")
        while rg is not None and fin_trozo >= sig_ventana:
            a0 = sig_ventana - W
            seg = np.ascontiguousarray(datos[a0:sig_ventana])
            t0 = time.thread_time()
            lib.vosk_recognizer_reset(rg)
            ptr = seg.ctypes.data_as(ctypes.POINTER(ctypes.c_short))
            lib.vosk_recognizer_accept_waveform_s(rg, ptr, len(seg))
            js = lib.vosk_recognizer_final_result(rg)
            dt = time.thread_time() - t0
            cpu += dt
            reloj = max(reloj, sig_ventana / 16000.0) + dt
            pal = _palabras(js, "result", (a0 - servidas) / 16000.0, conf)
            servidas += len(seg)
            # palabra cortada por el final de la ventana: se espera a la siguiente
            pal = [p for p in pal if p[2] < sig_ventana / 16000.0 - 0.05]
            # palabra cortada por el principio ("...culos" de "ridiculos"): ya la
            # vio entera una ventana anterior
            if corte_inicio == 1 and a0 > 0:
                pal = [p for p in pal if p[1] > a0 / 16000.0 + 0.05]
            elif corte_inicio == 2 and a0 > 0:
                # solo se descarta si la ventana anterior oyo ahi otra palabra
                # entera distinta ("ridiculos" y ahora "culos")
                lim = a0 / 16000.0 + 0.05
                def trozo(p):
                    if p[1] > lim:
                        return False
                    return any(q[0] != p[0] and q[1] < p[2] and q[2] > p[1] for q in previas)
                nuevas = pal
                pal = [p for p in pal if not trozo(p)]
                previas = nuevas
            else:
                previas = pal
            if unir:
                pal = unir_partidas(pal, comp, en_vocab)
            # cuantas ventanas seguidas han oido la misma palabra
            for a, b, ent in comp.buscar(pal, sens_ventanas):
                s0 = pal[a][1]
                k = next((c for c in cand if c[0] == ent and abs(c[1] - s0) < 0.35), None)
                if k is None:
                    k = [ent, s0, 0, sig_ventana]
                    cand.append(k)
                if k[3] != sig_ventana or k[2] == 0:
                    k[2] += 1; k[3] = sig_ventana
                if k[2] >= repeticiones:
                    reg.poner(ent, pal[a][1], pal[b][2], reloj, "ventanas")
            sig_ventana += H
    if rec is not None:
        t0 = time.thread_time()
        js = lib.vosk_recognizer_final_result(rec)
        cpu += time.thread_time() - t0
        buscar(_palabras(js, "result"), sens, reloj, "completo")
        lib.vosk_recognizer_free(rec)
    if rg is not None:
        lib.vosk_recognizer_free(rg)
    return reg.dets, cpu, len(audio) / 16000.0
