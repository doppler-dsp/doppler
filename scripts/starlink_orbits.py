# /// script
# requires-python = ">=3.10"
# dependencies = ["numpy==2.3.5", "sgp4==2.25"]
# ///
"""Reduce the public Starlink element sets to the pool scene's orbits.

Two files are read, both CelesTrak's and neither kept in this repository:

- the public element sets, ``GP_URL``;
- the sets fitted to the operator's own predictions, ``SUP_URL``.

They are kept in the ``--files`` directory by date and read from there. One
that is missing is downloaded only for today's date, once: CelesTrak asks for
one download per update (https://celestrak.org/usage-policy.php).

What is written is small and derived:

- ``starlink-orbits.csv``: a random subset of the operating shells, 460 to
  500 km, each as a circular orbit. It is the orbit ``dp_pass_t`` takes, with
  the node's and the argument's own rates, so a pass can be placed on any day
  after the reference time.
- ``starlink-timing.csv``: how far along the track the public set is from the
  operator's, in seconds, as a quantile function at two ages. The signs are
  kept: part of the error is common to all satellites, and between two of
  them that part cancels.

It prints how far the circular orbits are from SGP4, above 10 degrees.

Examples
--------
::

    uv run --script scripts/starlink_orbits.py --files ~/starlink \\
        --out native/validation/data

With the files of another day already there, that day is made again::

    uv run --script scripts/starlink_orbits.py --files ~/starlink \\
        --utc 2026-12-27T12:00 --seed 1 --out native/validation/data
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import urllib.request
from pathlib import Path
from typing import Any

import numpy as np
from sgp4 import omm
from sgp4.api import Satrec, jday

GP_URL = (
    "https://celestrak.org/NORAD/elements/gp.php?GROUP=starlink&FORMAT=csv"
)
SUP_URL = (
    "https://celestrak.org/NORAD/elements/supplemental/sup-gp.php"
    "?FILE=starlink&FORMAT=csv"
)
RE_KM = 6371.0  # dp_pass_test.h's sphere
EQ_KM = 6378.137  # altitude as catalogs give it
MU = 398600.4418
C_KMS = 299792.458
TURN_DEG = 360.98564736629  # the Earth's, a day
SHELLS = (43, 53, 70, 97)  # inclination, degrees
ALT_KM = (460.0, 500.0)
MASK_DEG = 10.0
TAIL = (0.1, 0.2, 0.3, 0.5, 0.75)
QUANTILES = (0, *TAIL, *range(1, 100), *(100 - x for x in TAIL[::-1]), 100)

Set = tuple[dict[str, str], Any]


def kept(files: Path, name: str, url: str, day: dt.date) -> Path:
    """A day's file: the one kept, or today's downloaded and kept."""
    path = files / f"{name}-{day}.csv"
    if path.exists():
        return path
    if day != dt.datetime.now(dt.timezone.utc).date():
        raise SystemExit(f"{path} is missing, and only today's can be fetched")
    with urllib.request.urlopen(url, timeout=120) as r:
        body = r.read()
    if not body.startswith(b"OBJECT_NAME,"):
        raise SystemExit(f"{url} did not answer with element sets")
    files.mkdir(parents=True, exist_ok=True)
    path.write_bytes(body)
    return path


def load(path: Path) -> dict[int, Set]:
    """Read one file, keeping each satellite's latest set."""
    out: dict[int, Set] = {}
    with path.open(newline="") as f:
        for r in csv.DictReader(f):
            s = Satrec()
            try:
                omm.initialize(s, r)
            except (KeyError, ValueError):
                continue
            i = int(r["NORAD_CAT_ID"])
            if i not in out or r["EPOCH"] > out[i][0]["EPOCH"]:
                out[i] = (r, s)
    return out


def operating(r: dict[str, str], since: str) -> bool:
    """Whether a set is recent and in one of the operating shells."""
    n = float(r["MEAN_MOTION"]) * 2 * np.pi / 86400
    alt = (MU / n**2) ** (1 / 3) - EQ_KM
    return (
        r["EPOCH"] >= since
        and ALT_KM[0] <= alt < ALT_KM[1]
        and round(float(r["INCLINATION"])) in SHELLS
    )


