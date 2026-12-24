"""The refine's two estimators on the same seeds (doppler#4006).

Prints, for each range of starting error and Es/N0 in ``refine_both.txt``,
summed over the carriers and the ramps: the dwells, how often the fine
estimate was right, how often ``CarrierAcquisition`` alone answered and so
was handed over, how often that was right, and how often its estimate was
past the carrier loop's pull-in bound. The rows are
``validate_async_dsss_receiver_refine --both --emit``'s, at the commit in
``provenance.txt``: the last one whose receiver built both.

Usage: ``python read_both.py``
"""

import csv
from pathlib import Path

HERE = Path(__file__).resolve().parent
KEYS = ("dwells", "fine_right", "ca_alone", "refused_ca_right", "ca_wrong")


def main() -> None:
    text = (HERE / "refine_both.txt").read_text(encoding="utf-8")
    rows = list(csv.DictReader(text.splitlines()[1:]))
    print("range,esn0_db," + ",".join(KEYS))
    for rng in ("search", "row", "bound", "past"):
        for es in ("4", "3", "2", "1", "0"):
            sel = [r for r in rows if (r["range"], r["esn0_db"]) == (rng, es)]
            sums = [str(sum(int(r[k]) for r in sel)) for k in KEYS]
            print(f"{rng},{es}," + ",".join(sums))


if __name__ == "__main__":
    main()
