# Historial de versiones

## 1.5.1 - 2026-12-08
- Arreglado (Windows): OBS podía cerrarse de golpe al pulsar «Guardar lista de palabras censuradas» o «Escuchar sonido» con el pitido clásico. El archivo se abría con una función de OBS que no se puede usar desde el plugin en Windows; ahora se abre con la del propio plugin. La compilación de Windows falla si alguien vuelve a usarla.
- Arreglado (Windows): el logo de Censortron no se veía en los ajustes del filtro (salía el icono de archivo roto). La imagen se buscaba con una ruta relativa; ahora se usa la ruta completa.

## 1.5.0 - 2026-12-08
- Nuevo: **lista de palabras censuradas**. Al final de los ajustes del filtro hay un apartado «Palabras censuradas» que dice cuántas se han tapado en la sesión y guarda un .txt con cada palabra tal como se oyó y cuántas veces (si se tapó por parecido, dice a qué entrada de la lista se parece). Al acabar el directo puedes revisarlo y poner en la lista blanca lo que no debía taparse. «Empezar de cero» pone el contador a cero.
- Nuevo: todo lo de Censortron en OBS está en **Herramientas › CodePoti › Censortron** (guía y novedades, buscar actualizaciones, avisar de actualizaciones al abrir OBS), en un submenú que comparten todos los plugins de DarthPoti. El menú Herramientas queda limpio.
- Más estable al cerrar OBS: el plugin se queda en memoria hasta el final, así que un aviso de actualización abierto o un sonido de prueba sonando ya no pueden colgar ni cerrar OBS de golpe; los avisos que lleguen mientras OBS se cierra no se muestran. En Mac y Linux, abrir la página de descarga ya no deja procesos zombi.
- Varias fuentes con Censortron (micrófono, Discord...) comparten un solo modelo de voz en memoria en vez de cargar uno cada una.

## 1.4.0 - 2026-12-07
- Más palabrotas tapadas a tiempo: el detector rápido acepta también palabras que suenan casi igual que una de la lista (hasta la sensibilidad media), en vez de solo las idénticas. Palabras como «imbéciles», «desgraciado» o «estúpido» ya no esperan al final de la frase. En 879 frases reales, a tiempo con 1,5 s pasa del 85,5 % al 86,8 %. Los pitidos sin motivo en habla normal quedan en 2 por hora (antes de la 1.3.0 eran 11,5).
- Banco de pruebas: tapar una palabra con una entrada vecina («imbécil» por «imbéciles») ya cuenta como acierto, no como fallo. Se ha añadido el informe de palabras que llegan tarde (--fallos).

## 1.3.0 - 2026-12-07
- Muchos menos pitidos sin motivo: 41 palabras normales que sonaban parecido a una palabrota pasan a la lista segura (comida/cogida, idioma/idiota, tarda/tarada, casada/cagada, María/marica...). En 1.680 grabaciones de habla normal de 6 acentos, los pitidos sin motivo bajan de 11,5 a 1,1 por hora (acento venezolano: de 32 a 4,6). Las palabrotas se siguen tapando igual (86,6 % en voces reales). Al actualizar se añaden a tu lista segura.
- README con resumen en inglés, enlace a la web codepoti.com y a la última versión.

## 1.2.0 - 2026-12-07
- Nuevo: se tapa **«puto» + nacionalidad u origen** entero: «puto moro», «puta argentina», «putos franceses», «putas chinas»... 123 gentilicios y orígenes (países de América, Europa, África y Asia, comunidades de España y términos como moro, sudaca, gitano o guiri) en masculino, femenino y plural: 492 frases nuevas en su sección de la lista. Antes solo se tapaba «puto» y la nacionalidad se oía.
- Mejorado: cuando varias entradas de la lista coinciden en la misma palabra, gana la frase más larga. Así «me cago en tu madre» o «hijo de puta» se tapan enteras aunque «me cago en» o «puta» también estén en la lista.
- Arreglado (Windows): la guía salía en las ventanas antiguas del sistema en vez de en la ventana nueva con imágenes y botones Atrás y Siguiente. La ventana no se encontraba porque se buscaba con una ruta relativa. Si aun así no carga, el registro de OBS dice por qué.

