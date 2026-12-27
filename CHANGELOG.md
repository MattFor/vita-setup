# Changelog

## [1.0.0] - 09:11 CET 27-12-2026

Tested on a PCH-1000 with firmware 3.65, and in the emulator Vita3K.

### Added

- Vita Setup, an app for a modded PlayStation Vita. It installs VitaCompanion 1.13 and, by choice, vitastream 2.5.
- The first screen shows what is on the console and each file and line that would change.
- Copied files are checked with SHA-256. `config.txt` gets a dated backup before its new lines.
- With picture and sound, VitaCompanion uses the USB cable too. For that, the install makes the empty file
  `ur0:tai/vitacompanion_usb.txt`. The first screen tells when only this file is missing.
- Undo puts back the old `config.txt` and the old files.
- After a power cut, the next start of the app shows where the install stopped, and finishes or undoes it.
- When `config.txt` cannot be read or is damaged, the screen says not to restart, names the backup and offers the undo.
- A warning when a plugin mounts the memory card, because that card is absent at a start with L held.

[1.0.0]: https://github.com/MattFor/vita-setup/releases/tag/v1.0.0
