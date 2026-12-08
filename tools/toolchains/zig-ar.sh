#!/bin/sh
# CMake uses one tool for both `ar qc lib objs...` and the ranlib step
# (`<ranlib> lib`). llvm-ar (via zig) needs an explicit `s` (index) operation
# when invoked with just an archive, so translate that case.
if [ $# -eq 1 ]; then
  exec zig ar s "$1"
fi
exec zig ar "$@"
