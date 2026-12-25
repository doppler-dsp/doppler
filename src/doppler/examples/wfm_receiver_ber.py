"""wfm_receiver_ber.py — BER vs Eb/No for wfmgen BPSK / QPSK.

End-to-end validation of the ``wfmgen`` SNR model: generate BPSK and QPSK at a
set of Eb/No points with ``snr_mode="ebno"``, decide the symbols, measure the
bit-error rate, and overlay the closed-form coherent curve
``BER = Q(sqrt(2 Eb/No))``. Agreement across the sweep is the proof that the
``ebno`` SNR anchoring (``native/src/wfm/wfm_resolve.c``) places exactly the
right noise power.

Why this works at one sample per symbol: with ``snr_mode="ebno"`` and ``sps=1``
the synth sets the per-component noise variance so a Gray-coded BPSK/QPSK
slicer sees ``Eb/No`` directly, and both schemes share the same theoretical
BER. The transmitted symbols are recovered by re-generating the *same seed* at
a clean SNR (the synth's data stream is independent of its AWGN stream), so
only the noise differs between the reference and the received copy — see the
``test_determinism`` checks in
``src/doppler/wfm/tests/test_dsp_correctness.py``.

Run:
    python wfm_receiver_ber.py
"""

from __future__ import annotations

from doppler.examples._extra import require

require("matplotlib")
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

from doppler.ber import BerMeter, ber_theory_ber
from doppler.wfm import Synth

EBNO_DB = np.array([0.0, 2.0, 4.0, 6.0, 8.0])
BLOCK = 40_000  # symbols a burst (sps=1 -> samples == symbols)
SEED = 12345


# --8<-- [start:measure]
def _measure_ber(kind: str, ebno_db: float):
    """Bursts of ``kind`` at ``ebno_db`` until 200 symbols were wrong.

    The clean (snr=100 dB) re-generation with the same seed says what was
    sent; the noisy copy is the receiver's input.
    """
    m = {"bpsk": 2, "qpsk": 4}[kind]
    esn0_db = ebno_db + 10 * np.log10(np.log2(m))
    met = BerMeter(m=m, target_errors=200)
    burst = 0
    while not met.enough:
        common = {
            "type": kind,
            "fs": 1.0,
            "snr_mode": "ebno",
            "sps": 1,
            "seed": SEED + burst,
        }
        ref = Synth(snr=100.0, **common).steps(BLOCK)
        turn = (np.angle(ref) - (np.pi / 4 if m == 4 else 0.0)) * m / 2 / np.pi
        met.set_truth((np.round(turn) % m).astype(np.uint8))
        rx = Synth(snr=ebno_db, **common).steps(BLOCK)
        rep = met.measure(rx, esn0_db=esn0_db)
        burst += 1
    return rep, met.verdict


# --8<-- [end:measure]


def main() -> None:
    fine = np.linspace(EBNO_DB[0], EBNO_DB[-1], 80)
    theory = np.array([ber_theory_ber(2, 10 ** (e / 10)) for e in fine])

    fig, ax = plt.subplots(figsize=(7.5, 5.0))
    ax.semilogy(fine, theory, "k--", label=r"theory  $Q(\sqrt{2E_b/N_0})$")

    print(f"{'Eb/No':>6} {'scheme':>6} {'measured':>12} {'loss':>9}  verdict")
    # The two agree, so BPSK is a ring that QPSK's dot sits inside.
    rings = {
        "bpsk": {"ms": 12, "mfc": "none", "mew": 1.8, "color": "#2e6f9e"},
        "qpsk": {"ms": 5, "color": "#c1666b"},
    }
    for kind, look in rings.items():
        ber = []
        for e in EBNO_DB:
            rep, verdict = _measure_ber(kind, float(e))
            ber.append(rep.ber)
            print(
                f"{e:6.1f} {kind:>6} {rep.ber:12.2e} {rep.loss_db:+6.2f} dB"
                f"  {verdict}"
            )
            # The generator places the noise exactly, so nothing is lost, and
            # the meter finds nothing wrong with any point.
            assert verdict == "ok", f"{kind} at {e} dB: {verdict}"
            assert abs(rep.loss_db) < 0.3, f"{kind} at {e} dB: {rep.loss_db}"
        ax.semilogy(EBNO_DB, ber, "o", label=kind.upper(), **look)

    ax.set_xlabel("$E_b/N_0$ (dB)")
    ax.set_ylabel("bit-error rate")
    ax.set_title("wfmgen BPSK / QPSK — measured BER vs theory")
    ax.set_ylim(8e-5, 0.3)
    ax.grid(True, which="both", alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig("wfm_receiver_ber.png", dpi=110)
    print("wrote wfm_receiver_ber.png")


if __name__ == "__main__":
    main()
