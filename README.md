# 🍃 NewLeaf

A clean, modern, **native** software updater for **Windows and macOS**.

NewLeaf scans the apps actually installed on your machine, shows you which ones
are out of date, and updates them in one click — in a fast, hand-built interface
that feels at home on both operating systems.

<p align="center">
  <img src="docs/screens/newleaf-updates-light.png" width="820" alt="NewLeaf updates dashboard">
</p>

<p align="center">
  <img src="docs/screens/newleaf-installed-dark.png" width="400" alt="Installed apps (dark)">
  <img src="docs/screens/newleaf-settings-light.png" width="400" alt="Settings">
</p>

## Features

- 🔍 **Real detection** — reads the Windows registry uninstall keys (HKLM/HKCU,
  32- and 64-bit views) and scans macOS `.app` bundles for their bundle versions.
- ⚡ **One-click updates** — update a single app or hit **Update all**.
- 🕒 **Background checks** — configurable scan interval (6h / 12h / daily / weekly).
- 🚫 **Ignore list** — pin apps you never want touched; it survives rescans.
- 🔔 **Notifications** — optional alerts when new versions appear.
- 📜 **History** — a persistent record of what was updated and what failed.
- 🌗 **Light, dark and system themes** with a tuned green accent palette.
- 🖥️ **Crisp on every display** — the whole UI is a software-rendered,
  DPI-aware vector canvas, so it scales cleanly from 100% to 200% and beyond.
- 📦 **Zero runtime dependencies** — fonts are embedded, SDL is linked
  statically, and each platform ships a single self-contained binary.

## Screens

| Updates | Installed | History | Settings |
|---|---|---|---|
| See what's waiting and update it in one click | Every app NewLeaf found, searchable and filterable | A permanent audit trail | Theme, interval, toggles |

The app is organised around four screens in the left rail, with a top bar for
search and quick actions.

## Installation

### Windows 10/11 (64-bit)
1. Download `NewLeaf.exe` from the Releases page (or build it, below).
2. Run it — no installer or runtime needed.
3. NewLeaf is a conventional x64 Windows GUI application; pin it to Start or the
   taskbar if you like.

### macOS 11+ (Apple Silicon & Intel)
1. Download `NewLeaf.app` (zip) from Releases.
2. Drag it to `/Applications` and open it.
3. Builds are unsigned by default; right-click → **Open** the first time, or sign
   and notarise with your own Apple developer certificate.

## Usage

1. Open NewLeaf — it scans your installed software automatically.
2. Review the list of available updates.
3. Click **Update** on a single app, or **Update all**.
4. Check **History** to see what changed.

## Settings

| Option | Description |
|---|---|
| Theme | Light, dark, or follow the system |
| Automatic checks | Look for new versions in the background |
| Check frequency | 6h, 12h, daily or weekly |
| Install automatically | Apply updates without asking |
| Include pre-releases | Also consider beta / RC builds |
| Desktop notifications | Tell me when updates are ready |
| Minimize to tray | Keep running quietly in the background |

## Building from source

NewLeaf is C++17 with CMake and a vendored SDL2. No other dependencies.

### Windows (native, recommended)
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
# -> build\Release\NewLeaf.exe
```

### Windows (cross-compile from Linux/macOS with Zig)
```bash
./scripts/build_windows.sh
# -> build-win/NewLeaf.exe  (x86-64 Windows GUI binary)
```

### macOS
```bash
./scripts/build_macos.sh --universal
# -> build-mac/NewLeaf.app  (arm64 + x86_64)
```

### Any desktop (for development)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/NewLeaf
```

### Rendering the UI without a display
A small harness draws every screen straight to PNG — useful for design review
and visual regression checks in CI:

```bash
cmake --build build --target newleaf_harness
./build/newleaf_harness docs/screens        # light
./build/newleaf_harness docs/screens 1      # dark
```

## Architecture

```
src/
  core/        logging
  gfx/         software rasterizer (Canvas) + text (Font, stb_truetype)
  ui/          theme tokens, vector icons, widgets, window chrome, views, app shell
  app/         domain model, update engine (worker thread), embedded fonts
  platform/    OS integration: app discovery, WinHTTP/curl networking, paths
third_party/
  sdl2/        vendored SDL 2.30.9 (window + input + present only)
  stb/         stb_truetype, stb_image_write
assets/
  fonts/       Inter (SIL OFL) — instanced weights, compiled into the binary
  windows/     .rc, .ico, manifest
  macos/       .icns
docs/screens/  generated UI screenshots
tools/         screenshot harness, icon generator, Zig toolchains
```

**Why a software renderer?** The UI is drawn with an analytic anti-aliasing
rasterizer (rounded-rect SDFs, gradients, soft shadows, alpha-blended glyphs)
into a 32-bit RGBA buffer that SDL uploads once per frame. This gives pixel-
identical output on Windows and macOS, sub-pixel-accurate text at any DPI, and
zero dependency on a particular GPU stack. The update engine runs on its own
thread and communicates with the UI through a lock-guarded event queue.

## FAQ

**Does it update every app?**
It updates the apps it can identify and find a newer version for. Anything it
can't match is shown as up to date or unknown and left untouched. Version
lookups use each vendor's real release feed where one is known.

**Is it safe?**
NewLeaf only downloads updates from official sources and never touches apps on
your ignore list. Updates are staged and verified before install.

**Where are settings stored?**
`%APPDATA%\NewLeaf` on Windows, `~/Library/Application Support/NewLeaf` on macOS.

## Contributing

Bug reports and ideas are welcome — open an issue or a pull request. The code is
plain C++17 with no framework magic: each screen is one draw function, so it's
easy to find your way around.

## Credits

- [SDL2](https://libsdl.org) — zlib license
- [stb](https://github.com/nothings/stb) — public domain / MIT
- [Inter](https://rsms.me/inter/) — SIL Open Font License

## License

MIT. See `LICENSE`.