def circular(s: Any, r: dict[str, str], jd: float, fr: float) -> np.ndarray:
    """Fit a circular orbit with steady rates to a day of SGP4.

    Returns
    -------
    ndarray
        Altitude over ``RE_KM`` in km; inclination; the node's longitude from
        Greenwich and the argument from the node at the reference time; then
        the rates of the node (inertial) and of the argument, degrees a day.
    """
    t = np.linspace(0, 1, 721)
    err, p, v = s.sgp4_array(np.full(t.size, jd), fr + t)
    if err.any():
        return np.full(6, np.nan)
    h = np.cross(p, v)
    h /= np.linalg.norm(h, axis=1)[:, None]
    node = np.unwrap(np.arctan2(h[:, 0], -h[:, 1]))
    a = np.stack([np.cos(node), np.sin(node), 0 * node], 1)
    u = np.arctan2((p * np.cross(h, a)).sum(1), (p * a).sum(1))
    w = float(r["MEAN_MOTION"]) * 2 * np.pi
    u = w * t + np.unwrap(u - w * t)
    node_rate, node0 = np.degrees(np.polyfit(t, node, 1))
    u_rate, u0 = np.degrees(np.polyfit(t, u, 1))
    return np.array(
        [
            np.linalg.norm(p, axis=1).mean() - RE_KM,
            np.degrees(np.arccos(h[:, 2])).mean(),
            (node0 - gmst(jd + fr)) % 360,
            u0 % 360,
            node_rate,
            u_rate,
        ]
    )


def gmst(jd: float) -> float:
    """The Earth's angle at a Julian date, degrees."""
    return (280.46061837 + TURN_DEG * (jd - 2451545.0)) % 360


def from_sgp4(s: Any, jd: float, fr: float, day: np.ndarray) -> np.ndarray:
    """Positions in the frame that turns with the Earth, km."""
    _, p, _ = s.sgp4_array(np.full(day.size, jd), fr + day)
    g = np.radians(gmst(jd + fr) + TURN_DEG * day)
    x, y, z = p.T
    c, q = np.cos(g), np.sin(g)
    return np.stack([c * x + q * y, c * y - q * x, z], 1)


def from_circle(o: np.ndarray, day: np.ndarray) -> np.ndarray:
    """Positions of a reduced orbit in the same frame, km."""
    n = np.radians(o[2] + (o[4] - TURN_DEG) * day)
    u, i = np.radians(o[3] + o[5] * day), np.radians(o[1])
    cu, su = np.cos(u), np.sin(u)
    return (RE_KM + o[0]) * np.stack(
        [
            np.cos(n) * cu - np.sin(n) * su * np.cos(i),
            np.sin(n) * cu + np.cos(n) * su * np.cos(i),
            su * np.sin(i),
        ],
        1,
    )


def compare(
    sats: list[tuple[Any, np.ndarray]], lat: float, jd: float, fr: float
) -> str:
    """Hold the reduced orbits to SGP4 over a day, above the mask."""
    la = np.radians(lat)
    st = RE_KM * np.array([np.cos(la), 0, np.sin(la)])
    t = np.arange(0, 86400, 20.0) / 86400
    sec = 1 / 86400
    d_range, d_rate = [], []
    for s, o in sats:
        p = from_sgp4(s, jd, fr, t) - st
        el = np.degrees(np.arcsin(p @ st / RE_KM / np.linalg.norm(p, axis=1)))
        up = t[el > MASK_DEG]
        if not up.size:
            continue
        a, b = (
            [np.linalg.norm(f(up + k * sec) - st, axis=1) for k in (-1, 0, 1)]
            for f in (
                lambda x, s=s: from_sgp4(s, jd, fr, x),
                lambda x, o=o: from_circle(o, x),
            )
        )
        d_range.append(b[1] - a[1])
        bend = (b[2] - 2 * b[1] + b[0]) - (a[2] - 2 * a[1] + a[0])
        d_rate.append(bend / C_KMS * 2.8e9)
    r, f = (
        np.percentile(np.abs(np.concatenate(x)), (50, 95, 100))
        for x in (d_range, d_rate)
    )
    return (
        f"latitude {lat:.0f}: circular against SGP4, median, 95%, most: "
        f"range {r[0]:.1f}, {r[1]:.1f}, {r[2]:.1f} km; Doppler rate at "
        f"2.8 GHz {f[0]:.1f}, {f[1]:.1f}, {f[2]:.1f} Hz/s"
    )


