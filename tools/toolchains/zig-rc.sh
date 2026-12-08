#!/bin/sh
# Wrapper for CMake's RC language. CMake invokes:
#   <compiler> <defines> <includes> <flags> /fo <out.obj> <input.rc>
# Zig's resource compiler emits a proper COFF .obj directly:
#   zig rc /:output-format coff /:target x86_64 -fo <out.obj> <input.rc>
IN=""
OUT=""
while [ $# -gt 0 ]; do
  case "$1" in
    /fo) OUT="$2"; shift 2 ;;
    /fo*) OUT="${1#/fo}"; shift ;;
    -D*|-U*|-I*) shift ;;
    -i|--include-dir) shift 2 ;;
    *) IN="$1"; shift ;;
  esac
done
if [ -z "$OUT" ]; then OUT="${IN%.rc}.obj"; fi
exec zig rc /:output-format coff /:target x86_64 -fo "$OUT" "$IN"
