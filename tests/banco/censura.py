# Censortron by DarthPoti - acceso al comparador (src/matcher.c) desde Python
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes, os, subprocess

KEY_LEN = 64
AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.dirname(os.path.dirname(AQUI))


class Word(ctypes.Structure):
    _fields_ = [("key", ctypes.c_char * KEY_LEN), ("start", ctypes.c_double), ("end", ctypes.c_double)]


class Entry(ctypes.Structure):
    _fields_ = [("nwords", ctypes.c_int), ("wildcard", ctypes.c_bool),
                ("keys", (ctypes.c_char * KEY_LEN) * 6), ("original", ctypes.c_char * 512)]


class Lista(ctypes.Structure):
    _fields_ = [("entries", ctypes.c_void_p), ("count", ctypes.c_size_t), ("cap", ctypes.c_size_t)]


CB = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_size_t, ctypes.c_size_t, ctypes.POINTER(Entry))


def _lib(destino):
    so = os.path.join(destino, "libcensura.so")
    src = os.path.join(RAIZ, "src", "matcher.c")
    if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(src):
        subprocess.check_call(["gcc", "-O2", "-shared", "-fPIC", "-o", so, src, "-lm"])
    lib = ctypes.CDLL(so)
    lib.censura_phonetic_key.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t]
    lib.censura_list_load.argtypes = [ctypes.POINTER(Lista), ctypes.c_char_p]
    lib.censura_list_load.restype = ctypes.c_bool
    lib.censura_list_init.argtypes = [ctypes.POINTER(Lista)]
    lib.censura_distance.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
    lib.censura_distance.restype = ctypes.c_int
    lib.censura_find.argtypes = [ctypes.POINTER(Lista), ctypes.POINTER(Lista), ctypes.POINTER(Word),
                                 ctypes.c_size_t, ctypes.c_int, CB, ctypes.c_void_p]
    return lib


class Comparador:
    def __init__(self, lista, blanca, tmp):
        self.lib = _lib(tmp)
        self.lista, self.blanca = Lista(), Lista()
        self.lib.censura_list_init(ctypes.byref(self.lista))
        self.lib.censura_list_init(ctypes.byref(self.blanca))
        assert self.lib.censura_list_load(ctypes.byref(self.lista), lista.encode())
        self.lib.censura_list_load(ctypes.byref(self.blanca), blanca.encode())

    def clave(self, palabra):
        b = ctypes.create_string_buffer(KEY_LEN)
        self.lib.censura_phonetic_key(palabra.encode(), b, KEY_LEN)
        return b.value

    def parecidas(self, a, b):
        """True si dos entradas tapan lo mismo: alguna palabra de una suena casi
        igual que alguna de la otra ("imbecil"/"imbeciles", "puta"/"hijo de puta")."""
        if a == b:
            return True
        ka = [self.clave(w) for w in a.split()]
        kb = [self.clave(w) for w in b.split()]
        return any(self.lib.censura_distance(x, y, 2) <= 2 for x in ka for y in kb if len(x) > 2 and len(y) > 2)

    def buscar(self, palabras, sens):
        """palabras: [(texto, inicio, fin)]. Devuelve [(primera, ultima, entrada)]."""
        arr = (Word * max(1, len(palabras)))()
        for i, (t, s, e) in enumerate(palabras):
            arr[i].key = self.clave(t)
            arr[i].start, arr[i].end = s, e
        out = []

        def cb(_p, a, b, ent):
            out.append((a, b, ent.contents.original.decode("utf-8", "replace")))
        self.lib.censura_find(ctypes.byref(self.lista), ctypes.byref(self.blanca), arr,
                              len(palabras), sens, CB(cb), None)
        return out
