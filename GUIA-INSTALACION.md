# Guía de instalación de Censortron by DarthPoti

Autor: DarthPoti · Versión 1.0.1

## 1. Instalar

1. Cierra OBS Studio.
2. Descarga `Censortron-X.Y.Z-windows-x64-instalador.exe` de la página de Releases y ábrelo.
3. Si Windows muestra «Windows protegió su PC», pulsa **Más información → Ejecutar de todas formas** (el instalador aún no tiene firma digital).
4. Comprueba que la carpeta es la de OBS (normalmente `C:\Program Files\obs-studio`) y pulsa Instalar.

> Instalación manual: descomprime el `.zip` y copia sus carpetas `obs-plugins` y `data` dentro de la carpeta de OBS.

> Si compilaste tú el plugin sin modelo: descarga `vosk-model-small-es-0.42.zip` de https://alphacephei.com/vosk/models, descomprímelo y renombra la carpeta a `modelo-es` dentro de `C:\Program Files\obs-studio\data\obs-plugins\censortron\`.

### macOS

1. Cierra OBS. Descarga `Censortron-X.Y.Z-macos.zip` y descomprímelo.
2. Haz doble clic en `instalar.command`.
3. **Si macOS dice que no se puede abrir y ofrece «Trasladar a la papelera»** (pasa porque el plugin aún no está firmado con un certificado de pago de Apple; no es un virus):
   1. Pulsa **Hecho** (no lo mandes a la papelera).
   2. Abre **Ajustes del Sistema › Privacidad y seguridad**, baja hasta el final y pulsa **Abrir igualmente** junto al aviso de `instalar.command`. Pon tu contraseña.
   3. Vuelve a hacer doble clic en `instalar.command` y pulsa **Abrir**.
   - Si no aparece «Abrir igualmente»: abre **Terminal**, escribe `xattr -dr com.apple.quarantine ` (con un espacio al final), arrastra la carpeta descomprimida de Censortron a la ventana, pulsa Intro y vuelve a abrir `instalar.command`.
   - En macOS 14 o anterior también vale: clic derecho en `instalar.command` → **Abrir** → **Abrir**.
4. El plugin queda en `~/Library/Application Support/obs-studio/plugins/censortron.plugin`. Si OBS no lo carga, abre Terminal y ejecuta:
   `xattr -r -d com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/censortron.plugin`

### Linux

1. Cierra OBS. Descarga `Censortron-X.Y.Z-linux-x86_64.tar.gz` y descomprímelo.
2. Ejecuta `./instalar.sh` en esa carpeta. Se instala en `~/.config/obs-studio/plugins/censortron`.
3. Funciona con OBS instalado desde los paquetes de tu distribución o el PPA oficial. La versión Flatpak de OBS no carga plugins externos de esta forma.
4. Para ver los avisos de actualización hace falta `zenity` (viene en la mayoría de escritorios).

## 2. Censurar el micrófono

1. En OBS, clic derecho en tu micrófono (Mezclador de audio) → **Filtros**.
2. **+** → **Censortron by DarthPoti**.
3. Ajustes recomendados: Retardo 1.500 ms con **Detector rápido** activado (viene así), Sensibilidad Media, Sonido de censura «Pitido clásico».
   - Si tu equipo va justo de CPU, desactiva el Detector rápido y sube el retardo a 3.000 ms.
4. Repite en cada fuente que quieras limpiar (Discord, juego…). Cada una puede tener su propio sonido.

> La primera vez que abras OBS tras instalar o actualizar, Censortron te enseña estos pasos en una ventana con imágenes, con botones Atrás y Siguiente. Puedes volver a abrirla en **Herramientas › Guía de Censortron**.

## 3. Sincronizar el vídeo (importante)

El audio filtrado sale 1,5 s más tarde (3 s si desactivas el Detector rápido): es el tiempo que necesita el reconocedor para no dejar escapar palabras. Para que la imagen no vaya adelantada, **retrasa lo mismo las fuentes de vídeo**:

1. Clic derecho en la **cámara** → Filtros → **+** → **Censortron: retardo de vídeo by DarthPoti**.
2. Pon el **mismo retardo** que en el filtro de audio (1.500 ms, o 3.000 ms sin Detector rápido).
3. Haz lo mismo con la **captura de juego** si la usas.
4. Si filtras el audio del juego o del escritorio, su vídeo también debe llevar el retardo.

Modos de memoria (para 1,5 s; con 3 s, el doble):

| Modo | Juego 1080p 60 fps | Cámara 720p 30 fps |
| --- | --- | --- |
| Calidad (conserva transparencias) | 746 MB de gráfica | 166 MB |
| Equilibrado (recomendado) | 280 MB de gráfica | 62 MB |
| Ahorro de gráfica | 0 MB de gráfica, 280 MB de RAM | 0 MB, 62 MB de RAM |

Si usas croma o máscaras en la cámara, coloca el retardo **antes** de esos filtros, o usa el modo Calidad.

## 4. Tu lista de palabras

- Las listas están en la carpeta de configuración de OBS, `plugin_config/censortron/`: `palabras.txt` y `palabras_seguras.txt` (lista blanca).
  - Windows: `%APPDATA%\obs-studio\plugin_config\censortron\`
  - macOS: `~/Library/Application Support/obs-studio/plugin_config/censortron/`
  - Linux: `~/.config/obs-studio/plugin_config/censortron/`
- Una palabra o frase por línea. `#` al principio = comentario. `*` al final = comodín (`jod*`).
- Al guardar el archivo, Censortron lo recarga solo en unos segundos (o pulsa «Recargar listas»).
- Las actualizaciones del plugin **no tocan** tus listas.

## 5. Atajos de teclado

Ajustes → Atajos: busca «Censortron: activar censura» y «Censortron: pausar censura» (aparecen por cada fuente con el filtro).

## 6. Actualizaciones

- Al abrir OBS, Censortron comprueba si hay versión nueva. Si la hay, te avisa.
  - **Windows:** puedes instalarla desde ahí. Descarga el instalador, comprueba su huella SHA-256 y lo abre. El instalador te pedirá cerrar OBS.
  - **macOS y Linux:** abre la página de descarga; instala el nuevo paquete igual que el primero.
- También: **Herramientas → Censortron: buscar actualizaciones**.
- Para desactivar el aviso al iniciar: Herramientas → Censortron: activar/desactivar aviso.

## 7. Problemas frecuentes

- **No censura nada:** mira Ayuda → Archivos de registro y busca `[Censortron]`. Si dice que no encuentra el modelo, revisa el paso 1.
- **Se escapan palabras:** sube el retardo o la sensibilidad, y revisa que la palabra esté en la lista.
- **Pita palabras normales:** añádelas a `palabras_seguras.txt` o baja la sensibilidad.
- **La imagen va desfasada:** el retardo de vídeo debe ser igual que el de audio.

## Desinstalar

Configuración de Windows → Aplicaciones → «Censortron by DarthPoti» → Desinstalar.

## Versiones beta

Las versiones con «beta» en el nombre son de prueba. Si tienes una beta instalada, Censortron te avisará tanto de nuevas betas como de la versión final. Con una versión final instalada solo recibirás versiones finales.
