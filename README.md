# 🍃 NewLeaf

A clean, modern, **native** software updater for **Windows, macOS and Linux**,
remade in Rust with a crisp GPU-rendered interface.

NewLeaf scans the apps actually installed on your machine, checks Chrome,
Edge and Firefox against official vendor version feeds, and checks your
enabled package managers (WinGet, Scoop, Chocolatey, npm, pip, Cargo,
Homebrew, Flatpak and more) for outdated packages. **Get update** opens the
vendor's official download page or runs the manager's upgrade command — and
with **Install updates automatically** on, NewLeaf downloads the official
installer and launches it for you. It never pretends an update was installed
when it wasn't.

<p align="center">
  <img src="docs/screens/newleaf-overview-light.png" width="820" alt="NewLeaf overview (light)">
</p>

<p align="center">
  <img src="docs/screens/newleaf-overview-dark.png" width="400" alt="NewLeaf overview (dark)">
  <img src="docs/screens/newleaf-settings-dark.png" width="400" alt="Settings popup">
</p>

▶️ [Watch the showcase video](docs/newleaf-showcase.mp4)

## Features

- 🔍 **Real detection** — Windows registry uninstall keys (HKLM/HKCU, 32- and
  64-bit), macOS `.app` bundles, Linux `.desktop` entries.
- 🌐 **Official version feeds** — Chrome, Edge and Firefox, Stable or Beta.
  Apps without a known feed show **Unknown** with the reason, never fake
  up-to-date.
- 📦 **Package managers** — per system, each enable/disable with honest
  Ready / Disabled / Not found / Failed status, outdated checks, per-package
  update, Update all with cancel.
- 🔎 **Discover** — search packages across enabled managers and install them.
- 🧺 **Bundles** — export your packages to a JSON bundle, import elsewhere.
- 🖼️ **Real app icons** — extracted from each app and cached; a letter tile
  is only the fallback.
- ⚡ **Get update** — vendor page, manager upgrade, or automatic installer
  download + launch.
- 🕒 **Automatic checks** — 6h / 12h / daily / weekly, honoured across
  restarts. Ignore list, notifications and history persist.
- 🔄 **Self-update** — NewLeaf checks its latest GitHub release, downloads
  the right file, verifies size/digest, replaces itself and restarts.
- 🌗 **Dark, Light, Device** plus a **Style · Optional** list — every style
  repaints borders and the outside window frame too.
- 🖥️ **Crisp everywhere** — Rust + Slint native rendering, bundled Inter
  font, sharp at any DPI. One small self-contained binary per platform.

## Screens

| Overview | My apps | Discover | Package managers | Activity |
|---|---|---|---|---|
| Update status, one Check button, sort menu | Every app found, search + filter | Search + install packages | Enable/disable sources, outdated list, bundles | Downloads, installs, failures |

Settings is the small circular gear button in the titlebar — it opens a popup
(Appearance, Updates, Package managers, Notifications, Behavior, About) with
its own search box. Settings is never a tab or a second window.

## Installation

### Windows 10/11 (64-bit and 32-bit)
1. Download `NewLeaf-Windows-x64.exe` from Releases — or
   `NewLeaf-Windows-x86.exe` (32-bit) for older / low-end laptops.
2. Run it — no installer and no runtime needed.
3. Builds are unsigned, so Windows SmartScreen may warn the first time:
   **More info → Run anyway**.

If NewLeaf ever fails to start, it shows the reason in a dialog and saves it
to `newleaf.log` in `%APPDATA%\NewLeaf`.

### macOS 11+ (Apple Silicon & Intel)
1. Download `NewLeaf-macOS-arm64.zip` (Apple Silicon) or
   `NewLeaf-macOS-x64.zip` (Intel) from Releases.
2. Drag `NewLeaf.app` to `/Applications` and open it.
3. Builds are unsigned; right-click → **Open** the first time.

### Linux (x64)
1. Download `NewLeaf-Linux-x64.tar.gz` and extract it.
2. Run `./NewLeaf-Linux-x64/NewLeaf`.

## Building from source

```bash
cargo build --release
cargo test --release
./target/release/NewLeaf
```

Rust + [Slint](https://slint.dev). The screenshot/video harness uses demo
data only (`NEWLEAF_DEMO=1`); a real run always scans the real machine.

## FAQ

**Does it update every app?**
No. NewLeaf checks apps it has an official feed for (Chrome, Edge, Firefox)
and your package managers. Anything it can't check is shown as **Unknown**
and left untouched.

**Is it safe?**
NewLeaf records a download as opened — not installed — until a later scan
sees the new version. Consequential options (automatic install, tray,
launch at login) are off until you turn them on.

**Where are settings stored?**
`%APPDATA%\NewLeaf` on Windows, `~/Library/Application Support/NewLeaf` on
macOS, `~/.config/NewLeaf` on Linux.

## License

MIT. See `LICENSE`. Inter font under the SIL Open Font License
(`assets/fonts/LICENSE-Inter.txt`).
