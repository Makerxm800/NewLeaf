#!/bin/sh
# Cross-compile C for macOS (arm64) with Zig's bundled SDK.
exec zig cc -target aarch64-macos.11.0 "$@"
