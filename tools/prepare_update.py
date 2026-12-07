"""Stage the official Sloperina console assets and launcher update channel.

All inputs must be independently validated build outputs. Publish the files
and manifest in one Git commit. Never include game CodeFS files.
"""
import argparse
import hashlib
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
MAX = {"subsdk1": 16 * 1024 * 1024,
       "oot-1.0.0.ips": 4096, "oot-1.1.1.ips": 4096,
       "sloperina-gz.nro": 4 * 1024 * 1024}


def inspect(path: Path, name: str) -> tuple[int, str]:
    data = path.read_bytes()
    minimum = 9 if name.endswith(".ips") else 0x100
    if not minimum <= len(data) <= MAX[name]:
        raise ValueError(f"{name}: invalid size")
    if name.endswith(".nro"):
        valid = data[0x10:0x14] == b"NRO0"
    elif name.endswith(".ips"):
        valid = data.startswith(b"IPS32") and data.endswith(b"EEOF")
    else:
        valid = data[:4] == b"NSO0"
    if not valid:
        raise ValueError(f"{name}: invalid executable header")
    return len(data), hashlib.sha256(data).hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, type=int,
                        help="Monotonic version, e.g. 2026120401")
    parser.add_argument("--module", required=True, type=Path)
    parser.add_argument("--patch-100", required=True, type=Path)
    parser.add_argument("--patch-111", required=True, type=Path)
    parser.add_argument("--launcher", required=True, type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "updates/official",
                        help="Staging directory; defaults to the repository update channel")
    args = parser.parse_args()
    if args.version < 20261207030000:
        raise ValueError("Version must not precede the launcher's built-in version")
    inputs = {"subsdk1": args.module,
              "oot-1.0.0.ips": args.patch_100,
              "oot-1.1.1.ips": args.patch_111,
              "sloperina-gz.nro": args.launcher}
    metadata = {name: inspect(path, name) for name, path in inputs.items()}
    target = args.output.resolve()
    target.mkdir(parents=True, exist_ok=True)
    for name, path in inputs.items():
        if path.resolve() != (target / name).resolve():
            shutil.copyfile(path, target / name)
        if inspect(target / name, name) != metadata[name]:
            raise ValueError(f"{name}: copy verification failed")
    lines = ["SLOPERINA-OFFICIAL-1", f"version={args.version}"]
    for name, key in (("subsdk1", "module"),
                      ("oot-1.0.0.ips", "patch_100"),
                      ("oot-1.1.1.ips", "patch_111"),
                      ("sloperina-gz.nro", "launcher")):
        size, digest = metadata[name]
        lines += [f"{key}_size={size}", f"{key}_sha256={digest}"]
    (target / "stable.txt").write_text("\n".join(lines) + "\n", encoding="ascii")
    print(target / "stable.txt")


if __name__ == "__main__":
    main()
