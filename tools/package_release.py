"""Package the public SD files for v0.5.0. Never include game CodeFS files."""
from pathlib import Path
import hashlib
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
NAME = "sloperina-stock-kaihen-v0.5.0.zip"
FILES = {
    "kaihen/sloperina-gz/subsdk1": ROOT / "updates/official/subsdk1",
    "kaihen/sloperina-gz/oot-1.0.0.ips": ROOT / "updates/official/oot-1.0.0.ips",
    "kaihen/sloperina-gz/oot-1.1.1.ips": ROOT / "updates/official/oot-1.1.1.ips",
    "switch/sloperina-gz.nro": ROOT / "updates/official/sloperina-gz.nro",
    "README.md": ROOT / "README.md",
    "LICENSE": ROOT / "LICENSE",
    "SLOPERINA-LICENSE": ROOT / "SLOPERINA-LICENSE",
    "UPDATE-MANIFEST.txt": ROOT / "updates/official/stable.txt",
    "SLOPERINA-SOURCE.txt": ROOT / "updates/official/source.txt",
}
EXPECTED = {
    "kaihen/sloperina-gz/subsdk1": "6257fba6ec3db47ecbc9c89f708f52bb587dba8cabf850271f8f61b12c23dd26",
    "kaihen/sloperina-gz/oot-1.0.0.ips": "276118a197786cf207e90c11a5c64c163013072cad9a58139268eb05d8cbb217",
    "kaihen/sloperina-gz/oot-1.1.1.ips": "cd415c42d723c5566aae0baafe731dee3cbf93a1f78f46f9c0df01cc2aa8c7c8",
}


def main() -> None:
    manifest = (ROOT / "updates/official/stable.txt").read_text(encoding="ascii")
    if "version=20261207030000\n" not in manifest:
        raise ValueError("Update manifest has the wrong release version")
    for name, path in FILES.items():
        data = path.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if name in EXPECTED and digest != EXPECTED[name]:
            raise ValueError(f"Unexpected public artifact: {name}")
        key = {"kaihen/sloperina-gz/subsdk1": "module",
               "kaihen/sloperina-gz/oot-1.0.0.ips": "patch_100",
               "kaihen/sloperina-gz/oot-1.1.1.ips": "patch_111",
               "switch/sloperina-gz.nro": "launcher"}.get(name)
        if key and (f"{key}_size={len(data)}\n" not in manifest or
                    f"{key}_sha256={digest}\n" not in manifest):
            raise ValueError(f"Manifest differs: {name}")
    DIST.mkdir(exist_ok=True)
    destination = DIST / NAME
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED) as out:
        for name, path in FILES.items():
            out.write(path, name)
    with zipfile.ZipFile(destination) as check:
        if set(check.namelist()) != set(FILES):
            raise ValueError("ZIP contents changed")
        for name, path in FILES.items():
            if check.read(name) != path.read_bytes():
                raise ValueError(f"ZIP readback differs: {name}")
    print(destination)
    print("SHA-256:", hashlib.sha256(destination.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
