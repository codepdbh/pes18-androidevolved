# Compilar la versión de Android

Se compila en Linux o en WSL, salvo el APK, que también se puede hacer en Windows. Necesitas tu copia del juego: el código
recompilado y los shaders se generan a partir de ella, y ninguno de los dos se sube al repositorio.

## Herramientas

- Android NDK r28c y el SDK de Android con la plataforma 35; JDK 17 o posterior (el de Android Studio sirve).
- clang 18 o posterior del PC, CMake, Ninja, `glslangValidator`, `spirv-tools`, `zstd`.
- Python 3 con `xxhash` y `numpy`.
- DXC en `app/thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin`.
- 12 GB de memoria.

## Pasos

```bash
ln -s /ruta/a/pes18 app/assets                  # la carpeta con default.xex
tools/android/codegen.sh                        # app/generated: el juego en C++
tools/android/shader_cache.sh /ruta/a/pes18     # out/shader_cache: sus shaders en SPIR-V
ANDROID_NDK_HOME=~/android-ndk-r28c tools/android/build_native.sh
cd android && ./gradlew assembleDebug
```

`build_native.sh` deja las bibliotecas en `out/android/jniLibs` y Gradle las toma de ahí. Con `LTO=ON` compila con ThinLTO.
Para firmar la versión final, `assembleRelease` lee `PES18_KEYSTORE`, `PES18_KEYSTORE_PASSWORD`, `PES18_KEY_ALIAS` y
`PES18_KEY_PASSWORD` del entorno.

**El APK lleva dentro el juego recompilado**: es para tu teléfono, no para repartirlo.

## Cómo está hecho

| Parte | Dónde |
|---|---|
| Lanzador, carpetas, mods, informes, botones táctiles | `android/app/src/main/java/com/pes18/androidevolved` |
| Puente entre la app y el juego | `app/src/android/android_glue.cpp` |
| Reparto de núcleos | `app/src/android/android_perf.cpp` |
| Ajustes fijos y del jugador | `app/pes18_android_defaults.toml`, `app/pes18_android.toml` |
| Carga del driver de GPU | `sdk/src/ui/vulkan/android_gpu_driver.cpp` |
| Prueba del driver en un proceso aparte | `android/app/src/main/cpp/gpu_probe.cpp` |

El dibujado de Vulkan es el de reNut, con estos cambios para teléfonos:

- **Cuatro grupos de descriptores.** El original usa ocho y casi ninguna GPU de teléfono pasa de cuatro. Se juntan en tres
  (`kPackedSets` en `render/pipeline.h`), y `render/spirv_mobile.h` cambia los números en cada shader al cargarlo.
- **Texturas BC.** Si la GPU no las lee, `plume_bc_decode.h` las descomprime al subirlas. `PLUME_EMULATE_BC=1` lo fuerza.
- **`shaderClipDistance`.** Los shaders de vértices no la escriben: PES nunca activa un plano de recorte.
- **Vulkan 1.1.** `vkGetBufferDeviceAddress` se pide al dispositivo con su nombre `KHR`. El cargador de Android da el del
  núcleo aunque el driver no lo tenga, y llamarlo cierra el juego.
- **Sin `VK_EXT_descriptor_indexing`** no se puede dibujar: el juego lo dice y se cierra. `PES18_ANY_GPU=1` se lo salta.
- **Atributos de vértices.** Cada pipeline lleva solo los que lee su shader (`compactVertexInputs` en `plume_vulkan.cpp`).
  Ahorra trabajo a la GPU y cabe en el límite de 16 de algunas Mali.

## Rendimiento

PES avanza 1/60 de segundo por fotograma (1/30 en repeticiones y escenas), así que un teléfono que no llega a 60 iría a
cámara lenta. Estas piezas lo evitan:

| Pieza | Dónde | Ajuste |
|---|---|---|
| Salto de fotogramas: si va más de 10 ms por detrás, se simula sin dibujar la escena. Lo que se dibuja una sola vez (equipaciones, nombres, retratos) no se salta | `Video::DecideFrameSkip` en `backend/present.cpp`, `SceneTargetsLocked` en `render/draw.cpp` | `pes18_frame_skip` (máximo seguido), `pes18_draw_fps` |
| Espera limitada por pipelines nuevos: pasado el tope, la escena se dibuja sin ese objeto hasta que está listo | `render/pipeline.cpp` | `pes18_pipeline_wait_ms` |
| Lista inicial de pipelines, solo con hashes de shaders y estados de dibujado | `assets/pipeline_list.bin` | |
| La superficie tiene la altura a la que se dibuja y la amplía la pantalla | `useRenderHeight` en `GameActivity.java` | |
| FXAA del juego, opcional | `render/pipeline.cpp` | `pes18_fxaa` |
| Esperas sin gastar CPU | `MaybeYield` en `sdk/src/core/threading_posix.cpp` | |

Para renovar la lista de pipelines, juega un rato y copia `Android/data/com.pes18.androidevolved/files/pipeline_list.bin`
en `android/app/src/main/assets`.

## Probar desde el PC

Una compilación `debug` acepta ajustes desde fuera:

```bash
adb shell am start -n com.pes18.androidevolved/.GameActivity --esa args "--renut_resolution=480p,--banjo_show_fps=true"
```

`env:VARIABLE=valor` dentro de `args` pone una variable de entorno; por ejemplo, `env:PLUME_EMULATE_BC=1`.
`--renut_gpu_profile=10` escribe cada 10 segundos los tiempos de CPU y GPU.

Los registros quedan en `Android/data/com.pes18.androidevolved/files/logs`.
