#!/bin/bash
# Genera el codigo del juego (app/generated) a partir de TU default.xex, en Linux o WSL.
#
#   tools/android/codegen.sh
#
# app/assets tiene que ser la carpeta del juego (o un enlace a ella). Tarda alrededor de una hora: el generador va en
# segundos, y los pasos de optimizacion de tools/post_codegen.py, de uno en uno. Usa hasta 6 GB de memoria.
# HOST_CC / HOST_CXX: clang 18 o posterior del PC.
set -euo pipefail
cd "$(dirname "$0")/../.."
[ -f app/assets/default.xex ] || { echo "falta app/assets/default.xex"; exit 1; }
cmake -S sdk -B out/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER="${HOST_CC:-clang}" -DCMAKE_CXX_COMPILER="${HOST_CXX:-clang++}" \
  -DCMAKE_C_FLAGS=-march=x86-64-v2 "-DCMAKE_CXX_FLAGS=-march=x86-64-v2 -D__cpp_concepts=202002L -Wno-builtin-macro-redefined -w" \
  -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_USE_VULKAN=ON -DREXGLUE_OUTPUT_IN_BUILD=ON \
  -DSDL_X11_XTEST=OFF -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_TEST_LIBRARY=OFF
cmake --build out/host --target rexglue
mkdir -p app/generated
export LD_LIBRARY_PATH="$PWD/out/host/out:${LD_LIBRARY_PATH:-}" REXGLUE_DUMP_IMAGE="$PWD/out/renut_image.bin"
(cd app && ../out/host/out/rexglue codegen --ignore-stamp renut_manifest.toml)
python3 tools/post_codegen.py
