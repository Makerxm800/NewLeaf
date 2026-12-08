# 🍃 NewLeaf (Beta)

NewLeaf is a small C++ desktop app for checking and installing app updates on
Windows and macOS. It uses the platform's package manager, so updates come
from the sources configured on your computer.

## What works in this beta

- Scan for updates with WinGet on Windows or Homebrew on macOS.
- Update one selected package or all packages found by the scan.
- Check GitHub Releases for a newer NewLeaf version at launch or on demand.
- Display the latest release and open its download page when an update exists.
- Build a Windows x64 app bundle and a macOS app bundle with GitHub Actions.

NewLeaf does not update every installed application. An app must be managed by
WinGet or Homebrew to appear. The package manager may ask for administrator
permission. Review the package manager's output and prompts before approving an
installation.

## Download

Open the repository's **Actions** tab and download the artifact from a
successful build. Windows builds are zipped with their Qt runtime files;
macOS builds are distributed as a zipped `.app` bundle. These are beta builds
and are not code-signed or notarized yet.

Published version updates are checked against the GitHub Releases page. If a
newer release exists, NewLeaf opens that page so you can choose and download
the correct build. A release must include Windows and macOS builds for the
app update check to have a download available.

## Requirements

- Windows 10 or 11 (64-bit), with WinGet / App Installer available.
- macOS 12 or later, with Homebrew installed for package scanning.
- Internet connection for package sources and NewLeaf release checks.

## Build from source

Install CMake 3.21+, a C++20 compiler, and Qt 6.4+ with the Widgets and Network
modules, then run:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/<platform>
cmake --build build --config Release
```

The included GitHub Actions workflow builds Windows x64 and macOS artifacts.
NewLeaf is built with C++20 and Qt 6.

## License

MIT. See [LICENSE](LICENSE).