def along_track(a: Any, b: Any, off: float) -> tuple[float, float]:
    """How far ahead set `a` puts a satellite of set `b`, s, and `a`'s age.

    Both are read `off` days after the epoch of `b`.
    """
    t = b.jdsatepoch + b.jdsatepochF + off
    j = np.floor(t)
    e1, r1, _ = a.sgp4(j, t - j)
    e2, r2, v = b.sgp4(j, t - j)
    if e1 or e2:
        return np.nan, np.nan
    v = np.array(v)
    ahead = np.subtract(r1, r2) @ v / (v @ v)
    return float(ahead), float(t - a.jdsatepoch - a.jdsatepochF)


def main() -> None:
    """Write the two tables."""
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--files", type=Path, required=True, help="where downloads are kept"
    )
    ap.add_argument(
        "--utc",
        default=f"{dt.datetime.now(dt.timezone.utc):%Y-%m-%dT12:00}",
        help="the reference time",
    )
    ap.add_argument("--satellites", type=int, default=375)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--out", type=Path, required=True)
    q = ap.parse_args()
    ref = dt.datetime.fromisoformat(q.utc)
    jd, fr = jday(ref.year, ref.month, ref.day, ref.hour, ref.minute, 0)
    since = (ref.date() - dt.timedelta(days=1)).isoformat()
    gp = load(kept(q.files, "gp", GP_URL, ref.date()))
    sup = load(kept(q.files, "supgp", SUP_URL, ref.date()))
    ids = [i for i in sorted(gp) if operating(gp[i][0], since)]

    pick = np.random.default_rng(q.seed).choice(
        ids, q.satellites, replace=False
    )
    sats = [
        (int(i), gp[i][1], circular(gp[i][1], gp[i][0], jd, fr))
        for i in sorted(pick)
    ]
    sats = [x for x in sats if np.isfinite(x[2]).all()]
    made = f"sets of {ref.date()}\n# made by scripts/starlink_orbits.py\n"
    with (q.out / "starlink-orbits.csv").open("w") as f:
        f.write(
            f"# source: {GP_URL}\n# {made}"
            f"# reference time {q.utc} UTC; {len(sats)} of {len(ids)} "
            f"satellites at {ALT_KM[0]:.0f} to {ALT_KM[1]:.0f} km, seed "
            f"{q.seed}\nnorad_id,alt_km,incl_deg,node_lon_deg,arg_deg,"
            f"node_deg_day,arg_deg_day\n"
        )
        for i, _, o in sats:
            f.write(
                f"{i},{o[0]:.3f},{o[1]:.4f},{o[2]:.4f},{o[3]:.4f},"
                f"{o[4]:.5f},{o[5]:.5f}\n"
            )
    for lat in (35.0, 50.0):
        print(compare([(s, o) for _, s, o in sats], lat, jd, fr))

    cols, ages = [], []
    for off in (0.0, 0.5):
        z = np.array(
            [along_track(gp[i][1], sup[i][1], off) for i in ids if i in sup]
        )
        z = z[np.isfinite(z).all(1)]
        ages.append(float(np.median(z[:, 1])))
        cols.append(np.percentile(z[:, 0], QUANTILES))
        m = np.percentile(np.abs(z[:, 0]), (50, 90, 99))
        print(
            f"timing error at {ages[-1]:.2f} d, {len(z)} satellites: median "
            f"{m[0]:.2f}, 90% {m[1]:.2f}, 99% {m[2]:.2f} s; signed median "
            f"{np.median(z[:, 0]):+.2f} s"
        )
    with (q.out / "starlink-timing.csv").open("w") as f:
        f.write(
            f"# source: {GP_URL}\n# and {SUP_URL}\n# {made}"
            f"# how far ahead the public set puts a satellite of the "
            f"operator's, s, at the\n# public set's median age\npercent,"
            f"at_{ages[0]:.2f}_d,at_{ages[1]:.2f}_d\n"
        )
        for k, a, b in zip(QUANTILES, *cols):
            f.write(f"{k},{a:.4f},{b:.4f}\n")


if __name__ == "__main__":
    main()
