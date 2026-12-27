# Contributing

## Building

`make` needs the [VitaSDK](https://vitasdk.org) and Python 3.11 or newer. It downloads the two plugins and checks them
against `plugins.lock.json`. The same VitaSDK gives the same VPK, byte for byte.

```sh
make VITASDK=/path/to/vitasdk
make -j4 test
```

`make test` needs clang. `VITA=/path/to/vita` adds a comparison with `vita check-config` of
[vita-driver](https://github.com/MattFor/vita-driver).

## Layout

| Path                     | What                                                                      |
|--------------------------|---------------------------------------------------------------------------|
| `src/config.c`           | Reads `config.txt` and adds lines to it                                   |
| `src/setup.c`            | The plan, the install, the undo and the record of the steps               |
| `src/app.c`              | The screens and the way between them                                      |
| `src/draw.c`             | Boxes, lines and text in a picture                                        |
| `src/files.c`            | The file calls of the console                                             |
| `src/main.c`             | The buttons, the screen and the restart of the console                    |
| `tests/simfs.h`          | A simulated storage that cuts the power, fails, fills up and does damage  |
| `tests/psp2/`            | The file calls of the VitaSDK, for `tests/test-files.c`                   |
| `tests/taihen-parser/`   | The parser of taiHEN itself, to compare with                              |
| `tools/plugins.py`       | `renew` takes the newest releases of the plugins into `plugins.lock.json` |
| `tools/bake-font.py`     | Makes `assets/font.bin` from [Barlow](https://github.com/jpt/barlow)      |
| `tools/draw-pictures.py` | Draws the icon and the pictures of the home screen                        |

## Before a pull request

```sh
clang-format --dry-run --Werror src/*.[ch] tests/*.[ch] tests/psp2/io/*.h
ruff check . && ruff format --check .
make -j4 test
```

After `tools/plugins.py renew`, read the release notes of the plugin. A new version can need other lines in
`config.txt`.

## Releasing

`.github/bump-version X.Y.Z` writes the version into the `Makefile`. A pushed tag `vX.Y.Z` builds the VPK and publishes
it with the source of vitastream.
