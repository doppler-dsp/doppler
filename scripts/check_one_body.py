#!/usr/bin/env python3
"""Gate: every function a byte-equality test relies on is one compiled body.

The correlator's equivalence tests hold two call paths to the same bytes:
the 1-D flavor against the 2-D one at one row, a batch's maps against a
fresh object's, the delay-Doppler map's rows against the bank's. Both paths
run the same C source, but a plain ``static`` function is inlined into each
caller, and the compiler optimizes every copy on its own. Under
``-ffast-math`` two copies of one multiply-add need not round alike: GCC 13
on AArch64 fused them differently (#2831), and GCC 16 at ``-march=native``
with AVX-512 gave two copies of one accumulate different vector epilogues,
so at odd lengths the twins differed in the last bits (#3782). The fix both
times was one compiled body, which every caller then runs: ``DP_ONE_BODY``
(noinline, noclone; ``native/inc/doppler/dp_one_body_private.h``).

A tracking loop gives the same bytes with telemetry attached and without,
because it has one loop for both (docs/design/telemetry.md). Listed here, that
loop cannot be compiled a second time for a watched caller, on any machine.
``SymbolSync`` and ``RateSync`` cannot be listed: their detector is a
compile-time argument, so each has one copy of the loop for each detector, by
design. ``test_tlm_changes_nothing.py`` alone holds those, and a second copy
need not differ on every machine (GCC on AArch64 differed where GCC on x86-64
and clang did not), so CI runs that file on both.

``ONE_BODY`` below is the ONE declaration of which functions need it, each
with the test that relies on it; the tests' comments point here. The gate
fails when a listed function is not defined in its file, so a rename
cannot leave a stale entry that checks nothing, and when a listed function's
definition does not carry ``DP_ONE_BODY`` on the line before its name
(GNU style puts the return type there).

What this cannot see is a function nobody listed. A native build's
vectorizer report finds those; that gate needs a native build, and it is
tracked with the suite's native home (#3832).

Usage:  python3 scripts/check_one_body.py [--root DIR]
Exit 0 when every listed function is defined and carries the attribute.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

#: The attribute macro a listed definition must carry.
MACRO = "DP_ONE_BODY"

_CORR = "native/src/correlator/correlator_core.c"
_WATCHED = "test_tlm_changes_nothing.py"

#: File -> function -> the test that holds its callers to the same bytes.
ONE_BODY: dict[str, dict[str, str]] = {
    _CORR: {
        "corr2d_row": "test_corr_equiv.c, test_detector_equiv.c",
        "corr2d_dd_row": "test_correlator_core.c _test_row_groups_dd",
        "corr2d_group": "test_correlator_core.c _test_row_groups",
        "corr2d_general_frame": "test_correlator_core.c _test_batch",
    },
    "native/src/mpsk_receiver/mpsk_receiver_core.c": {
        "mpsk_rx_run_at": "test_mpsk_receiver_core.c",
        "mpsk_rx_run_complex": "test_mpsk_receiver_core.c",
        "mpsk_rx_run_real": "test_mpsk_receiver_core.c",
    },
    "native/src/costas/costas_core.c": {"costas_run": _WATCHED},
    "native/src/dll/dll_core.c": {"dll_run": _WATCHED},
    "native/src/despreader/despreader_core.c": {"process_run": _WATCHED},
}


def problems(root: Path) -> list[str]:
    """Every listed function that is missing or not one body.

    A definition is a line that starts with the function's name and an
    opening parenthesis (GNU style: the name at column 0, the return type
    and any attribute on the line before). A call or a prototype is indented
    or follows its return type on one line, so neither matches.
    """
    found: list[str] = []
    for source, functions in ONE_BODY.items():
        lines = (root / source).read_text(encoding="utf-8").splitlines()
        for name, test in functions.items():
            head = re.compile(rf"^{re.escape(name)} \(")
            at = [i for i, line in enumerate(lines) if head.match(line)]
            if len(at) != 1:
                found.append(
                    f"{source}: {name} is listed (held by {test}) but is "
                    f"defined {len(at)} times, not once"
                )
                continue
            i = at[0]
            if i == 0 or MACRO not in lines[i - 1]:
                found.append(
                    f"{source}:{i + 1}: {name} does not carry {MACRO} "
                    f"(held by {test})"
                )
    return found


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parent.parent,
        help="checkout to scan (default: this one)",
    )
    root = ap.parse_args(argv).root
    found = problems(root)
    if not found:
        print(
            f"one-body: {sum(map(len, ONE_BODY.values()))} function(s) the "
            f"equality tests rely on, each one compiled body ({MACRO})"
        )
        return 0
    print("one-body: a byte-equality test relies on these --")
    for line in found:
        print(f"  {line}")
    print(
        f"  Mark the definition {MACRO} static ..., or, if the function was\n"
        f"  renamed or removed, update ONE_BODY in scripts/check_one_body.py\n"
        f"  (#3782)."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())
