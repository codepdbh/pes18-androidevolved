<div align="center">

# PES 2018 Android Evolved

**Pro Evolution Soccer 2018 (Xbox 360), nativo en Android ARM64**

Código recompilado · Vulkan · botones táctiles · mods · siempre en horizontal

</div>

> Port no oficial hecho por aficionados, sin relación con Konami ni Microsoft y sin ánimo de lucro.
> **No incluye el juego**: necesitas tu propia copia de la versión de Xbox 360. Es gratis y no se vende.

Lleva a Android la recompilación estática de [PES18-NX](https://github.com/JohnJames29/PES18-NX), el port de Switch de
JohnJames29. No emula una Xbox 360: el código del juego está traducido a C++ y compilado para el teléfono, y los gráficos
van por Vulkan.

## Qué trae

- **Lanzador** en español: comprueba los archivos, eliges las opciones y juegas.
- **Carpeta del juego y carpeta de mods a tu elección**, en la memoria interna o en la tarjeta SD.
- **Mods**: cada carpeta de archivos `.cpk` es un mod que se activa o se desactiva desde el lanzador. Los archivos del
  juego no se tocan.
- **Detección automática**: reconoce la GPU y elige el driver y la resolución. Si un driver no sirve o el juego se cierra al
  arrancar, pasa al otro.
- **Drivers de GPU**: en Adreno trae Turnip (Mesa) y admite otros en `.zip`; el lanzador prueba cada driver aparte antes
  de usarlo.
- **Reportar un problema**: junta las líneas de error, los datos del teléfono y los del driver, y abre una incidencia de
  GitHub ya escrita o comparte el informe como archivo. No se envía nada sin que tú lo mandes.
- **Botones táctiles** que se pueden mover y cambiar de tamaño, y mandos Bluetooth o USB.
- **Resolución** interna de 360p a 1080p, 60 o 30 imágenes por segundo, suavizado, e imagen 16:9 o a pantalla completa.
- **Velocidad correcta en teléfonos lentos**: si la GPU no llega a 60 imágenes por segundo, se dibujan menos, pero el
  partido no va a cámara lenta.

## Qué necesitas

| | |
|---|---|
| Android | 9 o posterior, ARM64 |
| GPU | Vulkan 1.1 o posterior con `VK_EXT_descriptor_indexing`; el lanzador lo comprueba. Adreno 6xx/7xx, con Turnip o el driver del sistema; Mali, Immortalis, Xclipse y PowerVR, con el del sistema |
| Memoria | 4 GB de RAM o más y unos 7 GB libres |
| Juego | Pro Evolution Soccer 2018, Xbox 360, Europa, sin actualización (Title ID `4A3007D3`) |
| `default.xex` | SHA-256 `18d1e93ee219bd590b2558b6004b05785a36e3bcb01219ef0bccb4bab3552c5d` |

Las GPU sin texturas BC (casi todas menos Adreno con Turnip) las descomprimen en la CPU y usan más memoria. Qué se ha
probado de verdad y en qué teléfono está en [Estado](#estado).

## Instalar y jugar

1. Copia la carpeta extraída del juego a `Almacenamiento interno/pes18/`. `default.xex` tiene que quedar dentro.
2. Si tienes mods, copia cada uno en su carpeta: `pes18/mods/<nombre del mod>/*.cpk`.
3. Instala la app y dale el permiso de acceso a los archivos que pide.
4. El lanzador marca lo que encuentra. Si está en otro sitio, tócalo en **Carpeta del juego** o **Mods**.
5. Toca **JUGAR**. La primera vez puede faltar algún detalle un instante mientras prepara los gráficos; se guardan para las siguientes.

```text
Almacenamiento interno/pes18/
├── default.xex
├── ...                 (el resto del juego)
└── mods/
    └── Español LATAM/
        └── *.cpk
```

Un mod de idioma cambia los textos de uno de los idiomas del juego: elígelo en el lanzador (**Idioma**) o dentro del juego,
en Extras, ajustes de sistema, ajustes de idioma.

## Si algo falla

**Reportar un problema**, en el lanzador, prepara el informe. Di qué teléfono es y qué se veía en la pantalla.
Si va lento, baja la resolución a 480p o 360p.

En Adreno, empieza con **Driver → Automático (recomendado)**. Para probar otro driver, toca **Driver → Importar ZIP**
y elige el archivo sin descomprimirlo. Si lo descargaste con [Driver Driver](https://github.com/chosen-man/driver-driver/blob/main/docs/start/es.md),
búscalo en la subcarpeta del creador. Si la imagen empeora, vuelve a **Automático (recomendado)**.

## Estado

Probado en dos teléfonos:

- **Galaxy S25 Ultra** (Snapdragon 8 Elite, Adreno 830), con el driver del teléfono: 60 imágenes por segundo a 720p. Con el
  Turnip incluido la imagen sale rota; el modo automático ya no lo usa en las Adreno 8xx.
- **Redmi Note 8** (Snapdragon 665, Adreno 610, 4 GB de RAM), con Turnip; la tabla es suya.

| Prueba en partido | Resultado |
|---|---|
| 480p (automática) | Velocidad normal; entre 31 y 36 imágenes dibujadas por segundo |
| 360p | 56 imágenes dibujadas por segundo |
| 720p | Velocidad normal; unas 19 imágenes dibujadas por segundo |
| 480p con texturas BC descomprimidas en la CPU | Velocidad normal; unas 31 imágenes por segundo |

Se jugó un partido completo de unos 13 minutos sin cierres, con 1,2 GB de memoria estables y la batería a 32 °C. También
van los menús, el sonido, las repeticiones, el mod de español latino, guardar y cargar los ajustes, salir al inicio
de Android y volver.

**Sin probar todavía**:

- Mali, Immortalis, Xclipse, PowerVR y otras Adreno. Hay código para ellas, pero nadie las ha visto funcionar.
- Un campeonato o una carrera, y las opciones en línea.
- Las resoluciones 540p y 1080p.

En el Redmi Note 8, el driver de fábrica no sirve porque le falta `VK_EXT_descriptor_indexing`: hay que usar Turnip, que es
lo que elige el modo automático. Los saques desde detrás de la portería son la vista más pesada.

## Compilar

En [docs/android.md](docs/android.md). Hace falta tu `default.xex`: ni el juego ni el código que se genera a partir de él
están en este repositorio.

| Carpeta | Contenido |
|---|---|
| [`android/`](android) | La app: lanzador, controles táctiles, drivers |
| [`app/`](app) | El código propio del juego, el dibujado y el proyecto CMake |
| [`sdk/`](sdk) | ReXGlue SDK, con las capas de Switch y de Android |
| [`tools/`](tools) | Generación de código y compilación (`tools/android`) |
| [`docs/`](docs) | Documentación; la de la versión de Switch, en [README-PES18-NX.md](docs/README-PES18-NX.md) |

## Créditos

- [PES18-NX](https://github.com/JohnJames29/PES18-NX), de JohnJames29: el port del que sale este.
- [reNut Ultimate Base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base), de ChanseyIsTheBest, y
  [reNut](https://github.com/masterspike52/reNut), de masterspike52: la base y el dibujado.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), [Xenia](https://xenia.jp),
  [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) y [plume](https://github.com/renderbag/plume).
- [Turnip](https://docs.mesa3d.org/drivers/freedreno.html) (Mesa) y
  [adrenotools](https://github.com/bylaws/libadrenotools): los drivers.
- [SDL](https://libsdl.org): ventana, sonido y mandos.

La lista completa, en [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Licencia

[GPL-3.0](LICENSE); cada componente de terceros conserva la suya. No se extiende al juego ni a sus marcas, que son de sus
dueños.
