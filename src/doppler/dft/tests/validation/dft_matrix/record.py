"""Record one full harness sweep into ``data/``, stamped with its identity.

Run from anywhere after the harness is built, naming the data file to write::

    make build BUILD_TARGET=validate_dft_matrix_certify
    python src/doppler/dft/tests/validation/dft_matrix/record.py \\
        aarch64-linux-full.csv

The sweep's ``# environment`` block then carries the identity the record
is filed under: architecture, logical processors, compiler and version, flags
(``native`` or ``portable``), the cpu model and the commit. The cpu model and
the commit are not read here by a second method: they come from
``run_stamp`` in ``docs/design/_record_blocks.py``, the same stamp a rod's
header is written from, and are handed to the harness as ``--cpu-model=`` and
``--commit=``. The file therefore says what it was measured on without naming
a host.

A sweep is refused when the tree is dirty, because the commit it names must
hold the code that produced it; and when the flags it reports disagree with
the file name (``native`` in the name needs a native build), because a
mislabelled sweep would be a record of the wrong machine.

Doctests
--------
The naming rule is the part that can be wrong silently, so it is checked on
its own:

>>> expected_flags("x86_64-linux-native-full.csv")
'native'
>>> expected_flags("x86_64-linux-portable-full.csv")
'portable'
>>> expected_flags("aarch64-linux-full.csv")
'portable'
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from doppler.tests._repo import build_dir, exe, repo_root

HERE = Path(__file__).resolve().parent
ROOT = repo_root(__file__)
HARNESS = exe(
    build_dir(__file__) / "native/validation/validate_dft_matrix_certify"
)
SOURCE = ROOT / "native/validation/dft_matrix_certify.c"

#: The largest Ly or Lx a committed sweep measures (the harness's
#: ``--max-side``). The 1024 x 1024 geometry stays in the harness for a run by
#: hand; at that size one aarch64 unit takes hours, so no committed sweep
#: includes it, and each sweep's environment block records the cap.
MAX_SIDE = 512

#: The three committed full sweeps this recorder may write.
SWEEPS = (
    "aarch64-linux-full.csv",
    "x86_64-linux-portable-full.csv",
    "x86_64-linux-native-full.csv",
)


def expected_flags(name: str) -> str:
    """The ``flags`` field a sweep file of this name must carry.

    A file named ``native`` is a ``-march=native`` build; every other file is a
    portable build. The rule is by name because the name is what the report
    labels the sweep by.

    Parameters
    ----------
    name : str
        The data file name, e.g. ``x86_64-linux-native-full.csv``.

    Returns
    -------
    str
        ``"native"`` or ``"portable"``.
    """
    return "native" if "native" in name else "portable"


def main(argv: list[str]) -> int:
    """Record one sweep and return the process exit status.

    Parameters
    ----------
    argv : list of str
        ``argv[1]`` is the data file name to write, one of ``SWEEPS``.

    Returns
    -------
    int
        0 on success; a message and exit status 2 when refused.
    """
    if len(argv) != 2 or argv[1] not in SWEEPS:
        print(f"usage: record.py {{{' | '.join(SWEEPS)}}}", file=sys.stderr)
        return 2
    name = argv[1]
    # The stamp refuses a missing or stale harness itself (run_stamp), so a
    # sweep is never recorded from a binary older than its source.
    sys.path.insert(0, str(ROOT / "docs" / "design"))
    from _record_blocks import run_stamp

    stamp = run_stamp(ROOT, HARNESS, SOURCE)
    if stamp["dirty"]:
        print(
            "record: refused, the tree is dirty; commit first so the sweep "
            "names a commit that holds its code",
            file=sys.stderr,
        )
        return 2
    # The harness writes straight into a .partial file, line-buffered, so a
    # sweep of hours can be watched with `tail -f` while it runs; the file is
    # renamed into place only after the run ends well and its flags agree.
    final = HERE / "data" / name
    partial = final.with_name(name + ".partial")
    with partial.open("w", encoding="utf-8") as fh:
        subprocess.run(
            [
                str(HARNESS),
                "--emit",
                f"--cpu-model={stamp['cpu_model']}",
                f"--commit={stamp['commit']}",
                f"--max-side={MAX_SIDE}",
            ],
            stdout=fh,
            text=True,
            check=True,
        )
    out = partial.read_text(encoding="utf-8")
    env = out.split("# environment\n", 1)[1].splitlines()[1].split(",")
    flags = env[5]
    if flags != expected_flags(name):
        print(
            f"record: refused, the harness reports flags {flags!r} but "
            f"{name} is a {expected_flags(name)} sweep; the run is left in "
            f"{partial.name}",
            file=sys.stderr,
        )
        return 2
    partial.replace(final)
    print(f"record: wrote data/{name} at {stamp['commit']} ({flags})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
