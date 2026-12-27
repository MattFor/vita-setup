#!/usr/bin/env python3
"""Compare the app's reader of config.txt with `vita check-config` of vita-driver, on random files.

check-config.py VITA CONFIG_LINES [COUNT]
"""

import json
import random
import subprocess
import sys
import tempfile
from pathlib import Path

LINES = [
	"*KERNEL",
	"*main",
	"*ALL",
	"*NPXS10015",
	"*PCSE00000",
	"* main ",
	"*!NPXS10016",
	"*Kernel",
	"*npxs10015",
	"*",
	"*main # comment",
	"*short",
	"*maïn",
	"# comment",
	"  # ur0:tai/vitacompanion.suprx",
	"",
	"   ",
	"ur0:tai/henkaku.suprx",
	"ur0:tai/storagemgr.skprx",
	"ur0:tai/vitacompanion.suprx",
	"ur0:/tai/vitacompanion_kernel.skprx",
	"UX0:TAI/OTHER.SUPRX",
	"ux0:data/é.suprx",
	"imc0:a.suprx",
	"xx0:tai/a.suprx",
	"ur0:tai\\a.suprx",
	"/ur0:tai/a.suprx",
	"tai/a.suprx",
	"ur0:tai/a.suprx # comment",
	"ur0:tai/a.txt",
	"ur0:tai/a.suprx ",
	"\tur0:tai/b.skprx",
	"ur0:tai/" + "x" * 241 + ".suprx",
	"ur0:tai/" + "x" * 242 + ".suprx",
	b"ur0:tai/\xff.suprx",
	b"# \xe9",
	b"ur0:tai/a\0.suprx",
]
ENDS = [b"\n"] * 6 + [b"\r\n"] * 2 + [b"\r", b""]


def bad_lines(vita: str, file: Path) -> tuple[list[int], bool]:
	"""The lines with an error, and whether the file as a whole has one."""
	out = subprocess.run([vita, "check-config", "--json", str(file)], capture_output=True, check=False).stdout
	errors = [found for found in json.loads(out)["findings"] if found["level"] == "error"]
	return sorted({found["line"] for found in errors if found["line"]}), bool(errors)


def main() -> None:
	vita, tool = sys.argv[1:3]
	count = int(sys.argv[3]) if len(sys.argv) > 3 else 500
	pick = random.Random(20261227)
	unclear = with_errors = 0
	with tempfile.TemporaryDirectory() as folder:
		old, new = Path(folder, "old.txt"), Path(folder, "new.txt")
		for turn in range(count):
			rare = 1 if turn % 2 else len(LINES)
			# Half of the files have few mistakes, so that a clean one occurs too.
			lines = [
				pick.choice(LINES if pick.randrange(8) < rare else LINES[:4] + LINES[17:19])
				for _ in range(pick.randrange(1, 14))
			]
			text = b"".join((line if isinstance(line, bytes) else line.encode()) + pick.choice(ENDS) for line in lines)
			old.write_bytes(text)
			said, *numbers = subprocess.run([tool, old, new], capture_output=True, check=True, text=True).stdout.split()
			theirs, any_error = bad_lines(vita, old)
			ours = sorted({int(number) for number in numbers})
			# The app reads no further after a line that ends the file for taiHEN; `vita` still checks the rest.
			if said == "unclear" and ours:
				theirs = [number for number in theirs if number <= ours[-1]]
			assert ours == theirs, (text, ours, theirs)
			if said == "unclear":
				unclear += 1
				assert any_error or b"*" not in text, text
				continue
			with_errors += bool(ours)
			after, _ = bad_lines(vita, new)
			assert after == ours, (text, after)
	assert unclear > count / 50 and with_errors > count / 10
	print(
		f"check-config: {count} files read as by vita-driver, {with_errors} of them with wrong lines, {unclear} refused"
	)


if __name__ == "__main__":
	main()
