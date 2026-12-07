# 🍃 NewLeaf

A clean, modern software updater for Windows. NewLeaf scans your installed
apps, shows which ones are out of date, and updates them in one click.

## Features

- 🔍 Scans installed software and detects outdated versions
- ⚡ One-click "Update" or "Update All"
- 🕒 Scheduled background checks
- 🚫 Ignore list for apps you don't want updated
- 🔔 Notifications when new updates are available
- 📜 Update history and changelog view
- 🌗 Light and dark themes

## Installation

1. Download the latest installer from the Releases page.
2. Run `NewLeaf-Setup.exe` and follow the prompts.
3. Launch NewLeaf from the Start menu.

**Requirements:** Windows 10 or 11 (64-bit), internet connection.

## Usage

1. Open NewLeaf. It scans your apps automatically.
2. Review the list of available updates.
3. Click **Update** on a single app, or **Update All**.
4. Check the **History** tab to see what changed.

## Settings

| Option | Description |
|---|---|
| Auto-check | How often NewLeaf looks for updates |
| Ignore list | Apps that will never be updated |
| Notifications | Turn update alerts on or off |
| Theme | Light, dark, or system |

## FAQ

**Does it update every app?**
It updates apps it can identify and find newer versions for. Anything it
can't match is shown as "Unknown" and left untouched.

**Is it safe?**
NewLeaf only downloads updates from official sources and never changes
apps on your ignore list.

## Building from source

    git clone https://github.com/<your-username>/NewLeaf.git
    cd NewLeaf
    # install dependencies and run (add your stack's commands here)

## Contributing

Bug reports and ideas are welcome. Open an issue or submit a pull request.

## License

MIT License. See `LICENSE` for details.
