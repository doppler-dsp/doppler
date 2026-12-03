"""One draw of a saved lock-time sweep, reproduced, with the loop's telemetry.

    python trace.py <sweep folder> <row> <draw> [--det 0|1]

Reproduces draw `<draw>` of `<row>` from its seeds with the program's
`--trace-draw` mode (the `--draws` code path, on a loop the shipped telemetry
is attached to: the probes e, ctrl, rate, lock, locked, mu, and the filter's
prop and integ, read through `dp_tlm_read`), then PROVES it is the same draw:
the recomputed draws line must equal the line in `draws.csv`, byte for byte,
or nothing is drawn. With `--det` the same seed, start, df and acquisition run
under the other detector (a contrast, not a counted draw: no line to prove).

One figure with panels sharing a time axis in symbols from the first input
(and 1/bn): (a) the timing error against the stimulus eye, raw and centered
smoothed over 1/bn, with the eye lines, the band around the settled eye and
the start offset; (b) the loop filter output in ppm, its proportional and
integral parts, and the clock offset; (c) the detector output; (d) the NCO
phase and the lock statistic with the lock flag; (e) the loop state. The
acquisition handoff is marked on every panel.
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from doppler.track.tests.characterization.ratesync_locktime.characterize import (  # noqa: E501
    BN,
    HARNESS,
    SETS,
    WINDOW,
)

DF = (0.0, 0.1, -0.1, 0.25, -0.25, 0.5, -0.5)


def parse(text: str) -> dict[str, object]:
    """Split the program's lines into the draw line, meta and the traces."""
    out: dict[str, object] = {"traces": {}}
    for line in text.splitlines():
        if line.startswith("meta,"):
            f = line.split(",")[1:]
            out["meta"] = dict(zip(f[0::2], f[1::2]))
        elif line.startswith("trace,"):
            f = line.split(",")
            out["traces"][f[1]] = [float(x) for x in f[2:]]  # type: ignore[index]
        elif line and line[0].isdigit():
            out["line"] = line
    return out


def smoothed(e: list[float], w: int) -> list[float]:
    """Return the centered w-point mean of `e` (NaN where it has no window)."""
    cs = [0.0]
    for v in e:
        cs.append(cs[-1] + v)
    h = w // 2
    return [
        (cs[i + h] - cs[i - h]) / w if h <= i <= len(e) - h else float("nan")
        for i in range(len(e))
    ]


