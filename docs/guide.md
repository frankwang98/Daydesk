# Daydesk user and build guide

[README](../README.md) · [中文指南](guide.zh-CN.md)

## Install

- Web: [Daydesk Web](https://frankwang98.asia/Daydesk/). Add it to your phone's home screen via the browser menu; offline use is available after the first full load.
- Windows x64: [download the ZIP](https://github.com/frankwang98/Daydesk/releases/latest), extract and open Daydesk.exe.
- Ubuntu 24.04 x86_64: download the DEB and run `sudo apt install ./daydesk_0.2.0_amd64.deb`. Open Daydesk from the application menu. A portable tarball is also available.
- macOS: source and local native build are retained, but not covered by automated release builds.

## Data and backups

Web data is stored locally in IndexedDB. Export and import Daydesk/2 text backups to move between web and desktop; importing replaces the current board and retains the previous snapshot. Clearing site data can remove local records. There is no automatic cross-device synchronization. Avoid storing company-sensitive information on a publicly hosted web origin.

Desktop storage (plain text):

| System | Location |
| --- | --- |
| Windows | `%LOCALAPPDATA%\Daydesk\board.txt` |
| Linux | `$XDG_DATA_HOME/Daydesk/board.txt`, default `~/.local/share/Daydesk/board.txt` |
| macOS | `~/Library/Application Support/Daydesk/board.txt` |

The original v1 file is retained as `board.txt.v1.bak` during migration. The previous snapshot is `board.txt.previous.bak`; the manual backup is `board.txt.manual.bak`. Close the application and back up all files before attempting manual recovery. If the main file is unreadable, Daydesk will not overwrite it. Choose a valid backup before copying to board.txt.

Desktop writes are atomic and protect against simultaneous writers through a file lock. Web writes use IndexedDB transactions to prevent stale tabs overwriting each other. Neither storage mechanism encrypts data.

## Build and test

Rust stable 1.89+ and the platform tools are required. No external Rust crates are needed.

- Linux: install build-essential, pkg-config and libgtk-3-dev. Run `sh build-linux.sh`; optional `sh package-linux.sh` needs dpkg-dev.
- Windows: run `build-windows.cmd` in an x64 Visual Studio Native Tools Command Prompt with the Rust MSVC toolchain.
- macOS: Xcode 16+ and macOS 14+; run `sh build.sh`. The app is locally signed, not notarized.

Web build:

```sh
rustup target add wasm32-unknown-unknown
sh build-web.sh
node tests/web-core.mjs
python3 -m http.server 8000 --directory build/web
```

Browser regression: install Playwright and Chromium; then run `python tests/web-browser.py` (or set DAYDESK_CHROMIUM to a compatible Chrome executable).

```sh
cargo test --locked --offline
```

GitHub Actions publishes the web app via Pages. A new stable Cargo version on main triggers Windows/Linux build, test, and release publication when both succeed; existing published versions are never overwritten.
