"""Development tool, not a gate: each sabotage of shadow mode, or of its
seed check, must turn test_mpsk_receiver_core red.

Run from the repository root of a built tree, with nothing uncommitted. It
edits one file at a time, rebuilds the test, runs it and restores the file.
"""

import pathlib
import re
import subprocess

core = pathlib.Path("native/src/mpsk_receiver/mpsk_receiver_core.c")
hdr = pathlib.Path("native/tests/dp_indep_test.h")
EYE = "b.eye      = (double)b.attempt_lo + e.eye;"
PUSH = "      dp_timing_est_push (h->est, &lo, 1);\n"
CASES = [
    ("sign", core, EYE, "b.eye      = (double)b.attempt_lo - e.eye;"),
    (
        "eye one sample late",
        core,
        EYE,
        "b.eye      = (double)b.attempt_lo + e.eye + 1.0;",
    ),
    ("start index left out", core, EYE, "b.eye      = e.eye;"),
    (
        "eye in symbols",
        core,
        EYE,
        "b.eye      = (double)b.attempt_lo + e.eye / s->l.lo_sps;",
    ),
    (
        "sps for sps/2",
        core,
        "dp_timing_est_create_matched (s->l.lo_sps,",
        "dp_timing_est_create_matched (s->l.sps,",
    ),
    (
        "halfband delay added",
        core,
        EYE,
        "b.eye      = (double)b.attempt_lo + e.eye + (s->real ? 9.0 : 0.0);",
    ),
    (
        "index off by one input",
        core,
        "          b->attempt_lo = h->n_lo;\n",
        "          b->attempt_lo = h->n_lo + 1;\n",
    ),
    (
        "shadow steers the loop",
        core,
        PUSH,
        PUSH + "      s->l.timing.ctrl += 1e-12;\n",
    ),
    (
        "a sample skipped",
        core,
        PUSH,
        "      if (h->n_lo % 1000 != 0)\n  " + PUSH,
    ),
    (
        "a sample twice",
        core,
        PUSH,
        PUSH + "      if (h->n_lo % 1000 == 0)\n  " + PUSH,
    ),
    (
        "reset cuts nothing",
        core,
        "      shadow_restart (state, DP_MPSK_SHADOW_RX_RESET, &now);\n",
        "",
    ),
    (
        "restore cuts nothing",
        core,
        "    shadow_restart (s, DP_MPSK_SHADOW_RESTORE, &now);\n",
        "    ;\n",
    ),
    ("dropped not counted", core, "    h->dropped++;\n", "    ;\n"),
    (
        "non-finite not counted",
        core,
        "b->nonfinite += !(",
        "b->nonfinite += 0 * !(",
    ),
    ("seed check only equal", hdr, "k <= 3u", "k <= 0u"),
]
for name, f, old, new in CASES:
    src = f.read_text()
    assert src.count(old) == 1, (name, src.count(old))
    f.write_text(src.replace(old, new))
    try:
        b = subprocess.run(
            "make build BUILD_TARGET=test_mpsk_receiver_core",
            shell=True,
            capture_output=True,
            text=True,
        )
        if b.returncode:
            print(f"{name}: BUILD FAILED (not a verdict)")
            continue
        t = next(
            p
            for p in pathlib.Path("build").rglob("test_mpsk_receiver_core")
            if p.is_file()
        )
        r = subprocess.run(
            [str(t)], capture_output=True, text=True, timeout=600
        )
        fails = [
            ln for ln in (r.stdout + r.stderr).splitlines() if "FAIL" in ln
        ]
        kinds = sorted(
            {
                re.sub(r".*test_mpsk_receiver_core\.c:\d+:?\s*", "", ln)
                for ln in fails
            }
        )
        print(
            f"{name}: exit {r.returncode}, {len(fails)} FAIL lines; {kinds}",
            flush=True,
        )
    finally:
        f.write_text(src)
