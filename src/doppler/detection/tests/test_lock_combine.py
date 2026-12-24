"""LockCombine through the binding: what the C tests cannot see.

The sizing and its refusals are held in C (test_lock_combine_core.c). Here:
which objects can be watched, that a watched object stays alive, and that a
refusal reaches Python in words.
"""

import gc
import math
import sys

import numpy as np
import pytest

from doppler.detection import LockCombine, LockDet, LockReport
from doppler.dsss import Despreader
from doppler.track import CarrierNda, Costas, Dll, RateSync, SymbolSync

CODE = np.array([0, 1, 1, 0, 1, 0, 1], dtype=np.uint8)


def _up(flag):
    flag.step(1e9)
    return flag


def _flag():
    return LockDet(1.0, 1.0)


@pytest.mark.parametrize(
    "make",
    [
        _flag,
        lambda: Dll(CODE, 2),
        lambda: Costas(),
        lambda: CarrierNda(),
        lambda: SymbolSync(),
        lambda: RateSync(),
    ],
    ids=["LockDet", "Dll", "Costas", "CarrierNda", "SymbolSync", "RateSync"],
)
def test_the_lent_lock_is_the_objects_own(make):
    """Its size() reaches the object: stated rates change nothing else."""
    lock, obj = LockCombine(), make()
    lock.watch(_up(_flag()), obj)
    assert (lock.locked, lock.down) == (False, 2)
    before = obj.get_state()
    lock.set_rates(1, 100.0, 0.25, 0.125)
    after = obj.get_state()
    assert after != before
    # The three numbers are in the object's own blob.
    assert np.array([100.0, 0.25, 0.125]).tobytes() in after


def test_a_despreader_lends_both_of_its_locks():
    d, lock = Despreader(CODE, 2), LockCombine()
    lock.watch(d.code_lock, d.carrier_lock)
    lock.set_rates(0, 100.0, 0.25, 0.125)
    lock.set_rates(1, 200.0, 0.25, 0.125)
    blob = d.get_state()
    assert np.array([100.0, 0.25, 0.125]).tobytes() in blob
    assert np.array([200.0, 0.25, 0.125]).tobytes() in blob


def test_a_watched_flag_lives_as_long_as_it_is_watched():
    flags = [_flag() for _ in range(8)]
    free = [sys.getrefcount(f) for f in flags]
    lock = LockCombine()
    lock.watch(*flags)
    assert [sys.getrefcount(f) for f in flags] == [n + 1 for n in free]
    lock.watch(flags[0])
    assert [sys.getrefcount(f) for f in flags] == [free[0] + 1, *free[1:]]
    del lock
    gc.collect()
    assert [sys.getrefcount(f) for f in flags] == free


def test_temporaries_are_kept():
    lock = LockCombine()
    lock.watch(_up(_flag()), _flag(), _up(_flag()))
    gc.collect()
    _other = [_flag() for _ in range(100)]
    assert lock.down == 2


def test_a_refused_watch_keeps_the_flags_before():
    a, b = _up(_flag()), _flag()
    lock = LockCombine()
    lock.watch(a, b)
    with pytest.raises(ValueError, match="flag 1 is flag 0 again"):
        lock.watch(b, b)
    del a, b
    gc.collect()
    assert lock.down == 2


@pytest.mark.parametrize("bad", [None, 3, object()])
def test_what_has_no_lock_to_lend_is_refused(bad):
    with pytest.raises(TypeError):
        LockCombine().watch(bad)


def test_the_answer_needs_no_sizing():
    lock, flag = LockCombine(), _flag()
    assert (lock.locked, lock.down) == (False, 0)
    lock.watch(flag)
    assert (lock.locked, lock.down) == (False, 1)
    _up(flag)
    assert (lock.locked, lock.down) == (True, 0)
    assert all(math.isnan(x) for x in lock.report())


def test_size_and_report():
    a, b = _flag(), _flag()
    a.set_rates(4000, 0.01, 1e-3)
    b.set_rates(30000, 0.01, 1e-3)
    lock = LockCombine()
    lock.watch(a, b)
    lock.size([1e6])
    r = lock.report()
    assert isinstance(r, LockReport)
    assert 0 < r.drop_chance <= 1e-3
    loose = (a.n_down, b.n_down)
    lock.size([1e6, 1e6], drop=1e-9)
    assert a.n_down > loose[0] and b.n_down > loose[1]
    assert lock.report().loss_time > r.loss_time


def test_a_flag_without_rates_is_refused_with_the_next_step():
    a, b = _flag(), _flag()
    a.set_rates(4000, 0.01, 1e-3)
    lock = LockCombine()
    lock.watch(a, b)
    counts = (a.n_up, a.n_down)
    with pytest.raises(ValueError, match=r"flag 1 .* set_rates\(1, "):
        lock.size([1e6])
    assert (a.n_up, a.n_down) == counts
    lock.set_rates(1, 4000, 0.01, 1e-3)
    lock.size([1e6])


def test_symbolsync_states_its_own():
    sync, lock = SymbolSync(), LockCombine()
    sync.configure_lock(rolloff=0.35, esno_min_db=4.0, pfa=1e-3, pd=0.9)
    lock.watch(sync)
    lock.size([1e5])
    assert lock.report().drop_chance <= 1e-3
