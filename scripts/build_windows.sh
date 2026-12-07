# NewLeaf — Windows build helper.
#
# Two paths:
#   1. Native MSVC or MSYS2 on Windows (recommended for releases):
#        cmake -B build -G "Visual Studio 17 2022" -A x64
#        cmake --build build --config Release
#
#   2. Cross-build from Linux/macOS with Zig (no Windows machine required):
#        ./scripts/build_windows.sh
#
# Both produce a self-contained x64 executable with no external DLLs.
set -eu

cd "$(dirname "$0")/.."

BUILD_DIR="build-win"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

if command -v zig >/dev/null 2>&1; then
  echo "==> Cross-compiling with Zig"
  cmake -B "$BUILD_DIR" \
    -DCMAKE_TOOLCHAIN_FILE=tools/toolchains/zig-windows.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DNL_BUILD_HARNESS=OFF -DNL_BUILD_TESTS=OFF
  cmake --build "$BUILD_DIR" --parallel
  echo "Built $BUILD_DIR/NewLeaf.exe"
else
  echo "==> Building natively"
  cmake -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DNL_BUILD_HARNESS=OFF -DNL_BUILD_TESTS=OFF
  cmake --build "$BUILD_DIR" --config Release --parallel
  find "$BUILD_DIR" -name "NewLeaf.exe" -print
fi
