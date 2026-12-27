# Rescue

## The console does not start as usual

1. Hold the power button until the console is off. Take the USB cable out.
2. Hold L, press the power button, and keep L held until the home screen is there. taiHEN then loads no plugin.
3. Start Vita Setup, press SELECT and confirm the undo.
4. Restart without L.

On a PlayStation TV, L is the L1 button of the controller.

## An SD2Vita card and its apps are not there

With L held, taiHEN does not read `config.txt`. A card that a line under `*KERNEL` mounts, such as `storagemgr.skprx` or
`gamesd.skprx`, is then absent, with every app on it: Vita Setup and VitaShell too. `ux0:` is then the official memory
card or the internal storage.

- Prepare this before the install: put VitaShell on the official memory card or the internal storage. Start once with L
  held and open it there.
- With that VitaShell, go on with [Vita Setup does not start](#vita-setup-does-not-start). The folder `ur0:tai` is always
  there.
- A driver that `ur0:tai/boot_config.txt` loads, such as YAMT, mounts the card with L held too.

A console with no official memory card and no internal storage for `ux0:` has no such way back. An official memory card
with VitaShell on it is then needed before the install.

## The app says not to restart the console

`config.txt` is not as the app wrote it, or cannot be read. Leave the console on. A damaged file can stop the next start.

1. Press the button for "Undo". It writes the file of before again.
2. If the undo stops too, close the app and open VitaShell, folder `ur0:tai`.
3. Rename `config.txt` to `config-bad.txt`.
4. Rename the backup to `config.txt`. The screen names it: `config-DATE-TIME.txt`.
5. Open `config.txt` and see whether every line of before is there. Then restart.

## The app says that vita-setup-N.txt is damaged

That file says what the last install changed. Without it the app cannot undo that install, and it changes nothing.

1. In VitaShell, open `ur0:tai/config.txt` and see whether every line of before is there. If not, put the backup back as
   above.
2. Rename the `vita-setup-N.txt` that the screen names to `setup-bad.txt`.
3. Start Vita Setup again.

The plugins of that install stay. By hand: see [Everything by hand](#everything-by-hand).

## config.txt is missing or empty

A normal start can stop in the middle. A file with 0 bytes is as bad as no file, because taiHEN cannot load it.

1. Hold L at the start. taiHEN then does not look for the file.
2. In VitaShell, open `ur0:tai`. If there is an empty `config.txt`, rename it to `config-bad.txt`.
3. Rename the newest `config-DATE-TIME.txt` to `config.txt`.
4. Restart without L.

When an install of this app is on record, its "Undo" writes a missing or empty `config.txt` again.

## Vita Setup does not start

In VitaShell, with L held at the start of the console:

1. Open `ur0:tai`.
2. Find the newest `config-DATE-TIME.txt`. It is the `config.txt` of before the install.
3. Open `config.txt` in the editor of VitaShell. Remove the lines with `vitacompanion` and `vitastream`, or put a `#` in
   front of each.
4. Restart.

Never restart without a file named `config.txt` in that folder. A console without it can stop in the middle of its start.

## The PIN screen does not react

Too many plugins under `*main` use up the memory of the home screen. Start with L held, then undo the install or switch
off another plugin under `*main` with a `#`.

## The app says that the last run was cut

The power went off, or the app was closed, in the middle of an install or an undo. The screen shows what `config.txt`
holds now. If it says not to restart, see above.

- "Finish" goes on from the step where it stopped.
- "Undo" puts back what was there before.

## The app says that something else changed config.txt

Another app or a person changed the file after the install. The undo screen shows which lines go away and which come
back. The undo keeps the present file as `config-changed-DATE-TIME.txt`.

## Everything by hand

`vita-setup-1.txt` in `ur0:tai` names each file and the backup. Remove the new lines from `config.txt` first, restart,
and only then delete the files.

If VitaCompanion stays and vitastream goes, delete `ur0:tai/vitacompanion_usb.txt` too. Otherwise VitaCompanion takes the
cable for itself, and Content Manager cannot use it.
