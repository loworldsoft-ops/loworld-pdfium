#!/usr/bin/env bash
# libpdfium.a(확장 포함)를 ES 모듈 + WASM 으로 묶는다(설계 6.1).
# PDFium 공개 함수(FPDF · FORM)와 확장 함수(PXE)를 내보낸다.
# -O3 은 쓰지 않는다: 내보낸 함수까지 지나치게 걷어 내는 문제가 알려져 있어 -O2 로 둔다.
set -euo pipefail
BUILD_DIR="${1:?PDFium 빌드 폴더}"
OUT_DIR="${2:?출력 폴더}"
LIB="$BUILD_DIR/obj/libpdfium.a"
mkdir -p "$OUT_DIR"
EXPORTS=$(llvm-nm "$LIB" --format=just-symbols --defined-only \
  | grep -E '^(FPDF|FORM|FSDK|PXE)' | sort -u | sed 's/^/_/' | paste -sd, -)
if ! grep -q '_PXE_GetApiVersion' <<<"$EXPORTS"; then
  echo "확장 함수가 libpdfium.a 에 없다. inject-ext 가 빠졌는지 본다." >&2
  exit 1
fi
em++ "$LIB" --no-entry -O2 \
  -s WASM=1 \
  -s MODULARIZE=1 \
  -s EXPORT_ES6=1 \
  -s EXPORT_NAME=createEngine \
  -s ENVIRONMENT=web,worker,node \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s MAXIMUM_MEMORY=4GB \
  -s ALLOW_TABLE_GROWTH=1 \
  -s LLD_REPORT_UNDEFINED \
  -s EXPORTED_FUNCTIONS="$EXPORTS,_malloc,_free,_calloc,_realloc" \
  -s EXPORTED_RUNTIME_METHODS=ccall,cwrap,addFunction,removeFunction,UTF8ToString,stringToUTF8,lengthBytesUTF8,UTF16ToString,stringToUTF16,HEAPU8,HEAP32,HEAPF32,HEAPF64 \
  -o "$OUT_DIR/engine.mjs"
echo "$EXPORTS" | tr ',' '\n' | sed 's/^_//' > "$OUT_DIR/exports.txt"
ls -la "$OUT_DIR"
