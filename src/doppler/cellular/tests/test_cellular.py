"""Integration tests for doppler.cellular: Downlink and Gold3gpp.

The C suite (native/tests/cellular/test_cellular_core.c) pins the layout,
the sequences and the mapper. These hold the Python face: the defaults and
refusals in the binding's words, a frame's length and power, that a frame
is a pure function of its bits, and one symbol of a rendered frame read
back by numpy's FFT against `points()`.
"""

import numpy as np
import pytest

from doppler.cellular import Downlink, Gold3gpp


def test_defaults_are_the_20_mhz_carriers():
    lte, nr = Downlink(), Downlink(standard="nr")
    assert (lte.n_rb, nr.n_rb) == (100, 106)
    assert lte.n_fft == nr.n_fft == 2048
    assert lte.fs == nr.fs == 30.72e6
    assert lte.frame_len == nr.frame_len == 307200
    assert (lte.control_symbols, nr.control_symbols) == (2, 1)


@pytest.mark.parametrize(
    ("kw", "why"),
    [
        ({"n_rb": 5}, "n_rb is 6 to 110 for lte"),
        ({"standard": "nr", "n_rb": 19}, "n_rb is 20 to 270 for nr"),
        ({"cell_id": 504}, "cell_id"),
        ({"standard": "nr", "cell_id": 1008}, "cell_id"),
        ({"control_symbols": 4}, "control_symbols"),
        ({"n_rb": 6, "n_fft": 200}, "n_fft"),
        ({"n_rb": 6, "window": 10}, "window"),
    ],
)
def test_refusals_name_the_argument(kw, why):
    with pytest.raises(ValueError, match=why):
        Downlink(**kw)


def test_an_unknown_standard_is_refused_by_the_binding():
    with pytest.raises(ValueError):
        Downlink(standard="wcdma")


@pytest.mark.parametrize(
    "kw",
    [
        {"n_rb": 6, "constellation": "qpsk"},
        {"n_rb": 25, "constellation": "qam256", "window": 8},
        {"standard": "nr", "n_rb": 24},
        {"standard": "nr", "n_rb": 52, "control_symbols": 2},
    ],
)
def test_a_frame_is_ten_ms_at_unit_power(kw):
    d = Downlink(**kw)
    bits = np.random.default_rng(3).integers(0, 2, d.data_bits, np.uint8)
    x = d.frame(bits)
    assert x.dtype == np.complex64
    assert len(x) == d.frame_len == round(d.fs * 0.01)
    # Every occupied element at unit power, less the reserved zeros: within
    # a few percent of 1.
    assert 0.95 < float(np.mean(np.abs(x) ** 2)) < 1.02
    assert len(d.points(bits)) == d.n_points


def test_a_frame_is_a_pure_function_of_its_bits():
    d = Downlink(standard="nr", n_rb=24)
    bits = np.random.default_rng(5).integers(0, 2, d.data_bits, np.uint8)
    a = d.frame(bits)
    d.frame(1 - bits)  # another frame between does not leak into the next
    assert np.array_equal(d.frame(bits), a)
    assert np.array_equal(Downlink(standard="nr", n_rb=24).frame(bits), a)
    # Control: other bits give another frame.
    assert not np.array_equal(d.frame(1 - bits), a)


def test_a_payload_symbol_reads_back_as_its_points():
    # NR, one control symbol: symbol 0 is all CORESET stand-in (12 N points,
    # no fixed entries), symbol 1 all payload, so its 12 N subcarriers,
    # -6 N .. 6 N - 1 with DC occupied, are points[12 N : 24 N].
    d = Downlink(standard="nr", n_rb=24, constellation="qam64")
    n, occ = d.n_fft, 12 * d.n_rb
    bits = np.random.default_rng(7).integers(0, 2, d.data_bits, np.uint8)
    x, p = d.frame(bits), d.points(bits)
    cp_long, cp_short = 5 * n // 64, 9 * n // 128
    start = cp_long + n + cp_short
    grid = np.fft.fftshift(np.fft.fft(x[start : start + n])) / (
        n / np.sqrt(occ)
    )
    k = np.arange(-occ // 2, occ // 2) + n // 2
    assert np.allclose(grid[k], p[occ : 2 * occ], atol=1e-4)
    # Control: the symbol before it is not these points.
    assert not np.allclose(grid[k], p[:occ], atol=1e-2)


def test_the_payload_is_refused_by_its_reason():
    d = Downlink(n_rb=6)
    with pytest.raises(ValueError, match="data_bits"):
        d.frame(np.zeros(d.data_bits - 1, np.uint8))
    with pytest.raises(ValueError, match="0 or 1"):
        d.points(np.full(d.data_bits, 2, np.uint8))


def _c_reference(c_init, n, nc=1600):
    """c(n) by TS 38.211 5.2.1's recurrence, over plain lists."""
    x1 = [1] + [0] * 30
    x2 = [(c_init >> i) & 1 for i in range(31)]
    for i in range(nc + n):
        x1.append((x1[i + 3] + x1[i]) & 1)
        x2.append((x2[i + 3] + x2[i + 2] + x2[i + 1] + x2[i]) & 1)
    return np.array(x1[nc : nc + n], np.uint8) ^ np.array(
        x2[nc : nc + n], np.uint8
    )


@pytest.mark.parametrize("c_init", [0, 1, 0x1234567, 2**31 - 1])
def test_gold3gpp_is_the_printed_recurrence(c_init):
    got = np.asarray(Gold3gpp(c_init=c_init).generate(3000))
    assert np.array_equal(got, _c_reference(c_init, 3000))
    # Control: 1599 discarded outputs give another sequence.
    assert not np.array_equal(got, _c_reference(c_init, 3000, nc=1599))


def test_gold3gpp_refuses_a_c_init_past_31_bits():
    with pytest.raises(ValueError):
        Gold3gpp(c_init=2**31)
