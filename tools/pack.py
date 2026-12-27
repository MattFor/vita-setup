#!/usr/bin/env python3
"""Pack a VPK that has the same bytes on every machine: names in order, one date, no compression.

pack.py OUT.vpk NAME=FILE_OR_FOLDER...
"""

import sys
import zipfile
from pathlib import Path


def main() -> None:
	if len(sys.argv) < 3:
		sys.exit(__doc__)
	files = {}
	for pair in sys.argv[2:]:
		name, _, source = pair.partition("=")
		path = Path(source)
		if path.is_dir():
			files |= {f"{name}/{file.relative_to(path).as_posix()}": file for file in path.rglob("*") if file.is_file()}
		else:
			files[name] = path
	with zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_STORED) as vpk:
		for name in sorted(files):
			entry = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
			entry.create_system = 3
			entry.external_attr = 0o644 << 16
			vpk.writestr(entry, files[name].read_bytes())


if __name__ == "__main__":
	main()
