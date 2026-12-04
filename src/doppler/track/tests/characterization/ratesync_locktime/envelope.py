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


def acq_on(row: int) -> bool:
    """Whether a rectangle row starts with the acquisition (the C table)."""
    return (row % 14) // 7 == 1


def jobs(
    folder: Path, build: dict[str, object], rows: list[int] | None = None
) -> list[list[str]]:
    """Return the harness arguments, one piece per chunk of draws of a row."""
    steady = build["steady"]
    bands = build["bands"]
    out = []
    for row in rows if rows is not None else range(ROWS_RECT):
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
    sum}}). The lifecycle lines (`fb,...`) are read by `lifecycle()`.
    """
    draws: dict[str, str] = {}
    env: dict[tuple[int, int], dict[str, object]] = {}
    for text in outs:
        for line in text.splitlines():
            if line.startswith("fb,"):
                continue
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


def lifecycle(outs: list[str]) -> dict[str, dict[str, object]]:
    """Return, per row, the fallback histogram and the false-lock counts.

    A line is `fb,row,k,fallbacks,locked at the end,unsettled`. A FALSE LOCK
    is the lock flag up at the record's end on a draw that did not settle
    (unresolved or censored). Per row: n, the histogram of TRACKING ->
    ACQUIRING fallbacks, `unsettled`, and `false_lock`.
    """
    rows: dict[str, dict[str, object]] = {}
    for text in outs:
        for line in text.splitlines():
            if not line.startswith("fb,"):
                continue
            _, row, _, falls, locked, unsettled = line.split(",")
            r = rows.setdefault(
                row,
                {"n": 0, "hist": {}, "unsettled": 0, "false_lock": 0},
            )
            r["n"] = int(r["n"]) + 1  # type: ignore[call-overload]
            h = r["hist"]
            h[falls] = h.get(falls, 0) + 1  # type: ignore[attr-defined]
            r["unsettled"] = int(r["unsettled"]) + int(unsettled)  # type: ignore[call-overload]
            r["false_lock"] = int(r["false_lock"]) + (
                int(locked) and int(unsettled)
            )  # type: ignore[call-overload]
    return rows


def same_draws(
    folder: Path, draws: dict[str, str], only: set[int] | None = None
) -> list[str]:
    """Return how the re-run draw lines differ from draws.csv (none: same)."""
    bad: list[str] = []
    seen = 0
    with (folder / "draws.csv").open(encoding="utf-8") as fh:
        next(fh)
        for line in fh:
            line = line.rstrip("\n")
            f = line.split(",")
            if int(f[0]) >= ROWS_RECT or (
                only is not None and int(f[0]) not in only
            ):
                continue
            seen += 1
            got = draws.get(f"{f[0]},{f[1]}")
            if got != line:
                bad.append(f"{f[0]},{f[1]}: saved {line!r}, re-run {got!r}")
    if seen != len(draws):
        bad.append(f"{seen} saved draws against {len(draws)} re-run")
    return bad


def run_lifecycle(folder: Path) -> int:
    """Re-run the acquisition-on rows for the lifecycle counts.

    The same draws (proved against draws.csv byte for byte, those rows only),
    no new seeds; writes `envelope/lifecycle.json` beside the envelopes.
    """
    out = folder / "envelope" / "lifecycle.json"
    if out.exists():
        print(f"{out} exists: never written over")
        return 2
    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    rows = [r for r in range(ROWS_RECT) if acq_on(r)]
    outs, bad = run_all(jobs(folder, build, rows))
    if bad:
        print("; ".join(bad))
        return 2
    draws, _ = merge(outs)
    diff = same_draws(folder, draws, set(rows))
    if diff:
        print(f"NOT the same draws: {len(diff)} differences, nothing saved")
        for d in diff[:10]:
            print(f"  {d}")
        return 2
    out.parent.mkdir(exist_ok=True)
    out.write_text(
        json.dumps(
            {
                "commit": build["commit"],
                "same_draws": len(draws),
                "rows": lifecycle(outs),
            }
        )
        + "\n",
        encoding="utf-8",
    )
    print(f"{len(draws)} draw lines equal draws.csv; saved {out}")
    return 0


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
    if len(sys.argv) == 3 and sys.argv[2] == "--lifecycle":
        sys.exit(run_lifecycle(Path(sys.argv[1]).resolve()))
    if len(sys.argv) != 2:
        print("usage: envelope.py <sweep folder> [--lifecycle]")
        sys.exit(2)
    sys.exit(envelope(Path(sys.argv[1]).resolve()))
