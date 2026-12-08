<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/censortron-horizontal-fondo-oscuro.svg">
    <img src="assets/censortron-horizontal-fondo-claro.svg" alt="Censortron by DarthPoti" width="560">
  </picture>
</p>


# Censortron by DarthPoti

**Plugin de OBS Studio que censura palabras en directo.** Escucha tu micrófono (y las fuentes de audio que elijas: Discord, juego, navegador…), reconoce lo que se dice **sin internet** y tapa las palabras de tu lista con un pitido, con un audio de tu PC o con silencio, **antes** de que lleguen al directo o a la grabación.

**English:** Censortron is a free OBS Studio plugin that bleeps swear words live, offline, before they reach your stream or recording. Spanish word list (Spain and Latin America), custom beep or funny sounds, Windows, macOS and Linux.

Web: [codepoti.com](https://codepoti.com) · Descarga: [última versión](../../releases/latest)

Autor: **DarthPoti** · Licencia: GPL-3.0-or-later · **Windows 10/11, macOS 11+ (Apple Silicon e Intel) y Linux x86_64** · OBS Studio 30 o superior

## Cómo funciona

1. El filtro **Censortron** retrasa la fuente de audio (1.500 ms por defecto).
2. Mientras tanto, un hilo aparte reconoce la voz con un modelo en español que funciona en tu PC (Vosk, 40 MB, solo procesador).
3. Cada palabra se compara con tu lista **por cómo suena** (b/v, y/ll, c/k/q, h muda, s/z/c) y con tolerancia a pequeños errores.
4. Si está en la lista, ese trozo se sustituye por el sonido de censura justo antes de salir.
5. El filtro **Censortron: retardo de vídeo** retrasa la cámara y el juego lo mismo, para que imagen y sonido vayan a la par.

## Características

- Filtro de audio para cualquier fuente: micrófono, Discord, juego, escritorio. Cada fuente con sus propios ajustes.
- Guía con imágenes dentro de OBS (Atrás / Siguiente), en Herramientas › CodePoti › Censortron (todos los plugins de DarthPoti comparten el submenú CodePoti).
- Lista de palabras censuradas: al final del filtro, un botón guarda un .txt con cada palabra tapada y cuántas veces, para revisar el directo y ajustar la lista blanca.
- Sonido de censura por fuente: **pitido clásico** (tono y volumen ajustables), sonidos graciosos de serie (**cuac de pato** y **pedo**), **audio .wav de tu PC** o silencio. Botón **Escuchar sonido** para oírlo antes (solo en tu equipo).
- Lista de palabras y **lista blanca** en archivos de texto, editables y que se recargan solas, incluso en directo.
- Lista inicial con cientos de palabras y frases (español de España y latinoamericano), incluido «puto» + nacionalidad. Comodín `*` y frases de varias palabras. Al actualizar, las palabras nuevas de serie se añaden a tu lista sin tocar lo que hayas cambiado.
- 3 niveles de sensibilidad.
- Atajos de teclado para activar o pausar la censura.
- Retardo de vídeo con 3 modos de memoria: Calidad, Equilibrado y Ahorro de gráfica (usa la RAM).
- **Actualizaciones desde OBS**: al abrir OBS avisa si hay versión nueva. En Windows la descarga, la verifica con SHA-256 y la instala desde ahí; en Mac y Linux abre la página de descarga.

## Instalación

Descarga la última versión para tu sistema en [Releases](../../releases) y sigue la [guía de instalación](GUIA-INSTALACION.md):

- Windows: `Censortron-X.Y.Z-windows-x64-instalador.exe`
- macOS: `Censortron-X.Y.Z-macos.zip`
- Linux: `Censortron-X.Y.Z-linux-x86_64.tar.gz`

## Compilar desde el código

Windows (desde Linux, con MinGW):

```bash
sudo apt install mingw-w64 nsis zip
# cabeceras de libobs (código de OBS Studio) y libvosk.dll (rueda de Vosk para Windows)
OBS_LIBOBS=/ruta/obs-studio/libobs VOSK_DIR=/ruta/vosk MODEL_DIR=/ruta/vosk-model-small-es-0.42 \
VERSION=1.0.0 scripts/build-windows.sh
```

Linux: `VOSK_DIR=/ruta/vosk scripts/build-linux.sh` (necesita libobs-dev y libcurl-dev).
macOS: `OBS_SRC=/ruta/obs-studio VOSK_DYLIB=/ruta/libvosk.dyld scripts/build-macos.sh`.

Prueba completa con OBS real (Linux): `tests/obs_harness.c` carga el plugin en libobs, mide el retardo y comprueba que censura una frase sintetizada.

Pruebas del núcleo: `gcc -o test tests/test_core.c src/core.c src/matcher.c src/updater.c -lm && ./test`

Las versiones se publican solas: al subir una etiqueta `vX.Y.Z`, GitHub Actions compila, crea el instalador, calcula las huellas y publica la versión, que el actualizador integrado detecta.

## Uso de IA (transparencia)

Censortron se ha desarrollado con ayuda sustancial de un asistente de programación con IA (Claude, de Anthropic). La IA generó, siguiendo mis indicaciones, gran parte del código en C, los scripts de compilación, el instalador, el actualizador, las pruebas automáticas y el banco de pruebas de voz. Yo (DarthPoti) he definido las funciones y el diseño, he probado el plugin en OBS Studio en Windows y macOS y me encargo de mantenerlo y de atender los fallos que se reporten.

*Censortron was developed with substantial help from an AI coding assistant (Anthropic's Claude). Under my direction, AI generated most of the C code, build scripts, installer, updater, automated tests and the speech test bench. I (DarthPoti) defined the features and design, tested it in OBS Studio on Windows and macOS, and maintain it and handle bug reports.*

## Licencia

Copyright © 2026 DarthPoti. Distribuido bajo la licencia GNU GPL versión 3 o posterior (ver [LICENSE](LICENSE)). Los avisos de componentes de terceros que exige su licencia están en [TERCEROS.md](TERCEROS.md).
