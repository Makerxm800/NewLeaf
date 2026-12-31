NewLeaf 2.0.0 — remade from scratch in Rust with a crisp native interface.

The old custom software renderer is gone. Text and icons now render sharply at
every display scale, in Light and Dark, with new optional styles whose colors
repaint the whole window — borders and outside frame included.

What's inside:

- Real detection of installed apps (Windows registry, macOS app bundles,
  Linux desktop entries) with real extracted app icons.
- Chrome, Edge and Firefox checked against official vendor feeds, Stable or
  Beta. Anything without a feed shows Unknown with the reason — never fake
  up-to-date.
- Package managers per system (WinGet, Microsoft Store, Scoop, Chocolatey,
  npm, Bun, pip, uv, Cargo, vcpkg, .NET Tool, PowerShell on Windows;
  Homebrew and Mac App Store on macOS; APT, DNF, pacman, Flatpak, Snap and
  more on Linux) with honest Ready / Disabled / Not found / Failed status,
  outdated checks, per-package update, Update all with cancel, and Discover
  search + install.
- Bundles: export your packages to JSON, import on another machine.
- Get update opens the vendor page, runs the manager upgrade, or — with
  automatic install on — downloads and launches the official installer.
- Automatic checks (6h / 12h / daily / weekly), ignore list, notifications,
  persistent history, Windows minimize-to-tray.
- NewLeaf can now update itself: it checks the latest release, downloads the
  right file for your system, verifies it, replaces itself and restarts.
- Settings live in the circular gear popup, with Dark / Light / Device first
  and a Style · Optional list (Meadow, Ocean, Sunset, Violet, plus new
  Crimson, Graphite, Ice, Rose, Forest and Amber).

Downloads: Windows x64 and x86 (32-bit) executables, macOS arm64 and x64
zips, Linux x64 tarball. No installer or runtime needed.

Builds are unsigned: Windows SmartScreen may warn on first run
(More info, then Run anyway); on macOS right-click, then Open.