## 1.1.0 - 2026-12-06
- Menos pitidos sin motivo: el detector rápido ya no hace caso a los trozos de palabra que quedan cortados al principio de cada fragmento ("...culos" de "ridículos"). En las pruebas con muchas voces, los pitidos sin motivo en habla normal bajan un tercio (de 17,3 a 11,7 por hora en 840 grabaciones de 6 acentos).
- Palabras partidas: si el reconocedor parte una palabra en dos ("re" + "pito", "hijo" + "puta"), Censortron las vuelve a juntar antes de comparar. No pita por el trozo y sí tapa la palabra entera cuando está en la lista.
- Lista: 9 variantes nuevas (joer, hueón, gilipolla, hijoeputa, putamadre, cagüen, conchatumare, chingue, hostión). Probadas contra 12.000 palabras comunes sin ningún falso aviso.
- Al actualizar, las palabras nuevas de la lista de serie se añaden a tu lista (al final, bajo «Nuevas en Censortron 1.1.0»). Las que tú hayas borrado o comentado con # no vuelven.
- La descripción de cada release en GitHub lleva siempre la imagen de cabecera de Censortron, solo las novedades de esa versión y cómo instalarla (antes se ponía el historial completo).
- El aviso de actualización dentro de OBS muestra las novedades en texto limpio (sin la imagen ni marcas de formato).

## 1.0.1 - 2026-12-06
- Nuevo: la guía de instalación y uso se abre en una **ventana propia dentro de OBS**, con **imágenes** de cada paso y botones **Atrás**, **Siguiente** y **Cerrar** (también con las flechas del teclado). En español e inglés según el idioma de OBS.
- Se abre sola al instalar y tras cada actualización (empezando por las novedades), y cuando quieras en **Herramientas › Guía de Censortron**.
- Si la ventana no se pudiera cargar, se usan las ventanas del sistema de antes.
- Windows: la ventana de la guía va en `censortron-guia.dll`, compilada con MSVC como el Qt de OBS.

## 1.0.0 - 2026-12-06
Primera versión estable de Censortron by DarthPoti, tras las pruebas de las betas 1 a 4. Incluye todo lo de las betas y además:

- Nuevo: sonidos graciosos de serie para tapar las palabras, **cuac de pato** y **pedo**, además del pitido, el silencio y el audio propio. Se eligen por fuente en «Sonido de censura».
- Nuevo: botón **Escuchar sonido** en el filtro: reproduce el sonido elegido solo en tu equipo (no sale en el directo ni en la grabación).
- Nuevo: guía de instalación y uso en ventanas emergentes la primera vez que se abre OBS tras instalar o actualizar Censortron (Windows, macOS y Linux). Se puede volver a ver en Herramientas › Censortron: guía de instalación y uso.
- Tras una actualización, la guía empieza con las novedades de la versión.
- Mac: la guía y un nuevo LEEME-PRIMERO.txt dentro del zip explican qué hacer si macOS no deja abrir `instalar.command` y ofrece mandarlo a la papelera.

## 0.1.0-beta.4 - 2026-12-06
- Nuevo: **Detector rápido** (activado por defecto). Busca las palabras de la lista en trozos cortos (1,2 s, cada 0,3 s) sin esperar a que acabes la frase: reacciona en unos 0,3 s en vez de 1,3 s.
- Retardo por defecto otra vez a 1.500 ms (audio y vídeo). Probado con 3.739 audios de muchas voces (audiolibros de 68 lectores, acentos de Argentina, Chile, Colombia, Puerto Rico y Venezuela, voces de España y México, con música y ruido): con 1,5 s tapa a tiempo el 88 % de las palabras, más que la beta 3 con 3 s (81 %), y pita sin motivo la mitad.
- Usa más CPU (unas 4 veces más que antes). Si tu equipo va justo, desactívalo y pon 3.000 ms.
- Banco de pruebas con voces reales: tests/banco/ (ver LEEME).

## 0.1.0-beta.3 - 2026-12-06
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
