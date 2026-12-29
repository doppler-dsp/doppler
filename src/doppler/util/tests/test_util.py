import numpy as np
import pytest

from doppler.util import random_bytes, random_ints, square_clip


def test_clamps_both_components():
    # Each component is independently limited to [-lin, lin].
    y = square_clip(5.0 + 1.0j, 2.0)
    assert y.real == 2.0  # 5 -> 2
    assert y.imag == 1.0  # 1 is within [-2, 2], unchanged


def test_negative_side():
    y = square_clip(-9.0 - 3.0j, 4.0)
    assert y.real == -4.0
    assert y.imag == -3.0


def test_passthrough():
    # Both components inside the box -> returned unchanged.
    y = square_clip(1.5 - 0.5j, 2.0)
    assert y.real == pytest.approx(1.5)
    assert y.imag == pytest.approx(-0.5)


def test_is_square_not_circular():
    # |y| exceeds lin but the imaginary part is inside the box, so only
    # the real part clamps. A circular (magnitude) clip would scale both
    # components and shrink the imaginary part.
    y = square_clip(10.0 + 1.0j, 3.0)
    assert y.real == 3.0
    assert y.imag == 1.0


# The numbers native/tests/util/test_util_core.c holds in its section 16: a
# seed gives the same data in C and in Python.
ONE = [30, 97, 57, 116, 8, 171, 65, 94, 238, 241, 108, 61]
LAST = [55, 113, 162, 178, 167, 10, 194, 93, 156, 4, 215, 1]
LENGTHS = [105, 728, 123, 599, 590, 869, 747, 297]
WIDE = [-609364008161785752, -8590076126109246761, -8375377846752761734]
FAR = [729114462312, 245226285178, 618353801814, 1097078540877]


def test_random_bytes_are_the_c_librarys():
    b = random_bytes(12)
    assert b.dtype == np.uint8
    assert b.tolist() == ONE
    assert random_bytes(12, seed=2**64 - 1).tolist() == LAST
    assert random_bytes(5, seed=1).tolist() == ONE[:5]
    assert random_bytes(12, seed=2).tolist() != ONE
    assert random_bytes(0).tolist() == []


def test_random_ints_are_the_c_librarys():
    v = random_ints(8, 1, 1017)
    assert v.dtype == np.int64
    assert v.tolist() == LENGTHS
    assert random_ints(3, -(2**63), 2**63 - 1, seed=1).tolist() == WIDE
    assert random_ints(4, 0, 2**40).tolist() == FAR
    assert random_ints(3, -4, -4).tolist() == [-4, -4, -4]


def test_one_seed_gives_bytes_and_ints_that_are_unrelated():
    words = random_bytes(512).view("<u8") ^ np.uint64(2**63)
    numbers = random_ints(64, -(2**63), 2**63 - 1).view(np.uint64)
    assert not np.isin(words, numbers).any()


def test_both_ends_come_up():
    assert set(random_ints(200, 3, 5).tolist()) == {3, 4, 5}


@pytest.mark.parametrize(
    ("args", "reason"),
    [
        ((5, 10, 1), "low is above high"),
        ((0, 1, 10), "n is 0"),
    ],
)
def test_random_ints_refuses_with_the_reason(args, reason):
    with pytest.raises(ValueError, match=reason):
        random_ints(*args)


@pytest.mark.parametrize("seed", [-1, 2**64])
def test_a_seed_outside_64_bits_is_refused(seed):
    with pytest.raises(OverflowError, match="seed"):
        random_bytes(4, seed=seed)
    with pytest.raises(OverflowError, match="seed"):
        random_ints(4, 0, 1, seed=seed)
