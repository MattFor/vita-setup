# Vita Setup

[![CI](https://github.com/MattFor/vita-setup/actions/workflows/ci.yml/badge.svg)](https://github.com/MattFor/vita-setup/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/MattFor/vita-setup)](https://github.com/MattFor/vita-setup/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![|](https://img.shields.io/badge/-6e7681?style=flat)
[![Discord](https://img.shields.io/badge/Discord-5865F2?logo=discord&logoColor=white)](https://discord.gg/T2yNra8A9x)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-FF5E5B?logo=kofi&logoColor=white)](https://ko-fi.com/mattfor)

Installs VitaCompanion and vitastream on a modded PlayStation Vita, with a backup and an undo.

![Vita Setup on the console: every change before the install, the warnings, a power cut in the middle, and the next start that finishes the job](docs/images/power-cut.webp)

The programs on [vita.mattfor.com](https://vita.mattfor.com) need these two plugins.

## Features

- Shows each file and each new line of `config.txt` before it changes anything.
- Two choices: files and buttons (VitaCompanion), or picture and sound too (vitastream).
- Checks each copied file with SHA-256. Only then does `config.txt` get its new lines, after a dated backup.
- Keeps every other byte of `config.txt`: comments, order and line ends.
- Survives a power cut at every step. The next start of the app finishes the install or undoes it.
- Undo puts the old `config.txt` back and removes only the files that the app made.
- Holds the unchanged files of both projects and makes no network connection.

PlayStation and PS Vita are trademarks of [Sony Interactive Entertainment](https://sonyinteractive.com/en/) Inc. This project is not affiliated with or
endorsed by Sony.

## Requirements

- A PlayStation Vita or PlayStation TV with taiHEN and `ur0:tai/config.txt`.
- "Enable Unsafe Homebrew" in HENkaku Settings, because the app writes to `ur0:tai`.
- VitaShell to install the VPK.

## Install

```text
https://github.com/MattFor/vita-setup/releases/latest/download/vita-setup.vpk
```

1. In VitaShell, press Left + Circle and scan the QR code on [vita.mattfor.com](https://vita.mattfor.com). It leads to
   this file. Without a camera, copy the file to the console and open it in VitaShell.
2. Confirm the install. VitaShell warns that the app has full permissions.
3. Start Vita Setup from the home screen.

## Usage

The first screen shows what is on the console and what would change. After the warnings and a confirmation, the app
installs the plugins and offers a restart. The plugins load at the next start of the console.

With picture and sound, the plugins take the USB cable: VitaCompanion answers there 15 seconds after the start, and
Content Manager cannot use it. With files and buttons alone, VitaCompanion uses only the network.

**VitaCompanion has no password.** Anybody in the same network can read files and press buttons, so use it only in a
trusted network.

If the console does not start as usual: hold L while it starts. Then no plugin loads, and Vita Setup can undo the
install. A card that a line of `config.txt` mounts, such as SD2Vita with StorageMgr, is absent then, with every app on
it: that needs a VitaShell on the official memory card or the internal storage. All ways back: [docs/rescue.md](docs/rescue.md).

Each step, each file and each reason to refuse: [docs/how-it-works.md](docs/how-it-works.md).

## Building

```sh
make VITASDK=/path/to/vitasdk    # build/vita-setup.vpk
make -j4 test                    # needs clang, no console and no VitaSDK
```

## Removal

Press SELECT in the app to undo the install, then delete the app from the home screen.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MIT, see [LICENSE](LICENSE). By [MattFor](https://github.com/MattFor).

The plugins in the VPK keep their own licences: [VitaCompanion](https://github.com/devnoname120/vitacompanion) is MIT, [vitastream](https://github.com/devnoname120/vitastream) is GPL-3.0. The texts are in
[licences](licences), and each release has the source of vitastream.
