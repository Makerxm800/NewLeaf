# NewLeaf — macOS build helper.
#
# Builds a real, universal (Apple Silicon + Intel) macOS app bundle. This must
# run on macOS with Xcode command line tools installed, because SDL's Cocoa
# video backend needs Apple's framework headers (which only ship with the macOS
# SDK — they are not part of any cross-compile toolchain).
#
# Usage:
#   ./scripts/build_macos.sh            # build + bundle into dist/
#   ./scripts/build_macos.sh --universal
set -eu

cd "$(dirname "$0")/.."

UNIVERSAL=0
for arg in "$@"; do
  case "$arg" in
    --universal) UNIVERSAL=1 ;;
  esac
done

BUILD_DIR="build-mac"
rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR"

ARCH_FLAGS=""
if [ "$UNIVERSAL" = "1" ]; then
  ARCH_FLAGS="-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
fi

cmake -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  $ARCH_FLAGS \
  -DNL_BUILD_HARNESS=OFF -DNL_BUILD_TESTS=OFF

cmake --build "$BUILD_DIR" --config Release --parallel

APP="$BUILD_DIR/NewLeaf.app"
if [ -d "$APP" ]; then
  echo "Built $APP"
  /usr/libexec/PlistBuddy -c "Set :CFBundleName NewLeaf" "$APP/Contents/Info.plist" 2>/dev/null || true
  echo "Run it with: open $APP"
else
  echo "Expected app bundle at $APP was not produced" >&2
  exit 1
fi
