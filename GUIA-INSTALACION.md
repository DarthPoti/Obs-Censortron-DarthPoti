# Guía de instalación de Censortron by DarthPoti

Autor: DarthPoti · Versión 1.0.0

## 1. Instalar

1. Cierra OBS Studio.
2. Descarga `Censortron-X.Y.Z-windows-x64-instalador.exe` de la página de Releases y ábrelo.
3. Si Windows muestra «Windows protegió su PC», pulsa **Más información → Ejecutar de todas formas** (el instalador aún no tiene firma digital).
4. Comprueba que la carpeta es la de OBS (normalmente `C:\Program Files\obs-studio`) y pulsa Instalar.

> Instalación manual: descomprime el `.zip` y copia sus carpetas `obs-plugins` y `data` dentro de la carpeta de OBS.

> Si compilaste tú el plugin sin modelo: descarga `vosk-model-small-es-0.42.zip` de https://alphacephei.com/vosk/models, descomprímelo y renombra la carpeta a `modelo-es` dentro de `C:\Program Files\obs-studio\data\obs-plugins\censortron\`.

## 2. Censurar el micrófono

1. En OBS, clic derecho en tu micrófono (Mezclador de audio) → **Filtros**.
2. **+** → **Censortron by DarthPoti**.
3. Ajustes recomendados: Retardo 1.500 ms, Sensibilidad Media, Sonido de censura «Pitido clásico».
4. Repite en cada fuente que quieras limpiar (Discord, juego…). Cada una puede tener su propio sonido.

## 3. Sincronizar el vídeo (importante)

El audio filtrado sale 1,5 s más tarde. Para que la imagen no vaya adelantada, **retrasa lo mismo las fuentes de vídeo**:

1. Clic derecho en la **cámara** → Filtros → **+** → **Censortron: retardo de vídeo by DarthPoti**.
2. Pon el **mismo retardo** que en el filtro de audio (1.500 ms).
3. Haz lo mismo con la **captura de juego** si la usas.
4. Si filtras el audio del juego o del escritorio, su vídeo también debe llevar el retardo.

Modos de memoria (para 1,5 s):

| Modo | Juego 1080p 60 fps | Cámara 720p 30 fps |
| --- | --- | --- |
| Calidad (conserva transparencias) | 746 MB de gráfica | 166 MB |
| Equilibrado (recomendado) | 280 MB de gráfica | 62 MB |
| Ahorro de gráfica | 0 MB de gráfica, 280 MB de RAM | 0 MB, 62 MB de RAM |

Si usas croma o máscaras en la cámara, coloca el retardo **antes** de esos filtros, o usa el modo Calidad.

## 4. Tu lista de palabras

- Las listas están en `%APPDATA%\obs-studio\plugin_config\censortron\`: `palabras.txt` y `palabras_seguras.txt` (lista blanca).
- Una palabra o frase por línea. `#` al principio = comentario. `*` al final = comodín (`jod*`).
- Al guardar el archivo, Censortron lo recarga solo en unos segundos (o pulsa «Recargar listas»).
- Las actualizaciones del plugin **no tocan** tus listas.

## 5. Atajos de teclado

Ajustes → Atajos: busca «Censortron: activar censura» y «Censortron: pausar censura» (aparecen por cada fuente con el filtro).

## 6. Actualizaciones

- Al abrir OBS, Censortron comprueba si hay versión nueva. Si la hay, te avisa y puedes **instalarla desde ahí**: descarga el instalador, comprueba su huella SHA-256 y lo abre. El instalador te pedirá cerrar OBS.
- También: **Herramientas → Censortron: buscar actualizaciones**.
- Para desactivar el aviso al iniciar: Herramientas → Censortron: activar/desactivar aviso.

## 7. Problemas frecuentes

- **No censura nada:** mira Ayuda → Archivos de registro y busca `[Censortron]`. Si dice que no encuentra el modelo, revisa el paso 1.
- **Se escapan palabras:** sube el retardo o la sensibilidad, y revisa que la palabra esté en la lista.
- **Pita palabras normales:** añádelas a `palabras_seguras.txt` o baja la sensibilidad.
- **La imagen va desfasada:** el retardo de vídeo debe ser igual que el de audio.

## Desinstalar

Configuración de Windows → Aplicaciones → «Censortron by DarthPoti» → Desinstalar.
