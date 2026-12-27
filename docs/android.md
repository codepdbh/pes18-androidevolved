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
- **`shaderClipDistance`.** Sin ella, el plano de recorte del juego no recorta.

## Probar desde el PC

Una compilación `debug` acepta ajustes desde fuera:

```bash
adb shell am start -n com.pes18.androidevolved/.GameActivity --esa args "--renut_resolution=480p,--banjo_show_fps=true"
```

Los registros quedan en `Android/data/com.pes18.androidevolved/files/logs`.
