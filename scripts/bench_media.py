#!/usr/bin/env python3
"""The two folders a file benchmark writes to: one in memory, one on disk.

Writing a file costs about three times as much on a disk filesystem as in
memory, so a row that writes one says which it measured, and the label must
be true (#4129). This file is the one place that chooses the two folders,
for the C and the Python benchmarks alike:

- the root ``conftest.py`` calls `folder` for its ``bench_media`` fixture;
- the Makefile passes both to the C benchmarks through the environment
  (``--env``), and ``native/benchmarks/bench_media.h`` reads them there.

A folder is offered only when the kernel says it is what its label says
(`refusal`): the filesystem type comes from ``/proc/self/mountinfo``, and a
type this file does not know is refused, never guessed at. Without a proven
folder the rows are skipped, not measured under the label. A release run
(`scripts/bench_interleaved.py`) asks `problems` before it builds, and stops.

``DOPPLER_BENCH_MEMORY_DIR`` and ``DOPPLER_BENCH_DISK_DIR`` name other
folders to use. They are checked like the defaults.

"Disk" means a disk FILESYSTEM. A write goes through the system's cache and
nothing forces it out to the device, as a program that writes a file sees it.

Usage:  python3 scripts/bench_media.py [--env]
"""

from __future__ import annotations

import argparse
import os
import re
import shlex
import shutil
import sys

#: Per medium: the variable that names another folder, and the default.
#: ``/var/tmp`` and not ``/tmp``, which many systems keep in memory; in the
#: bench image it is on the container's disk layer, where ``/tmp`` is too,
#: so the disk rows continue what v0.90.0 to v0.93.0 measured.
MEDIA = {
    "memory": ("DOPPLER_BENCH_MEMORY_DIR", "/dev/shm"),
    "disk": ("DOPPLER_BENCH_DISK_DIR", "/var/tmp"),
}

#: The filesystem types each label may stand for. ``overlay`` is a
#: container's own layer. That its files live on the host's disk is assumed:
#: the container cannot see what the layer is stored on.
KINDS = {
    "memory": {"tmpfs", "ramfs"},
    "disk": {"btrfs", "ext2", "ext3", "ext4", "f2fs", "overlay", "xfs", "zfs"},
}

#: Free space a folder must have. The event log's timed loop appends to one
#: file for as long as it is timed, a few hundred MB; a container's default
#: ``/dev/shm`` is 64 MB, which fills mid-run.
MIN_FREE = 1 << 30


def mount_type(path: str, mountinfo: str) -> str | None:
    """The filesystem type ``path`` is on, from ``mountinfo``'s text.

    The longest mount point that holds the path wins, and the last of equal
    ones, which is the one mounted on top. None when no line matches.

    >>> info = (
    ...     "1 0 0:1 / / rw - overlay overlay rw\\n"
    ...     "2 1 0:2 / /dev/shm rw,nosuid shared:3 - tmpfs shm rw\\n"
    ... )
    >>> mount_type("/dev/shm/x", info), mount_type("/dev/shmx", info)
    ('tmpfs', 'overlay')

    A disk mounted over memory at one point:

    >>> two = "1 0 0:1 / /m rw - tmpfs a rw\\n2 1 0:2 / /m rw - ext4 b rw\\n"
    >>> mount_type("/m/x", two)
    'ext4'
    """
    best, kind = -1, None
    for line in mountinfo.splitlines():
        left, sep, right = line.partition(" - ")
        fields = left.split()
        if not sep or len(fields) < 5 or not right.split():
            continue
        # The kernel writes a space in a mount point as \040.
        at = re.sub(
            r"\\([0-7]{3})", lambda m: chr(int(m.group(1), 8)), fields[4]
        )
        inside = path == at or path.startswith(at.rstrip("/") + "/")
        if inside and len(at) >= best:
            best, kind = len(at), right.split()[0]
    return kind


def _mountinfo() -> str:
    """This process's mount table; empty where the system has none."""
    try:
        with open("/proc/self/mountinfo", encoding="utf-8") as fh:
            return fh.read()
    except OSError:
        return ""


def refusal(
    medium: str,
    path: str,
    mountinfo: str | None = None,
    need: int = MIN_FREE,
) -> str | None:
    """Why ``path`` may not be measured as ``medium``, or None if it may.

    >>> import tempfile
    >>> d = tempfile.mkdtemp()
    >>> on_disk = "1 0 0:1 / / rw - ext4 /dev/sda rw\\n"
    >>> refusal("memory", d, on_disk).replace(d, "D")
    'memory folder `D` is on ext4, which is not memory'
    >>> refusal("disk", d, on_disk, need=0) is None
    True
    >>> os.rmdir(d)
    """
    if not os.path.isdir(path):
        return f"{medium} folder `{path}` does not exist"
    if not os.access(path, os.W_OK | os.X_OK):
        return f"{medium} folder `{path}` is not writable"
    text = _mountinfo() if mountinfo is None else mountinfo
    kind = mount_type(os.path.realpath(path), text)
    if kind is None:
        return (
            f"{medium} folder `{path}`: this system does not say what "
            "filesystem it is on, so its label cannot be checked"
        )
    if kind not in KINDS[medium]:
        return f"{medium} folder `{path}` is on {kind}, which is not {medium}"
    free = shutil.disk_usage(path).free
    if free < need:
        return (
            f"{medium} folder `{path}` has {free >> 20} MB free and a run "
            f"needs {need >> 20} MB"
        )
    return None


def folder(medium: str) -> tuple:
    """``(path, None)`` for a proven folder, else ``(None, why not)``."""
    var, default = MEDIA[medium]
    path = os.environ.get(var) or default
    why = refusal(medium, path)
    if why:
        return None, f"{why} (set {var} to another folder)"
    return path, None


def problems() -> list[str]:
    """Why each medium that has no proven folder has none."""
    return [why for _, why in map(folder, MEDIA) if why]


def main(argv: list | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--env",
        action="store_true",
        help="print shell exports; a refused folder is exported empty, so "
        "a value inherited from the caller never reaches a benchmark "
        "unchecked",
    )
    args = ap.parse_args(argv)
    bad = 0
    for medium, (var, _) in MEDIA.items():
        path, why = folder(medium)
        if why:
            bad += 1
            print(f"bench-media: {why}", file=sys.stderr)
        if args.env:
            print(f"export {var}={shlex.quote(path or '')}")
        elif path:
            print(f"bench-media: {medium} is {path}")
    return 1 if bad and not args.env else 0


if __name__ == "__main__":
    sys.exit(main())
