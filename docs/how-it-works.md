# How it works

## What the app changes

Everything is in the folder `ur0:tai`. The app never writes to `ux0:tai`, to the boot files or to a partition of the
firmware.

| File                                                | When                                                |
|-----------------------------------------------------|-----------------------------------------------------|
| `vitacompanion_kernel.skprx`, `vitacompanion.suprx` | Both choices                                        |
| `vitastream.skprx`                                  | "Picture and sound too"                             |
| `vitacompanion_usb.txt`, an empty file              | "Picture and sound too", when it is not there       |
| `config.txt`                                        | New lines at its end                                |
| `config-DATE-TIME.txt`                              | The backup. The app never deletes or overwrites it  |
| `vita-setup-N.txt`                                  | The record of one install, removed by its undo      |
| `config-changed-DATE-TIME.txt`                      | A file that something else changed, kept by an undo |
| `NAME.new`                                          | A copy before its check                             |
| `NAME.old-N`                                        | An older version of a plugin, until the undo        |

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

vitastream makes a file of its own, `ur0:tai/vitastream.cfg`, when it runs. The app reads it and never changes it, so it
is still there after an undo.

## The USB cable

VitaCompanion uses the cable by itself only when `ur0:tai/vitacompanion_usb.txt` exists. It looks for that file at each
start of the console and waits 15 seconds.

- With vitastream, VitaCompanion then shares the cable with the picture and the sound. vitastream alone already takes the
  cable from Content Manager, so the file takes nothing more away. "Picture and sound too" makes the file.
- Without vitastream, VitaCompanion would take the whole cable. Content Manager and the USB mode of VitaShell would then
  stop working. So "Files and buttons" does not make the file, and VitaCompanion uses only the network.
- With `serial=off` in `vitastream.cfg`, there is nothing to share, and VitaCompanion would take the cable away from the
  picture. The app refuses "Picture and sound too" until that line is `serial=on`.

A file that is there already stays as it is, with its content, also after an undo. When only the file is missing, the
first screen tells it, and "Picture and sound too" adds the file as an install of its own.

## The steps of an install

1. Write the record: the SHA-256 of `config.txt` before and after, the new lines, the files.
2. Write the backup of `config.txt`, read it back and compare.
3. Copy each plugin to `NAME.new`, read it back and compare its SHA-256.
4. Move an older version to `NAME.old-N`. Rename `NAME.new` to `NAME` and compare again.
5. Write the new lines at the end of `config.txt` in one write, read the file back and compare.
6. Make the empty `vitacompanion_usb.txt`, when the choice needs it and it is not there. The new lines come first, so
   VitaCompanion never gets the cable before vitastream is there to share it.
7. Mark the record as done.

An undo starts with `config.txt`, because the next start of the console needs it most. Then it removes
`vitacompanion_usb.txt`, then the plugins, then the record. It removes a new plugin only when the older version is still
there as it was. Otherwise the new plugin stays, and the last screen says so. It removes `vitacompanion_usb.txt` only when
this install made it and it is still empty. After a cut between the first two steps, a VitaCompanion of an earlier
install holds the whole cable until the undo is finished.

Each step counts only when the storage confirms it. Each written file is synced, closed and read back. After a rename, a
removal or a new length the app also syncs `ur0:`. It tries that sync once before the first write. If the console refuses
it even then, the install goes on, as VitaShell and HENkaku do without any sync, and the last screen has a note. After the last step the app reads everything again, and the screen
shows what it read. When `config.txt` is then neither the file of before nor the new one, or cannot be read, the screen
says not to restart and names the backup. The record stays, so the next start of the app shows the same.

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

- `ur0:tai/config.txt` is missing or empty.
- `ux0:tai/config.txt` exists. taiHEN then reads only that file.
- The text of `config.txt` is not clear: no section, a line with 256 bytes or more, a zero byte, a byte order mark, a
  section name that is not UTF-8, or more than 1 MiB.
- A section begins with `*!`, and new lines are needed. taiHEN can stop there, before it reads the end of the file.
- A line loads `udcd_uvc` and the choice is "Picture and sound too". The two must never load together. A `#` in front of
  the line switches it off.
- The choice is "Picture and sound too", and `vitastream.cfg` has `serial=off`, or that file or `vitacompanion_usb.txt`
  cannot be read.
- A line loads one of the plugins in a section where it cannot work.
- A plugin file is not a version that the app knows, or a line names a plugin in another folder and no file is there or
  it is an older version. Such a file stays. It does not hinder a choice that changes nothing.
- The free space is too small, or a file with the name of a copy is in the way.
- Nine installs are on record. The last one has to be undone first.
- `vita-setup-N.txt` cannot be read, is damaged, or is not from this app. Once `config.txt` has been checked, that file
  can get another name, and the app works again.
- Unsafe homebrew is off.
- A file changed while the app ran.

## The tests

`make test` runs the same code on a computer:

- `tests/test-setup.c` has a simulated storage. It cuts the power at every change, in seven ways, and again in the repair
  after each cut. It also lets every single call fail, and damages `config.txt` during the write. After each cut,
  taiHEN's own parser has to find every line of before, and the undo has to give back the first bytes. The same runs with
  random files, and with the record of an older build. The storage stops the test when a call writes into
  `vitacompanion_usb.txt`, renames it, or removes it with something in it.
- `tests/test-files.c` lets each file call of the console fail and expects the failure to be reported.
- `tests/fuzz-config.c` gives random files to the parser and compares it with the parser of taiHEN.
- `tests/check-config.py` compares it with `vita check-config`.
- `tests/screens.c` walks through every screen and checks its words.
