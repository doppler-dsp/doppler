"""Bch — the binding, and the code the caller named.

`native/tests/bch/test_bch_core.c` holds the arithmetic and
`native/tests/bch_codec/test_bch_codec_core.c` the object. Here: the code
against a polynomial division written out in Python, that `decode` corrects
the caller's own array, and what is refused.
"""

from __future__ import annotations

import numpy as np
import pytest

from doppler.coding import Bch, Hamming


def _remainder(bits: np.ndarray, poly: int) -> int:
    """`bits(x)` modulo `poly`, by long division over GF(2)."""
    v = int("".join(str(b) for b in bits), 2)
    while v.bit_length() >= poly.bit_length():
        v ^= poly << (v.bit_length() - poly.bit_length())
    return v


@pytest.mark.parametrize(
    ("n", "poly", "invert", "filler"),
    [(63, 0xC5, 0x7F, 1), (15, 0x13, 0, 0), (40, 0xC5, 0, 0)],
)
def test_the_parity_is_the_remainder(n, poly, invert, filler):
    code = Bch(n=n, poly=poly, invert=invert, filler=filler)
    parity = poly.bit_length() - 1
    assert (code.n, code.k, code.length) == (n, n - parity, n + filler)
    rng = np.random.default_rng(1)
    for _ in range(50):
        bits = rng.integers(0, 2, code.k, dtype=np.uint8)
        word = code.encode(bits)
        assert (word[: code.k] == bits).all()
        r = _remainder(np.append(bits, np.zeros(parity, np.uint8)), poly)
        want = [((r ^ invert) >> i) & 1 for i in range(parity - 1, -1, -1)]
        assert word[code.k : n].tolist() == want
        assert not word[n:].any()


def test_decode_corrects_the_callers_array():
    code = Bch()
    sent = code.encode(np.ones(code.k, np.uint8))
    for i in range(code.n):
        word = sent.copy()
        word[i] ^= 1
        assert code.decode(word) == 1
        assert (word == sent).all()


def test_detecting_only_refuses_and_leaves_the_bits():
    code = Bch(correct=False)
    assert not code.correct
    word = code.encode(np.ones(code.k, np.uint8))
    assert code.decode(word) == 0
    word[5] ^= 1
    before = word.copy()
    assert code.decode(word) == -1
    assert (word == before).all()


def test_a_wrong_length_is_minus_two():
    code = Bch()
    assert code.decode(np.zeros(63, np.uint8)) == -2
    assert code.syndrome(np.zeros(65, np.uint8)) == -2


@pytest.mark.parametrize(
    "kw",
    [
        {"n": 64},  # two single errors with one syndrome
        {"poly": 0xC4},  # no x**0 term
        {"n": 7},  # no information bit
        {"n": 15, "poly": 0x13},  # the default invert is wider than the parity
    ],
)
def test_a_refused_code_raises_and_says_why(kw):
    with pytest.raises(ValueError, match="not a usable code"):
        Bch(**kw)


def test_hamming_is_bch_with_the_numbers_filled_in():
    assert (Hamming().n, Hamming().k, Hamming().correct) == (7, 4, True)
    ours, theirs = Hamming(parity=4), Bch(15, 0x13, 0, 0)
    bits = np.random.default_rng(4238).integers(0, 2, 11, dtype=np.uint8)
    word = ours.encode(bits)
    assert word.tolist() == theirs.encode(bits).tolist()
    assert Hamming(parity=6, n=20).k == 14
    word[[3, 9]] ^= 1
    assert Hamming(parity=4, correct=False).decode(word) == -1
    assert ours.decode(word) == 1  # two errors look like one


@pytest.mark.parametrize(
    "kw",
    [
        {"parity": 2},
        {"parity": 32},
        {"n": 3},
        {"n": 8},
        {"parity": 4, "n": 16},
    ],
)
def test_a_refused_hamming_code_names_the_range(kw):
    with pytest.raises(ValueError, match="parity must be 3 to 31"):
        Hamming(**kw)
