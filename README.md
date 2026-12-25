# 🍃 NewLeaf

A clean, modern, **native** software updater for **Windows, macOS and Linux**.

NewLeaf scans the apps actually installed on your machine, checks Chrome,
Edge and Firefox against official vendor version feeds, and checks your
enabled package managers (WinGet, Scoop, Chocolatey, npm, pip, Cargo,
Homebrew, Flatpak and more) for outdated packages. **Get update** opens the
vendor's official download page or runs the manager's upgrade command — and
with **Install updates automatically** on, NewLeaf downloads the official
installer and launches it for you. It never pretends an update was installed
when it wasn't.

<p align="center">
  <img src="docs/screens/newleaf-updates-light.png" width="820" alt="NewLeaf updates dashboard">
</p>

<p align="center">
  <img src="docs/screens/newleaf-installed-dark.png" width="400" alt="Installed apps (dark)">
  <img src="docs/screens/newleaf-settings-light.png" width="400" alt="Settings">
</p>

## Features

- 🔍 **Real detection** — reads the Windows registry uninstall keys (HKLM/HKCU,
  32- and 64-bit views), scans macOS `.app` bundles, and reads Linux
  `.desktop` entries. Demo data is only ever used by the screenshot harness.
- 🌐 **Official version feeds** — Google Chrome, Microsoft Edge and Mozilla
  Firefox, Stable or Beta channel. Apps without a known feed are shown as
  **Unknown** with the reason, never as up to date.
- 📦 **Package managers** — WinGet, Microsoft Store, Scoop, Chocolatey, npm,
  Bun, pip, uv, Cargo, vcpkg, .NET Tool and PowerShell on Windows (Homebrew,
  Mac App Store and friends on macOS; apt, dnf, pacman, Flatpak, Snap and
  more on Linux). Each can be enabled/disabled, checked individually, and
  shows Ready / Disabled / Not found / Failed honestly.
- 🔎 **Discover** — search packages across enabled managers and install them.
- 🧺 **Bundles** — export your manager packages to a JSON bundle and import
  it on another machine.
- 🖼️ **Real app icons** — extracted from each app (Windows DisplayIcon/exe,
  macOS .icns, Linux theme icons), cached on disk.
- ⚡ **Get update** — opens the vendor's official download page, runs the
  manager's upgrade, or (with automatic install on) downloads and launches
  the official installer.
- 🕒 **Automatic checks** — configurable interval (6h / 12h / daily / weekly),
  honoured across restarts.
- 🚫 **Ignore list** — apps you ignore stay ignored across rescans and restarts.
- 🔔 **Notifications** — optional alerts when new versions appear (in-app toast
  everywhere; desktop notifications on macOS/Linux).
- 📜 **History** — a persistent record of downloads opened and failures.
- 🌗 **Light, dark and system themes**, accent colours and optional animations.
- 🖥️ **Crisp on every display** — the whole UI is a software-rendered,
  DPI-aware vector canvas, so it scales cleanly from 100% to 200% and beyond.
- 📦 **No runtime to install on Windows/macOS** — fonts are embedded, SDL
  and the C/C++ runtime are linked statically, and each platform ships a
  single self-contained binary. (Linux uses your distro's X11/glibc.)

## Screens

| Overview | My apps | Discover | Package managers | Activity |
|---|---|---|---|---|
| All apps with update status, one Check button, sort menu | Every app NewLeaf found, searchable and filterable | Search + install packages | Enable/disable sources, per-manager check | Downloads, installs and failures |

Settings is the small circular gear button in the top bar — it opens a popup
(Appearance, Updates, Package managers, Notifications, Behavior, About) with
its own search box.

## Installation

### Windows 10/11 (64-bit and 32-bit)
1. Download `NewLeaf-Windows-x64.exe` from the Releases page — or
   `NewLeaf-Windows-x86.exe` (32-bit) for older / low-end laptops.
2. Run it — no installer and no VC++ runtime needed (statically linked
   since v1.0.1; the v1.0.0 x64 build wrongly needed the VC++ runtime).
3. Builds are unsigned, so Windows SmartScreen may warn the first time:
   **More info → Run anyway**.
4. Pin it to Start or the taskbar if you like.

If NewLeaf ever fails to start, it now shows the reason in a dialog and
saves it to `newleaf.log` in `%APPDATA%\NewLeaf`.

### macOS 11+ (Apple Silicon & Intel)
1. Download `NewLeaf-macOS.zip` from Releases (universal build).
2. Drag `NewLeaf.app` to `/Applications` and open it.
3. Builds are unsigned by default; right-click → **Open** the first time, or sign
   and notarise with your own Apple developer certificate.

### Linux (x64)
1. Download `NewLeaf-Linux-x64.tar.gz` from Releases and extract it.
2. Run `./NewLeaf-Linux-x64/NewLeaf`. It needs X11 libraries and a recent
   glibc/libstdc++ (any current desktop distro has them).

## Usage

1. Open NewLeaf — with automatic checks on, it scans when a check is due.
2. Review the list of available updates. **Unknown** means NewLeaf has no
   official version feed for that app yet.
3. Click **Get update** to open the vendor's official download page, then run
   the vendor installer.
4. Scan again to verify the new version; **History** records what was opened.

## Settings

| Option | Description |
|---|---|
| Theme | Light, dark, or follow the system |
| Accent color | Five accent palettes |
| Animations | Smooth button, toggle and screen transitions |
| Automatic checks | Look for new versions in the background |
| Check frequency | 6h, 12h, daily or weekly |
| Desktop notifications | Tell me when updates are ready |
| Launch at login | Start NewLeaf when you sign in |
| Notification preferences | Summary, updates, silent-while-running, failure, success, sticky |
| Install updates automatically | Downloads the official installer and launches it |
| Include pre-releases | Checks Chrome/Edge/Firefox Beta channels instead of Stable |
| Minimize to tray | Windows tray icon (Open / Check / Quit); honest minimize elsewhere |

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
mkdir -p build/screenshots
./build/newleaf_harness build/screenshots 0 2.0 1180 760   # light
./build/newleaf_harness build/screenshots 1 2.0 1180 760   # dark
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
No. NewLeaf checks apps it has an official version feed for (currently Chrome,
Edge and Firefox) and opens the vendor's official download page. Anything it
can't check is shown as **Unknown** and left untouched.

**Is it safe?**
NewLeaf does not silently download or install third-party software, and never
touches apps on your ignore list. It records a download as opened — not
installed — until a later scan sees the new version.

**Where are settings stored?**
`%APPDATA%\NewLeaf` on Windows, `~/Library/Application Support/NewLeaf` on
macOS, `~/.config/NewLeaf` on Linux.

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
