# Censortron by DarthPoti - genera las frases "puto + nacionalidad" de data/palabras.txt
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
# Uso: python3 tools/nacionalidades.py  (escribe nacionalidades.txt; pegalo en su seccion)
# gentilicio masculino singular -> (m, f, mp, fp)
G = """español mexicano argentino colombiano chileno peruano venezolano ecuatoriano boliviano paraguayo uruguayo cubano dominicano puertorriqueño
hondureño salvadoreño guatemalteco nicaragüense costarricense panameño estadounidense canadiense brasileño
francés inglés alemán italiano portugués británico escocés irlandés galés holandés belga suizo austriaco sueco noruego danés finlandés
islandés polaco ruso ucraniano rumano búlgaro griego turco checo eslovaco húngaro serbio croata bosnio albanés
marroquí argelino tunecino egipcio libio senegalés nigeriano ghanés etíope keniano sudafricano congoleño camerunés maliense mauritano guineano
árabe saudí iraní iraquí sirio libanés israelí palestino jordano afgano pakistaní indio hindú bangladesí
chino japonés coreano vietnamita tailandés filipino indonesio malayo australiano
catalán vasco gallego andaluz madrileño canario valenciano asturiano extremeño murciano aragonés navarro
latino gringo yanqui guiri gabacho moro sudaca gitano payo negro judío musulmán sudamericano latinoamericano africano asiático europeo
""".split()
def forms(m):
    if m.endswith('o'):
        return m, m[:-1]+'a', m+'s', m[:-1]+'as'
    if m.endswith('í'):
        return m, m, m+'es', m+'es'
    if m.endswith('és'):
        b = m[:-2]+'es'; return m, b+'a', b+'es', b+'as'
    if m.endswith('án'):
        b = m[:-2]+'an'; return m, b+'a', b+'es', b+'as'
    if m.endswith('e') or m.endswith('a'):
        return m, m, m+'s', m+'s'
    if m.endswith('ú'):
        return m, m, m+'es', m+'es'
    # consonante: español, catalán(hecho), andaluz
    if m.endswith('z'):
        return m, m+'a', m[:-1]+'ces', m+'as'
    return m, m+'a', m+'es', m+'as'
out = []
seen = set()
for g in G:
    m, f, mp, fp = forms(g)
    for p in (f'puto {m}', f'puta {f}', f'putos {mp}', f'putas {fp}'):
        if p not in seen:
            seen.add(p); out.append(p)
print(len(G), 'gentilicios,', len(out), 'frases')
open('nacionalidades.txt','w').write('\n'.join(out)+'\n')
