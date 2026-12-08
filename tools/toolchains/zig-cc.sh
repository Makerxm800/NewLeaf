#!/bin/sh
# Wrapper so CMake sees a plain executable path; zig dispatches on argv[1].
exec zig cc "$@"
