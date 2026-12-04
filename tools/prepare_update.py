"""Stage a public loader/Sloperina update without any game CodeFS files.

The three explicit inputs must be independently validated build outputs. This
tool creates the exact stable channel that the console launcher reads. Publish
all four files in one Git commit; SHA-256 rejects an interrupted or mixed push.
"""
import argparse
import hashlib
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
TARGET = ROOT / "updates"
MAX = {"hen-main": 4 * 1024 * 1024,
       "subsdk1": 16 * 1024 * 1024,
       "sloperina-test.nro": 4 * 1024 * 1024}


def inspect(path: Path, name: str) -> tuple[int, str]:
    data = path.read_bytes()
    if not 0x100 <= len(data) <= MAX[name]:
        raise ValueError(f"{name}: invalid size")
    if name.endswith(".nro"):
        valid = data[0x10:0x14] == b"NRO0"
    else:
        valid = data[:4] == b"NSO0"
    if not valid:
        raise ValueError(f"{name}: invalid executable header")
    return len(data), hashlib.sha256(data).hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, type=int,
                        help="Monotonic version, e.g. 2026120401")
    parser.add_argument("--hen", required=True, type=Path)
    parser.add_argument("--module", required=True, type=Path)
    parser.add_argument("--launcher", required=True, type=Path)
    args = parser.parse_args()
    if args.version <= 2026120400:
        raise ValueError("Version must exceed the launcher's built-in version")
    inputs = {"hen-main": args.hen, "subsdk1": args.module,
              "sloperina-test.nro": args.launcher}
    metadata = {name: inspect(path, name) for name, path in inputs.items()}
    TARGET.mkdir(exist_ok=True)
    for name, path in inputs.items():
        shutil.copyfile(path, TARGET / name)
        if inspect(TARGET / name, name) != metadata[name]:
            raise ValueError(f"{name}: copy verification failed")
    lines = ["SLOPERINA-UPDATE-1", f"version={args.version}"]
    for name, key in (("hen-main", "hen"), ("subsdk1", "module"),
                      ("sloperina-test.nro", "launcher")):
        size, digest = metadata[name]
        lines += [f"{key}_size={size}", f"{key}_sha256={digest}"]
    (TARGET / "stable.txt").write_text("\n".join(lines) + "\n", encoding="ascii")
    print(TARGET / "stable.txt")


if __name__ == "__main__":
    main()
