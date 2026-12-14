"""Stage a Citron Spoofer release for citron.lol.

Copies the built exe into the website's public directory as CitronSpoofer.exe and writes
citron_spoofer_update.json beside it: the manifest the in-app updater and the site's download button
both read. The version comes from include/citron/version.h, and the sha256 is taken over exactly the
bytes copied, which is what the updater checks the download against.

Bump kVersion (and kVersionName) first: an installed copy only takes a release whose version is
higher than its own. Build with SPOOF_OFFICIAL=1 ./build_mingw.sh, or this refuses the exe.

    python tools/publish.py --site-dir <website checkout>/apps/website/public
"""
import argparse
import hashlib
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
URL = "https://citron.lol/CitronSpoofer.exe"
# The VERSIONINFO "Comments" value citron.rc adds under CITRON_OFFICIAL_BUILD (resource strings are UTF-16).
OFFICIAL_MARKER = "Official citron.lol build".encode("utf-16-le")


def read_version():
    text = (ROOT / "include" / "citron" / "version.h").read_text(encoding="utf-8")
    number = re.search(r"\bkVersion\s*=\s*(\d+)\s*;", text)
    name = re.search(r'\bkVersionName\s*=\s*"([^"]+)"', text)
    if not number or not name:
        sys.exit("version.h: kVersion / kVersionName not found")
    return int(number.group(1)), name.group(1)


def main():
    parser = argparse.ArgumentParser(description="Stage a Citron Spoofer release for citron.lol.")
    parser.add_argument("--site-dir", required=True, type=pathlib.Path,
                        help="apps/website/public of a citron.lol website checkout")
    parser.add_argument("--exe", type=pathlib.Path, default=ROOT / "build" / "CitronSpoofer.exe")
    args = parser.parse_args()

    if not args.site_dir.is_dir():
        sys.exit(f"not a directory: {args.site_dir}")
    data = args.exe.read_bytes()
    # The updater refuses anything under 1 MiB as an error page or a cut-off transfer, so refuse to
    # publish one here too, rather than ship a manifest every installed copy will reject.
    if len(data) < 1 << 20:
        sys.exit(f"{args.exe} is {len(data)} bytes, too small to be a real build")
    # A build without SPOOF_OFFICIAL=1 starts with auto update off, so publishing one would leave every
    # copy that installs it no longer updating itself. citron.rc writes this marker into official builds.
    if OFFICIAL_MARKER not in data:
        sys.exit(f"{args.exe} is not an official build: rebuild with SPOOF_OFFICIAL=1 ./build_mingw.sh")

    version, name = read_version()
    manifest = {
        "version": version,
        "versionName": name,
        "sha256": hashlib.sha256(data).hexdigest(),
        "url": URL,
    }
    (args.site_dir / "CitronSpoofer.exe").write_bytes(data)
    (args.site_dir / "citron_spoofer_update.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"staged {name} ({version}), {len(data)} bytes, sha256 {manifest['sha256']}")


if __name__ == "__main__":
    main()
