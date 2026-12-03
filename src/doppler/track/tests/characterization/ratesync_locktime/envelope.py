"""Re-run a saved lock-time sweep's draws and keep the loop filter output.

    python envelope.py <sweep folder>

The counted sweep's `draws.csv` has each draw's lock time but not the loop
filter's output. This runs the SAME draws again (the C program's `--envelope`
mode: the same function, seeds and scoring as `--draws`) and accumulates, per
output and per group, the count, minimum, maximum and sum of the loop filter
output in ppm of the symbol rate (`loop.ctrl / term_rate`, the
proportional-plus-integral output). It then PROVES it is the same draws: every
draw line it prints must equal the line in `draws.csv`, byte for byte. A
single difference refuses: nothing is written, and the exit status is 2.

The 56 rectangle rows only; the two RRC rows have no rate offset. The merged
arrays go to `envelope/envelope.json` in the folder, which `report.py` reads
for the plots. The minimum and maximum are the extremes of the draws run;
they widen with n and are not bounds.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

from doppler.track.tests.characterization.ratesync_locktime.characterize import (  # noqa: E501
    CHUNK,
    DRAWS_PER_ROW,
    RECORD,
    SETS,
    chunks,
    run_all,
)

ROWS_RECT = 56


def setting_of(row: int) -> int:
    """Return a rectangle row's setting index (the C program's row table)."""
    return row // 14


def jobs(folder: Path, build: dict[str, object]) -> list[list[str]]:
    """Return the harness arguments, one piece per chunk of draws of a row."""
    steady = build["steady"]
    bands = build["bands"]
    out = []
    for row in range(ROWS_RECT):
        name = SETS[setting_of(row)]
        for first, n in chunks(0, DRAWS_PER_ROW, CHUNK):
            out.append(
                [
                    "--envelope",
                    str(row),
                    str(first),
                    str(n),
                    repr(steady[name]),  # type: ignore[index]
                    repr(bands[name]),  # type: ignore[index]
                ]
            )
    return out


def merge(
    outs: list[str],
) -> tuple[dict[str, str], dict[tuple[int, int], dict[str, object]]]:
    """Split the program's output into draw lines and merged envelopes.

    Returns ({"row,k": the draw line}, {(row, group): {count, min, max,
    sum}}).
    """
    draws: dict[str, str] = {}
    env: dict[tuple[int, int], dict[str, object]] = {}
    for text in outs:
        for line in text.splitlines():
            if line.startswith("env"):
                kind, row, group, *rest = line.split(",")
                e = env.setdefault(
                    (int(row), int(group)),
                    {"count": 0, "min": None, "max": None, "sum": None},
                )
                if kind == "envcount":
                    e["count"] = int(e["count"]) + int(rest[0])  # type: ignore[call-overload]
                    continue
                v = [float(x) for x in rest]
                key = {"envmin": "min", "envmax": "max", "envsum": "sum"}[kind]
                old = e[key]
                if old is None:
                    e[key] = v
                elif key == "min":
                    e[key] = [min(a, b) for a, b in zip(old, v)]  # type: ignore[arg-type]
                elif key == "max":
                    e[key] = [max(a, b) for a, b in zip(old, v)]  # type: ignore[arg-type]
                else:
                    e[key] = [a + b for a, b in zip(old, v)]  # type: ignore[arg-type]
            else:
                f = line.split(",")
                draws[f"{f[0]},{f[1]}"] = line
    return draws, env


def same_draws(folder: Path, draws: dict[str, str]) -> list[str]:
    """Return how the re-run draw lines differ from draws.csv (none: same)."""
    bad: list[str] = []
    seen = 0
    with (folder / "draws.csv").open(encoding="utf-8") as fh:
        next(fh)
        for line in fh:
            line = line.rstrip("\n")
            f = line.split(",")
            if int(f[0]) >= ROWS_RECT:
                continue
            seen += 1
            got = draws.get(f"{f[0]},{f[1]}")
            if got != line:
                bad.append(f"{f[0]},{f[1]}: saved {line!r}, re-run {got!r}")
    if seen != len(draws):
        bad.append(f"{seen} saved draws against {len(draws)} re-run")
    return bad


def envelope(folder: Path) -> int:
    """Re-run the draws, prove they are the same, and save the envelopes."""
    out = folder / "envelope"
    if out.exists():
        print(f"{out} exists: never written over")
        return 2
    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    if build.get("stopped") or build["draws"] != DRAWS_PER_ROW:
        print("not a complete counted folder")
        return 2
    outs, bad = run_all(jobs(folder, build))
    if bad:
        print("; ".join(bad))
        return 2
    draws, env = merge(outs)
    diff = same_draws(folder, draws)
    if diff:
        print(f"NOT the same draws: {len(diff)} differences, nothing saved")
        for d in diff[:10]:
            print(f"  {d}")
        return 2
    out.mkdir()
    rows: dict[str, object] = {}
    for (row, group), e in sorted(env.items()):
        rows[f"{row}/{group}"] = e
    (out / "envelope.json").write_text(
        json.dumps(
            {
                "commit": build["commit"],
                "outputs": RECORD,
                "unit": "ppm of the symbol rate (loop.ctrl / term_rate)",
                "same_draws": len(draws),
                "groups": {"0": "settled", "1": "every other draw"},
                "rows": rows,
            }
        )
        + "\n",
        encoding="utf-8",
    )
    print(f"{len(draws)} draw lines equal draws.csv; saved {out}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage: envelope.py <sweep folder>")
        sys.exit(2)
    sys.exit(envelope(Path(sys.argv[1]).resolve()))