def trace(folder: Path, row: int, k: int, det: int | None) -> Path | None:
    """Reproduce, prove and plot one draw; return the figure's path."""
    import json

    build = json.loads((folder / "build.json").read_text(encoding="utf-8"))
    name = SETS[row // 14]
    det_name = name
    if det is not None:
        det_name = name.replace(
            "deriv" if det == 0 else "gardner",
            "gardner" if det == 0 else "deriv",
        )
    steady = build["steady"][det_name]
    band = build["bands"][det_name]
    args = [
        str(HARNESS),
        "--trace-draw",
        str(row),
        str(k),
        repr(steady),
        repr(band),
    ]
    if det is not None:
        args.append(str(det))
    p = subprocess.run(args, capture_output=True, text=True, check=False)
    if p.returncode:
        print(p.stderr)
        return None
    got = parse(p.stdout)
    if det is None:
        saved = None
        with (folder / "draws.csv").open(encoding="utf-8") as fh:
            for line in fh:
                if line.startswith(f"{row},{k},"):
                    saved = line.rstrip("\n")
                    break
        if saved != got.get("line"):
            print(
                "NOT the same draw: "
                f"saved {saved!r}, re-run {got.get('line')!r}"
            )
            return None
        print(f"same draw: {saved}")
    else:
        print(f"contrast (not a counted draw): {got.get('line')}")
    out = folder / "trace"
    out.mkdir(exist_ok=True)
    png = (
        out
        / f"row{row}_draw{k}_{'counted' if det is None else f'det{det}'}.png"
    )
    figure(png, got, row, k, steady, band, det_name, det is None)
    return png


def figure(
    png: Path,
    got: dict[str, object],
    row: int,
    k: int,
    steady: float,
    band: float,
    det_name: str,
    counted: bool = True,
) -> None:
    """Draw the five stacked panels."""
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    m = got["meta"]  # type: ignore[assignment]
    tr = got["traces"]  # type: ignore[assignment]
    herr = tr["herr"]
    n = len(herr)
    x = list(range(n))
    nl = len(tr["rs.e"])
    xl = list(range(nl))
    term = float(m["term_rate"])
    df = float(m["df_ppm"])
    handoff = int(m["handoff"])
    eye = int(m["eye"])
    sm = smoothed([v - steady for v in herr], WINDOW)
    fig, ax = plt.subplots(5, 1, figsize=(12, 15), sharex=True)
    # (a) the timing error against the eye
    a = ax[0]
    a.plot(x, herr, color="0.7", lw=0.6, label="timing error, raw")
    a.plot(
        x,
        [v + steady for v in sm],
        color="C0",
        lw=1.4,
        label="centered mean over 1/bn",
    )
    top = max(herr)
    bot = min(herr)
    for j in range(int(bot) - 1, int(top) + 2):
        a.axhline(j, color="k", lw=0.4, ls=":")
    a.axhspan(
        eye + steady - band,
        eye + steady + band,
        color="C2",
        alpha=0.25,
        label=f"band +-{band:.4g} about the settled eye ({eye:+d})",
    )
    a.plot(
        [0],
        [float(m["e0"])],
        "o",
        color="C3",
        label=f"start offset {float(m['e0']):+.4f} (grid {m['grid']})",
    )
    a.set_ylabel("timing error against the\nstimulus eye, symbols")
    a.legend(fontsize=7, loc="best")
    # (b) loop filter output
    b = ax[1]
    ctrl = [v / term * 1e6 for v in tr["rs.ctrl"]]
    b.plot(xl, ctrl, color="C0", lw=1.0, label="loop filter output (P + I)")
    b.plot(
        xl,
        [v * 1e6 for v in tr["rs.prop"]],
        color="C1",
        lw=0.7,
        label="proportional part kp e",
    )
    b.plot(
        xl,
        [v * 1e6 for v in tr["rs.integ"]],
        color="C2",
        lw=0.9,
        label="integral part",
    )
    b.axhline(
        df, color="k", ls="--", lw=0.8, label=f"clock offset {df:+.0f} ppm"
    )
    # the handoff's one-symbol transient would flatten everything else:
    # clip the view to the bulk of the values and say so
    vals = sorted(ctrl[handoff + 5 :] if handoff >= 0 else ctrl)
    lo = vals[int(0.005 * len(vals))]
    hi = vals[int(0.995 * len(vals)) - 1]
    pad = 0.15 * max(hi - lo, abs(df), 1.0)
    b.set_ylim(min(lo, df, 0.0) - pad, max(hi, df, 0.0) + pad)
    worst = min(ctrl)
    if worst < b.get_ylim()[0]:
        b.text(
            0.01,
            0.03,
            f"view clipped: the handoff transient reaches {worst:+.0f} ppm",
            transform=b.transAxes,
            fontsize=7,
        )
    b.set_ylabel("ppm of the symbol rate")
    b.legend(fontsize=7, loc="best")
    # (c) detector output
    c = ax[2]
    c.plot(xl, tr["rs.e"], color="C3", lw=0.6)
    c.set_ylabel("detector output e\n(normalized TED error)")
    # (d) mu, lock
    d = ax[3]
    d.plot(xl, tr["rs.mu"], color="C4", lw=0.6, label="NCO phase mu")
    d.set_ylabel("mu")
    d2 = d.twinx()
    d2.plot(xl, tr["rs.lock"], color="C5", lw=0.9, label="lock statistic")
    d2.fill_between(
        xl,
        0,
        tr["rs.locked"],
        step="post",
        color="C2",
        alpha=0.2,
        label="locked flag",
    )
    d2.set_ylabel("lock statistic, locked")
    d.legend(fontsize=7, loc="upper left")
    d2.legend(fontsize=7, loc="upper right")
    # (e) loop state
    e = ax[4]
    e.step(x, tr["state"], where="post", color="k", lw=1.0)
    e.set_yticks([0, 1])
    e.set_yticklabels(["acquiring", "tracking"])
    e.set_xlabel("symbols from the first input")
    for q in ax:
        if handoff >= 0:
            q.axvline(handoff, color="C1", lw=0.8, ls="--")
        q.grid(alpha=0.2)
    ax[0].text(
        handoff,
        ax[0].get_ylim()[1],
        " acquisition handoff",
        fontsize=7,
        va="top",
        color="C1",
    )
    sec = ax[0].secondary_xaxis(
        "top", functions=(lambda v: v * BN, lambda v: v / BN)
    )
    sec.set_xlabel("units of 1/bn")
    last = int(float(got["line"].split(",")[4]))  # type: ignore[union-attr]
    tag = "" if counted else " (CONTRAST, not a counted draw)"
    fig.suptitle(
        f"{SETS[row // 14]} row {row} draw {k}  seed {m['seed']}  "
        f"detector {det_name}{tag}  "
        f"start offset {float(m['e0']):+.4f} symbol "
        f"(grid {m['grid']})  df {df:+.0f} ppm  acquisition "
        f"{'on' if int(m['acq']) else 'off'}\n"
        f"outcome: eye {eye:+d}, last exit {last}, "
        f"resid {float(m['resid']):.4f}"
        f" against band {band:.4g}",
        fontsize=9,
    )
    fig.tight_layout()
    fig.savefig(png, dpi=105)
    plt.close(fig)


if __name__ == "__main__":
    argv = sys.argv[1:]
    det = None
    if "--det" in argv:
        i = argv.index("--det")
        det = int(argv[i + 1])
        del argv[i : i + 2]
    if len(argv) != 3:
        print("usage: trace.py <sweep folder> <row> <draw> [--det 0|1]")
        sys.exit(2)
    path = trace(Path(argv[0]).resolve(), int(argv[1]), int(argv[2]), det)
    if path is None:
        sys.exit(2)
    print(path)
