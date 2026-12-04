"""Verify a private Sloperina package directory before copying it to SD.

Pass a directory containing current.bin and its SHA-named .nsp file. No game
bytes are printed or copied by this tool.
"""
import argparse
import hashlib
from pathlib import Path
import struct

FILES = (
    ("main", 40373353, "b35ae2153feceacda5e9072322324b9a93bac3283fa572955b84b5878ad790b9"),
    ("main.npdm", 1828, "1991747d18bc9f3cdc0e5dc9e63ff00a0a28e557b5771bc5b2f4d1b104226096"),
    ("rtld", 10521, "ecc7520952255e5749fe01d8726ecdec1e6ef69845cfd95f113109f79432d803"),
    ("sdk", 7834834, "133e67916e46792d24cb0b628a10a8df293387f23ea7ffbdb3d4582c57a61268"),
    ("subsdk0", 533397, "0b63d94da127456f7ecc9cf598f9896e235c3645386866348cdee05097ae0160"),
    ("subsdk1", None, None),
)
BUILD_ID = bytes.fromhex("33fa6c2c23848282a77e8b88a0a93f4887c55920000000000000000000000000")


def verify(directory: Path) -> str:
    descriptor = (directory / "current.bin").read_bytes()
    if len(descriptor) != 160:
        raise ValueError("Invalid descriptor length")
    magic, version, size, module_size = struct.unpack_from("<8sIIQ", descriptor)
    if (magic, version, size) != (b"SLPUPD1\0", 1, 160) or descriptor[88:120] != BUILD_ID or any(descriptor[120:]):
        raise ValueError("Invalid descriptor")
    module_hash = descriptor[24:56].hex()
    package_hash = descriptor[56:88].hex()
    package = (directory / (package_hash + ".nsp")).read_bytes()
    if len(package) > 96 * 1024 * 1024 or hashlib.sha256(package).hexdigest() != package_hash:
        raise ValueError("Package hash or size mismatch")
    if package[:4] != b"PFS0" or struct.unpack_from("<I", package, 4)[0] != 6:
        raise ValueError("Invalid PFS0 header")
    data_start = 160 + struct.unpack_from("<I", package, 8)[0]
    if data_start > len(package):
        raise ValueError("Invalid string table")
    end = data_start
    for index, (name, expected_size, expected_hash) in enumerate(FILES):
        offset, size, name_offset, reserved = struct.unpack_from("<QQII", package, 16 + 24 * index)
        name_start = 160 + name_offset
        start = data_start + offset
        if reserved or name_start < 160 or name_start + len(name) + 1 > data_start:
            raise ValueError(f"Invalid {name} entry")
        if package[name_start:name_start+len(name)+1] != name.encode() + b"\0":
            raise ValueError(f"Invalid {name} name")
        if start < end or start-end > 15 or start % 16 or any(package[end:start]) or start+size > len(package):
            raise ValueError(f"Invalid {name} range")
        if size != (module_size if index == 5 else expected_size):
            raise ValueError(f"Invalid {name} size")
        digest = hashlib.sha256(package[start:start+size]).hexdigest()
        if digest != (module_hash if index == 5 else expected_hash):
            raise ValueError(f"Invalid {name} hash")
        end = start + size
    if end != len(package):
        raise ValueError("Unexpected trailing package data")
    return package_hash


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    print("Verified private package:", verify(args.directory))


if __name__ == "__main__":
    main()
