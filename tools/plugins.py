#!/usr/bin/env python3
"""The plugins inside the VPK, pinned in plugins.lock.json.

plugins.py fetch DIR     download the pinned files and check their SHA-256
plugins.py header        print the pins as C, for src/setup.h
plugins.py notice        print where the source of vitastream is, as its licence asks
plugins.py renew         ask GitHub for the newest releases and write the lock file
"""

import hashlib
import json
import sys
import urllib.request
from pathlib import Path

LOCK = Path(__file__).parent.parent / "plugins.lock.json"
# The order of `enum part` in src/config.h.
PARTS = {
	"vitacompanion_kernel.skprx": "vitacompanion",
	"vitacompanion.suprx": "vitacompanion",
	"vitastream.skprx": "vitastream",
}
# Before version 2.0, vitastream had the name of the project that it comes from.
OLD_NAMES = {"udcd_uvc.skprx": "vitastream.skprx"}
LICENCES = {"vitacompanion": "MIT", "vitastream": "GPL-3.0-only"}


def get(url: str) -> bytes:
	request = urllib.request.Request(url, headers={"User-Agent": "vita-setup"})
	with urllib.request.urlopen(request, timeout=60) as answer:
		return answer.read()


def fetch(folder: Path) -> None:
	folder.mkdir(parents=True, exist_ok=True)
	for plugin in json.loads(LOCK.read_text()).values():
		for name, pin in plugin["files"].items():
			file = folder / name
			if not (file.exists() and hashlib.sha256(file.read_bytes()).hexdigest() == pin["sha256"]):
				data = get(pin["url"])
				if hashlib.sha256(data).hexdigest() != pin["sha256"]:
					sys.exit(f"{pin['url']} has another SHA-256 than the lock file")
				file.write_bytes(data)


def header() -> None:
	lock = json.loads(LOCK.read_text())
	print('// From plugins.lock.json, by tools/plugins.py.\n#include "setup.h"\n\nconst struct pin pins[PARTS] = {')
	for name, plugin in PARTS.items():
		pin = lock[plugin]["files"][name]
		print(f'\t{{ "{lock[plugin]["version"]}", {pin["size"]}, "{pin["sha256"]}" }},')
	print("};\n\nconst struct older olders[] = {")
	count = 0
	for number, (name, plugin) in enumerate(PARTS.items()):
		for version, files in lock[plugin]["older"].items():
			if name in files:
				print(f'\t{{ {number}, "{version}", "{files[name]}" }},')
				count += 1
	print(f"}};\nconst int older_count = {count};")


def notice() -> None:
	plugin = json.loads(LOCK.read_text())["vitastream"]
	pin = plugin["files"]["vitastream.skprx"]
	print(f"""vitastream {plugin["version"]} is free software under the GNU General Public License, version 3: vitastream-gpl-3.0.txt.

plugins/vitastream.skprx is the unchanged file from
{pin["url"]}
SHA-256 {pin["sha256"]}

Its complete source:
{plugin["source"]}

The same source is attached to each release of Vita Setup:
https://github.com/MattFor/vita-setup/releases""")


def renew() -> None:
	lock = {}
	for plugin, licence in LICENCES.items():
		repo = f"https://api.github.com/repos/devnoname120/{plugin}"
		releases = [
			r for r in json.loads(get(f"{repo}/releases?per_page=100")) if not r["draft"] and not r["prerelease"]
		]
		newest, *before = releases
		names = [name for name, owner in PARTS.items() if owner == plugin]

		def pins(release: dict, names: list[str] = names) -> dict:
			found = {}
			for asset in release["assets"]:
				name = OLD_NAMES.get(asset["name"], asset["name"])
				if name in names:
					# Old releases have no digest.
					digest = (asset["digest"] or "").removeprefix("sha256:") or hashlib.sha256(
						get(asset["browser_download_url"])
					).hexdigest()
					found[name] = {
						"url": asset["browser_download_url"],
						"size": asset["size"],
						"sha256": digest,
					}
			return found

		files = pins(newest)
		if sorted(files) != sorted(names):
			sys.exit(f"{plugin} {newest['tag_name']} does not have the files {names}")
		commit = json.loads(get(f"{repo}/commits/{newest['tag_name']}"))["sha"]
		lock[plugin] = {
			"version": newest["tag_name"].removeprefix("v"),
			"licence": licence,
			"source": f"https://github.com/devnoname120/{plugin}/tree/{commit}",
			"files": files,
			"older": {
				r["tag_name"].removeprefix("v"): {name: pin["sha256"] for name, pin in pins(r).items()} for r in before
			},
		}
	LOCK.write_text(json.dumps(lock, indent=2) + "\n")
	print("Read the licences of both plugins again, and put new texts into licences/.")


if __name__ == "__main__":
	match sys.argv[1:]:
		case ["fetch", folder]:
			fetch(Path(folder))
		case ["header"]:
			header()
		case ["notice"]:
			notice()
		case ["renew"]:
			renew()
		case _:
			sys.exit(__doc__)
