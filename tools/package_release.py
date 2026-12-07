"""Package the public SD files for v0.3.0. Never include game CodeFS files."""
from pathlib import Path
import hashlib
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
NAME = "sloperina-stock-kaihen-v0.3.0.zip"
FILES = {
    "kaihen/plugins/sloperina-loader.nso": ROOT / "updates/sloperina-loader.nso",
    "kaihen/sloperina-gz/subsdk1": ROOT / "updates/subsdk1",
    "kaihen/sloperina-gz/oot-1.0.0.ips": ROOT / "launcher/assets/oot-1.0.0.ips",
    "kaihen/sloperina-gz/oot-1.1.1.ips": ROOT / "launcher/assets/oot-1.1.1.ips",
    "switch/sloperina-gz.nro": ROOT / "updates/sloperina-gz.nro",
    "README.md": ROOT / "README.md",
    "LICENSE": ROOT / "LICENSE",
}
EXPECTED = {
    "kaihen/sloperina-gz/subsdk1": "790c8a3babbc46f95f6cd0af577be44c8376900ae32d88aa2b39fbc26b3550e3",
    "kaihen/sloperina-gz/oot-1.0.0.ips": "32ea32ea443932602645930ee398b68d023eb21ba34f003fd7c5ef515ace3b3a",
    "kaihen/sloperina-gz/oot-1.1.1.ips": "45592265b2e5c834228b784f64150d0fad38c1315bd2f36c50f9f8e3e1f4a3de",
}


def main() -> None:
    manifest = (ROOT / "updates/stable.txt").read_text(encoding="ascii")
    if "version=2026120701\n" not in manifest:
        raise ValueError("Update manifest has the wrong release version")
    for name, path in FILES.items():
        data = path.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if name in EXPECTED and digest != EXPECTED[name]:
            raise ValueError(f"Unexpected public artifact: {name}")
        key = {"kaihen/plugins/sloperina-loader.nso": "plugin",
               "kaihen/sloperina-gz/subsdk1": "module",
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
