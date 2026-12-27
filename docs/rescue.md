# Rescue

## The console does not start as usual

1. Hold the power button until the console is off. Take the USB cable out.
2. Hold L, press the power button, and keep L held until the home screen is there. taiHEN then loads no plugin.
3. Start Vita Setup, press SELECT and confirm the undo.
4. Restart without L.

On a PlayStation TV, L is the L1 button of the controller.

## Vita Setup does not start

In VitaShell, with L held at the start of the console:

1. Open `ur0:tai`.
2. Find the newest `config-DATE-TIME.txt`. It is the `config.txt` of before the install.
3. Open `config.txt` in the editor of VitaShell. Remove the lines with `vitacompanion` and `vitastream`, or put a `#` in
   front of each.
4. Restart.

Do not delete `config.txt` and do not rename it. A console without that file can stop in the middle of its start.

## The PIN screen does not react

Too many plugins under `*main` use up the memory of the home screen. Start with L held, then undo the install or switch
off another plugin under `*main` with a `#`.

## The app says that the last run was cut

The power went off, or the app was closed, in the middle of an install or an undo. taiHEN still loads every line of
before.

- "Finish" goes on from the step where it stopped.
- "Undo" puts back what was there before.

## The app says that something else changed config.txt

Another app or a person changed the file after the install. The undo screen shows which lines go away and which come
back. A copy of the present file is kept under a new date.

## Everything by hand

`vita-setup-1.txt` in `ur0:tai` names each file and the backup. Remove the new lines from `config.txt` first, restart,
and only then delete the files.
