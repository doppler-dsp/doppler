#!/usr/bin/env python3
"""Gate: every Windows binary in an install is for the machine it is named for.

One Windows machine builds for x64 and for ARM64, and the archive's name comes
from what make was asked for. A build tree configured for the other one, or a
compiler that targets its own architecture, would fill an archive called
``windows-arm64`` with x64 binaries. A consumer sees that at their link or at
their first run, after the archive is public.

A DLL or an executable says its machine in its header, so that is read: the
offset of the PE header is at byte 0x3C, and two bytes after its signature
is the machine.

Not read: static libraries. And by the PE format a linked ARM64EC image gives
x64 as its machine, so one would pass as ``windows-x86_64``; that is not
measured, and nothing in doppler's build asks for EC.

Usage:  python3 scripts/check_pe_machine.py <prefix> windows-<arch>
        Exit 1 if a .dll or .exe under the prefix is for another machine, is
        no PE file, or if there is none -- a gate with nothing to read has
        not passed.

Standard library only: it runs in C-only jobs that never set up uv.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

#: IMAGE_FILE_MACHINE_* for each architecture an archive is named for.
MACHINES = {
    "windows-x86_64": 0x8664,
    "windows-arm64": 0xAA64,
    "windows-x86": 0x014C,
}


def machine(data: bytes) -> int | None:
    """The machine a PE file is for, or None when it is no PE file.

    Examples
    --------
    >>> pe = b"MZ".ljust(0x3C, b"\\0") + struct.pack("<I", 0x40)
    >>> hex(machine(pe + b"PE\\0\\0" + struct.pack("<H", 0xAA64)))
    '0xaa64'
    >>> machine(b"MZ") is None
    True
    """
    if len(data) < 0x40 or data[:2] != b"MZ":
        return None
    (at,) = struct.unpack_from("<I", data, 0x3C)
    if data[at : at + 4] != b"PE\0\0" or len(data) < at + 6:
        return None
    return int(struct.unpack_from("<H", data, at + 4)[0])


def main(argv: list[str]) -> int:
    if len(argv) != 2 or argv[1] not in MACHINES:
        print(f"usage: check_pe_machine.py <prefix> {'|'.join(MACHINES)}")
        return 2
    root, platform = Path(argv[0]), argv[1]
    found = sorted(
        p for p in root.rglob("*") if p.suffix.lower() in {".dll", ".exe"}
    )
    if not found:
        print(f"check_pe_machine: no .dll or .exe under {root}")
        return 1
    names = {m: name for name, m in MACHINES.items()}
    bad = 0
    for path in found:
        got = machine(path.read_bytes())
        if got != MACHINES[platform]:
            bad += 1
            what = "no PE file" if got is None else names.get(got, hex(got))
            print(
                f"check_pe_machine: {path.relative_to(root).as_posix()} is "
                f"{what}, not {platform}"
            )
    if not bad:
        print(f"check_pe_machine: OK -- {len(found)} binaries, {platform}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
