"""Copy the latest official Sloperina console artifact into the update feed.

This downloads public release files only. Game CodeFS files never enter the
repository. The launcher rebuilds its private package on the console.
"""
import argparse
from datetime import datetime, timezone
from io import BytesIO
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
from urllib.request import Request, urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
TARGET = ROOT / "updates" / "official"
API = "https://api.github.com/repos/PracticeROM/sloperina/releases/latest"
USER_AGENT = "ns2jb-gz-loader-official-sync"


def get(url: str, limit: int) -> bytes:
    with urlopen(Request(url, headers={"User-Agent": USER_AGENT}), timeout=30) as response:
        data = response.read(limit + 1)
    if len(data) > limit:
        raise ValueError(f"Download exceeds {limit} bytes: {url}")
    return data


def official_release() -> tuple[str, str, bytes]:
    release = json.loads(get(API, 256 * 1024))
    tag = release["tag_name"]
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag):
        raise ValueError(f"Unexpected Sloperina release tag: {tag}")
    name = f"sloperinaGZ-{tag[1:]}.zip"
    assets = [asset for asset in release["assets"] if asset["name"] == name]
    if len(assets) != 1:
        raise ValueError(f"Official release does not have exactly one {name}")
    url = assets[0]["browser_download_url"]
    if url != f"https://github.com/PracticeROM/sloperina/releases/download/{tag}/{name}":
        raise ValueError("Unexpected official release asset URL")
    archive = get(url, 20 * 1024 * 1024)
    digest = assets[0].get("digest")
    if digest and digest != f"sha256:{hashlib.sha256(archive).hexdigest()}":
        raise ValueError("Official release asset digest mismatch")
    return tag, url, archive


def unpack(tag: str, archive: bytes) -> dict[str, bytes]:
    prefix = f"sloperinaGZ-{tag[1:]}/"
    names = {
        "subsdk1": prefix + "files/console/exefs/subsdk1",
        "oot-1.0.0.ips": prefix + "files/console/exefs/33FA6C2C23848282A77E8B88A0A93F4887C55920.ips",
        "oot-1.1.1.ips": prefix + "files/console/exefs/E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348.ips",
        "SLOPERINA-LICENSE": prefix + "LICENSE",
    }
    with ZipFile(BytesIO(archive)) as zipped:
        if len(zipped.namelist()) != len(set(zipped.namelist())):
            raise ValueError("Duplicate ZIP entry")
        files = {name: zipped.read(path) for name, path in names.items()}
    module = files["subsdk1"]
    if not 0x100 <= len(module) <= 16 * 1024 * 1024 or not module.startswith(b"NSO0"):
        raise ValueError("Invalid official console module")
    for name in ("oot-1.0.0.ips", "oot-1.1.1.ips"):
        patch = files[name]
        if not 9 <= len(patch) <= 4096 or not patch.startswith(b"IPS32") or not patch.endswith(b"EEOF"):
            raise ValueError(f"Invalid official console patch: {name}")
    return files


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zip", type=Path, help="Use a local official release ZIP")
    parser.add_argument("--tag", help="Tag corresponding to --zip")
    args = parser.parse_args()
    if bool(args.zip) != bool(args.tag):
        parser.error("--zip and --tag must be supplied together")
    if args.zip:
        tag = args.tag
        archive = args.zip.read_bytes()
        url = f"https://github.com/PracticeROM/sloperina/releases/tag/{tag}"
    else:
        tag, url, archive = official_release()
    if not re.fullmatch(r"v\d+\.\d+\.\d+", tag):
        raise ValueError("Invalid release tag")
    files = unpack(tag, archive)
    source = f"tag={tag}\nurl={url}\nzip_sha256={hashlib.sha256(archive).hexdigest()}\n"
    source_path = TARGET / "source.txt"
    if source_path.exists() and source_path.read_text(encoding="ascii") == source:
        print(f"Already synced {tag}")
        return
    TARGET.mkdir(parents=True, exist_ok=True)
    for name in ("subsdk1", "oot-1.0.0.ips", "oot-1.1.1.ips"):
        (TARGET / name).write_bytes(files[name])
    (ROOT / "SLOPERINA-LICENSE").write_bytes(files["SLOPERINA-LICENSE"])
    prior = 20261207029999
    manifest = TARGET / "stable.txt"
    if manifest.exists():
        for line in manifest.read_text(encoding="ascii").splitlines():
            if line.startswith("version="):
                prior = int(line.partition("=")[2])
                break
    version = max(int(datetime.now(timezone.utc).strftime("%Y%m%d%H%M%S")), prior + 1,
                  20261207030000)
    subprocess.run([
        sys.executable, str(ROOT / "tools" / "prepare_update.py"),
        "--version", str(version), "--module", str(TARGET / "subsdk1"),
        "--patch-100", str(TARGET / "oot-1.0.0.ips"),
        "--patch-111", str(TARGET / "oot-1.1.1.ips"),
        "--launcher", str(TARGET / "sloperina-gz.nro"),
    ], check=True)
    source_path.write_text(source, encoding="ascii")
    print(f"Synced official Sloperina {tag}")


if __name__ == "__main__":
    main()
