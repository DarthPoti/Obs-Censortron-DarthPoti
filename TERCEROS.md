# Componentes de terceros

Censortron es obra de DarthPoti. Este archivo recoge solo los avisos que exigen las licencias de los componentes que se distribuyen junto al plugin.

| Componente | Uso | Licencia |
| --- | --- | --- |
| Vosk (libvosk.dll / libvosk.dylib / libvosk.so), Alpha Cephei Inc. | Reconocimiento de voz | Apache License 2.0 |
| Modelo vosk-model-small-es-0.42, Alpha Cephei Inc. | Modelo de voz en español | Apache License 2.0 |
| Runtime de MinGW-w64 / GCC (libgcc_s_seh-1.dll, libstdc++-6.dll, libwinpthread-1.dll) | Bibliotecas que necesita libvosk.dll | GPL-3.0 con excepción de runtime de GCC; MIT/BSD (winpthreads) |
| Cabeceras de libobs (OBS Studio) | Compilación del plugin | GPL-2.0-or-later |
| Qt 6 (The Qt Company); no se distribuye: el plugin usa el Qt que ya trae OBS Studio | Ventana de la guía | LGPL-3.0 |
| data/sonidos/pedo.wav: "Short, definite fart", ycbcr (https://freesound.org/s/249583/), recortado y normalizado | Sonido de censura | CC0 1.0 (dominio público) |
| data/sonidos/cuac.wav: "el pato cuack xddd", descargado de MyInstants; autor y licencia de origen desconocidos | Sonido de censura | Desconocida: si eres el autor y quieres que se retire o se te acredite, abre una incidencia en el repositorio |

Texto de la licencia Apache 2.0: https://www.apache.org/licenses/LICENSE-2.0
