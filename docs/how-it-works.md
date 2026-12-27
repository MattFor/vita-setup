# How it works

## What the app changes

Everything is in the folder `ur0:tai`. The app never writes to `ux0:tai`, to the boot files or to a partition of the
firmware.

| File                                                | When                                               |
|-----------------------------------------------------|----------------------------------------------------|
| `vitacompanion_kernel.skprx`, `vitacompanion.suprx` | Both choices                                       |
| `vitastream.skprx`                                  | "Picture and sound too"                            |
| `config.txt`                                        | New lines at its end                               |
| `config-DATE-TIME.txt`                              | The backup. The app never deletes or overwrites it |
| `vita-setup-N.txt`                                  | The record of one install, removed by its undo     |
| `NAME.new`                                          | A copy before its check                            |
| `NAME.old-N`                                        | An older version of a plugin, until the undo       |

The new lines look like this. taiHEN allows a section more than once and loads them in the order of the file.

```text
*KERNEL
ur0:tai/vitacompanion_kernel.skprx
ur0:tai/vitastream.skprx
*main
ur0:tai/vitacompanion.suprx
```

A line that is there already is not added again. When a line loads the plugin from another folder, that file counts. A
line that is switched off with `#` stays as it is: the app names it and adds a new one.

## The steps of an install

1. Write the record: the SHA-256 of `config.txt` before and after, the new lines, the files.
2. Write the backup of `config.txt`, read it back and compare.
3. Copy each plugin to `NAME.new`, read it back and compare its SHA-256.
4. Move an older version to `NAME.old-N`. Rename `NAME.new` to `NAME` and compare again.
5. Write the new lines at the end of `config.txt` in one write, read the file back and compare.
6. Mark the record as done.

An undo goes the other way: `config.txt` first, then the files, then the record.

## Why `config.txt` is never renamed

The storage of the console refuses a rename onto an existing name. A swap with a second file needs two renames, and
between them there is no `config.txt`. That is the worst state for a start: taiHEN has already changed the kernel when
it finds no file, and then it reports a failed start.

So the app adds its lines to the end of the file in one write. The old bytes stay where they are. After a cut, the file
has all old lines and none, some or all of the new ones. The plugins are complete before the first new line is written,
and taiHEN skips a line that names no file.

The undo cuts the new lines off with one change of the file size. Only when something else changed `config.txt` after
the install does the undo write old text over new text. The backup and a copy of the changed file are complete before
that write.

## When the app refuses

- `ur0:tai/config.txt` is missing.
- `ux0:tai/config.txt` exists. taiHEN then reads only that file.
- The text of `config.txt` is not clear: no section, a line with 256 bytes or more, a zero byte, a byte order mark, a
  section name that is not UTF-8, or more than 1 MiB.
- A line loads `udcd_uvc` and the choice is "Picture and sound too". The two must never load together. A `#` in front of
  the line switches it off.
- A line loads one of the plugins in a section where it cannot work.
- The free space is too small, or a file with the name of a copy is in the way.
- Unsafe homebrew is off.
- A file changed while the app ran.

## The tests

`make test` runs the same code on a computer:

- `tests/test-setup.c` has a simulated storage. It cuts the power at every change, in six ways, and again in the repair
  after each cut. It also lets every single call fail. After each cut, taiHEN's own parser has to find every line of
  before, and the undo has to give back the first bytes.
- `tests/fuzz-config.c` gives random files to the parser and compares it with the parser of taiHEN.
- `tests/check-config.py` compares it with `vita check-config`.
- `tests/screens.c` walks through every screen.
