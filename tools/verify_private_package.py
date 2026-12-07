"""Verify a private Sloperina package directory before copying it to SD.

Pass a directory containing current.bin and its SHA-named .nsp file. No game
bytes are printed or copied by this tool.
"""
import argparse
import hashlib
from pathlib import Path
import struct

PROFILES = {
    bytes.fromhex("33fa6c2c23848282a77e8b88a0a93f4887c55920000000000000000000000000"): (
        ("main", None, None),
        ("main.npdm", 1828, "1991747d18bc9f3cdc0e5dc9e63ff00a0a28e557b5771bc5b2f4d1b104226096"),
        ("rtld", 10521, "ecc7520952255e5749fe01d8726ecdec1e6ef69845cfd95f113109f79432d803"),
        ("sdk", 7834834, "133e67916e46792d24cb0b628a10a8df293387f23ea7ffbdb3d4582c57a61268"),
        ("subsdk0", 533397, "0b63d94da127456f7ecc9cf598f9896e235c3645386866348cdee05097ae0160"),
        ("subsdk1", None, None),
    ),
    bytes.fromhex("e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348000000000000000000000000"): (
        ("main", None, None),
        ("main.npdm", 1828, "94c154d83cbaca00d092958cc2b3a0494d7308fe49de8cb33ece7e9e67303ea7"),
        ("rtld", 10524, "219f25ef4a64a704e86dacfeb25d9e8977045f2145e629268b94baf34d5e0bbe"),
        ("sdk", 7833714, "d25b868a051fedd4c8d5f1055a4330586d36e82fbe49587ab1ed2350a7a43ce2"),
        ("subsdk0", 533396, "0d32c4bdbcfcfa1c4110c37eff18eaf70061a55090b7fedc741a2e37224065ba"),
        ("subsdk1", None, None),
    ),
}


def verify(directory: Path) -> str:
    descriptor = (directory / "current.bin").read_bytes()
    if len(descriptor) != 160:
        raise ValueError("Invalid descriptor length")
    magic, version, size, module_size = struct.unpack_from("<8sIIQ", descriptor)
    files = PROFILES.get(descriptor[88:120])
    if ((magic, version, size) != (b"SLPUPD1\0", 1, 160) or files is None or
            not any(descriptor[120:152]) or any(descriptor[152:])):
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
    for index, (name, expected_size, expected_hash) in enumerate(files):
        offset, size, name_offset, reserved = struct.unpack_from("<QQII", package, 16 + 24 * index)
        name_start = 160 + name_offset
        start = data_start + offset
        if reserved or name_start < 160 or name_start + len(name) + 1 > data_start:
            raise ValueError(f"Invalid {name} entry")
        if package[name_start:name_start+len(name)+1] != name.encode() + b"\0":
            raise ValueError(f"Invalid {name} name")
        if start < end or start-end > 15 or start % 16 or any(package[end:start]) or start+size > len(package):
            raise ValueError(f"Invalid {name} range")
        if index == 5 and size != module_size:
            raise ValueError(f"Invalid {name} size")
        if index != 5 and expected_size is not None and size != expected_size:
            raise ValueError(f"Invalid {name} size")
        digest = hashlib.sha256(package[start:start+size]).hexdigest()
        if index == 0:
            if (size < 0x100 or package[start:start+4] != b"NSO0" or
                    package[start+0x40:start+0x60] != descriptor[88:120]):
                raise ValueError("Invalid patched main header")
        elif digest != (module_hash if index == 5 else expected_hash):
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
