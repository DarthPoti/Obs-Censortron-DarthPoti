# Historial de versiones

## Sin publicar (0.1.0-beta.3)
- Arreglado: muchas palabras se escapaban y el pitido sonaba justo después de la palabra. El reconocedor tardaba más que el retardo en confirmarlas.
- El modelo de voz confirma las palabras tras pausas más cortas (hasta medio segundo antes).
- Retardo por defecto: 3.000 ms en los filtros de audio y de vídeo (máximo 5.000 ms).

## 0.1.0-beta.2 - 2026-12-05
- Arreglado: el retardo de vídeo mostraba la imagen en negro con fuentes de imagen o de color.
- Logo de Censortron ("Mute Ops") by DarthPoti: en el README, en el instalador de Windows (icono e imágenes del asistente) y en las propiedades de los filtros en OBS.

## 0.1.0-beta.1 - 2026-12-05
Primera beta de Censortron by DarthPoti, para pruebas.

- Filtro de audio con retardo, reconocimiento de voz local (Vosk, español) y comparación fonética.
- Pitido, audio .wav propio o silencio, configurable por fuente.
- Lista de 307 palabras (España y Latinoamérica) y lista blanca, con recarga automática.
- Filtro de retardo de vídeo con modos Calidad, Equilibrado y Ahorro de gráfica.
- Actualizador integrado en OBS (aviso al iniciar, instalación verificada con SHA-256).
- Instalador para Windows y paquetes para macOS (Apple Silicon e Intel) y Linux x86_64.
