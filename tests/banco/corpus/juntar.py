# Censortron by DarthPoti - banco de pruebas
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import json, sys, statistics, math
out, parts = sys.argv[1], sys.argv[2:]
G = {}; cpu = []; meta = None
for p in parts:
    d = json.load(open(p)); meta = d; cpu.append(d["cpu_por_segundo_de_audio"])
    for n, g in d["grupos"].items():
        t = G.setdefault(n, {"clips": 0, "esperadas": 0, "sin_motivo": 0, "segundos": 0, "tapadas": 0, "a_tiempo": {}, "reaccion": []})
        t["clips"] += g["clips"]; t["esperadas"] += g["esperadas"]; t["sin_motivo"] += g["sin_motivo"]
        b = g["bruto"]; t["segundos"] += b["segundos"]; t["tapadas"] += b["tapadas"]; t["reaccion"] += b["reaccion"]
        for r, v in b["a_tiempo"].items(): t["a_tiempo"][r] = t["a_tiempo"].get(r, 0) + v
res = {"modo": meta["modo"], "sensibilidad": meta["sensibilidad"], "cpu": sum(cpu) / len(cpu), "grupos": {}}
print(f"modo {meta['modo']} sens {meta['sensibilidad']} CPU {100*res['cpu']:.1f}%")
for n in sorted(G):
    t = G[n]; e = max(t["esperadas"], 1); rx = sorted(t["reaccion"])
    p50 = statistics.median(rx) if rx else float("nan"); p90 = rx[min(len(rx)-1, math.ceil(0.9*len(rx))-1)] if rx else float("nan")
    r = {"clips": t["clips"], "horas": t["segundos"]/3600, "esperadas": t["esperadas"], "tapadas_pct": 100*t["tapadas"]/e,
         "a_tiempo_pct": {k: 100*v/e for k, v in t["a_tiempo"].items()}, "sin_motivo": t["sin_motivo"],
         "sin_motivo_por_hora": t["sin_motivo"]/max(t["segundos"]/3600, 1e-9), "reaccion_p50": p50, "reaccion_p90": p90}
    res["grupos"][n] = r
    print(f"{n:34s} {t['clips']:4d} esp {t['esperadas']:4d} tap {r['tapadas_pct']:5.1f}% " + " ".join(f"{k}:{v:5.1f}%" for k, v in r["a_tiempo_pct"].items()) + f" fp/h {r['sin_motivo_por_hora']:6.1f} rx {p50:.2f}/{p90:.2f}")
res["bruto"] = G
json.dump(res, open(out, "w"), indent=1, ensure_ascii=False)
