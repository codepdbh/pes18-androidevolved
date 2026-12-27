#!/bin/bash
# Compila las bibliotecas nativas de Android (arm64-v8a) en Linux o WSL y las deja en out/android/jniLibs/arm64-v8a.
#
#   ANDROID_NDK_HOME=~/android-ndk-r28c tools/android/build_native.sh
#
# Antes hacen falta (docs/android.md): app/generated (el codigo recompilado de TU default.xex) y
# out/shader_cache/shader_cache.cpp (tools/android/shader_cache.sh).
#   JOBS=8      compilaciones a la vez (por defecto, segun la memoria libre)
#   LTO=ON      ThinLTO: el enlace tarda y ocupa mucho mas; para la version que se publica
#   DEST=...    otra carpeta de salida
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT="$PWD"
NDK="${ANDROID_NDK_HOME:?define ANDROID_NDK_HOME (NDK r28)}"
LTO="${LTO:-OFF}"
BUILD="${BUILD:-out/android/build$([ "$LTO" = ON ] && echo -lto || true)}"
DEST="${DEST:-out/android/jniLibs/arm64-v8a}"
if [ -z "${JOBS:-}" ]; then
  JOBS=$(( $(awk '/MemAvailable/ {print int($2 / 1000000)}' /proc/meminfo) ))
  [ "$JOBS" -lt 2 ] && JOBS=2 || true
  [ "$JOBS" -gt "$(nproc)" ] && JOBS=$(nproc) || true
fi
cmake -S app -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_shared \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DREXSDK_DIR="$ROOT/sdk" -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_USE_VULKAN=ON -DSDL_TEST_LIBRARY=OFF \
  -DBANJO_RENUT_RENDERER=ON -DBANJO_GLSLANG_VALIDATOR="${GLSLANG_VALIDATOR:-$(command -v glslangValidator)}" \
  -DRENUT_ANDROID_LTO="$LTO" ${CMAKE_EXTRA:-}
cmake --build "$BUILD" --target renut -j "$JOBS" -- -k "${KEEP_GOING:-1}"

mkdir -p "$DEST"
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
for lib in main rexruntime SDL3 rex_android_gpu_driver pes18_probe main_hook file_redirect_hook gsl_alloc_hook hook_impl; do
  file="$(find "$BUILD" sdk/out/android-arm64 -name "lib$lib.so" -not -path "*/CMakeFiles/*" | head -1)"
  [ -n "$file" ] || { echo "falta lib$lib.so"; exit 1; }
  "$STRIP" --strip-unneeded -o "$DEST/lib$lib.so" "$file"
done
"$STRIP" --strip-unneeded -o "$DEST/libc++_shared.so" \
  "$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so"
ls -la "$DEST"
