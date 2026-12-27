#!/bin/bash
# La cache de shaders del juego en SPIR-V para Android, en un PC con Linux o WSL.
#
#   tools/android/shader_cache.sh <carpeta con default.xex y los .cpk del juego>
#
# 1. Saca los contenedores de shaders de TU copia del juego (out/renut_shader_dump).
# 2. Compila XenosRecomp y los traduce: out/shader_cache/shader_cache.cpp, que lee app/cmake/banjo_renut_gpu.cmake.
#
# Necesita python3 con xxhash y numpy, cmake, ninja, un compilador de C++20 y DXC en
# app/thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin (bin/x64/dxc-linux y lib/x64). out/ son datos del juego: no se suben.
set -euo pipefail
cd "$(dirname "$0")/../.."
GAME="${1:?carpeta del juego}"
DUMP=out/renut_shader_dump
CACHE=out/shader_cache
XR=app/thirdparty/reblue-XenosRecomp
mkdir -p "$DUMP" "$CACHE"

if [ ! -e "$CACHE/dump.ok" ]; then
  [ -e out/renut_image.bin ] && python3 tools/renut_shader_dump.py --image out/renut_image.bin --out "$DUMP"
  python3 tools/pes18_cpk_shaders.py --game "$GAME" --out "$DUMP"
  python3 tools/pes18_crilayla_shaders.py --game "$GAME" --out "$DUMP"
  python3 tools/pes18_wesys_shaders.py --game "$GAME" --out "$DUMP" --packed
  touch "$CACHE/dump.ok"
fi
echo "contenedores: $(ls "$DUMP"/*.bin | wc -l)"

cmake -S "$XR" -B "$CACHE/xenos_recomp" -G Ninja -DCMAKE_BUILD_TYPE=Release -DXENOS_RECOMP_RENUT=ON \
      -DXENOS_RECOMP_DXIL=OFF ${XENOS_RECOMP_CMAKE_ARGS:-}
cmake --build "$CACHE/xenos_recomp" --target XenosRecomp
RECOMP="$CACHE/xenos_recomp/XenosRecomp/XenosRecomp"
export LD_LIBRARY_PATH="$PWD/$XR/thirdparty/dxc-bin/lib/x64:${LD_LIBRARY_PATH:-}"

# Copias de alfa temprana (tools/renut_early_alpha.py): dos pasadas del traductor, como en app/src/renut_engine/gpu/gpu.cmake.
HLSL="$CACHE/early_alpha_hlsl"
# La cabecera comun con las formas para GPU de movil (RENUT_ANDROID).
COMMON="$CACHE/shader_common.h"
{ echo '#define RENUT_ANDROID 1'; cat "$XR/XenosRecomp/shader_common.h"; } > "$COMMON"
export RENUT_RECOMP_ANDROID=1
rm -rf "$HLSL"; mkdir -p "$HLSL"
BANJO_HLSL_DUMP_ONLY=1 "$RECOMP" "$DUMP" "$CACHE/pass1.cpp" "$COMMON" "$HLSL"
python3 tools/renut_early_alpha.py "$HLSL"
BANJO_HLSL_OVERRIDE="$HLSL" "$RECOMP" "$DUMP" "$CACHE/shader_cache.cpp" "$COMMON"
# El clang del NDK r28 no tiene #embed: los datos entran con .incbin.
python3 - "$CACHE/shader_cache.cpp" <<'PY'
import re, sys
path = sys.argv[1]
text = open(path, encoding="utf-8").read()
text, n = re.subn(r'const uint8_t (g_compressed\w+)\[\] = \{[^}]*?#embed ("[^"]+")[^}]*?\};',
                  r'__asm__(".section .rodata,\\"a\\"\\n.balign 16\\n.global \1\\n\1:\\n.incbin \\\2\\n.byte 0\\n.previous\\n");', text)
text = re.sub(r'\.incbin \\"([^"]+)"', r'.incbin \\"\1\\"', text)
assert n >= 1, "shader_cache.cpp: no #embed"
open(path, "w", encoding="utf-8").write(text)
PY
ls -la "$CACHE/shader_cache.cpp"
