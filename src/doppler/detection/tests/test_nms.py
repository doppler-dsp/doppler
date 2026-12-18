"""Tests for the NMS object: the binding over the C core in nms_core.h.

Each test names the case it rejects.
"""

import numpy as np
import pytest

from doppler.detection import NMS


def _stream() -> np.ndarray:
    """A short stream with a plateau, a NaN and a rising run.

    Returns
    -------
    numpy.ndarray
        Eleven float32 samples. Used wherever a test needs a stream with peaks
        on each side of a split point.
    """
    return np.array([1, 9, 1, 7, 7, 3, np.nan, 2, 8, 1, 6], dtype=np.float32)


def test_create():
    obj = NMS()
    assert obj is not None


def test_context_manager():
    with NMS() as obj:
        assert obj is not None


def test_destroy():
    obj = NMS()
    obj.destroy()


def test_flush_takes_no_count():
    # Rejects a flush that accepts a count it cannot use: the number of
    # pending centres is the object's, not the caller's.
    obj = NMS(half_width=1)
    with pytest.raises(TypeError):
        obj.flush(1)


def test_pending_candidate_flushes_once():
    # [1, 9] at W = 1: centre 1 (the 9) has no right neighbour, so it is
    # decided only by flush. A second flush has nothing left. Rejects a
    # flush that emits nothing for the pending candidate, or one that
    # emits it twice.
    obj = NMS(half_width=1)
    idx, val = obj.update(np.array([1, 9], dtype=np.float32))
    assert len(idx) == 0 and len(val) == 0
    idx, val = obj.flush()
    assert idx.tolist() == [1]
    assert val.tolist() == [9.0]
    idx, val = obj.flush()
    assert len(idx) == 0 and len(val) == 0


def test_plateau_keeps_first():
    # [5, 7, 7, 7, 3] at W = 1 emits one peak, at the first 7. Rejects a
    # rule that keeps the last of a plateau.
    obj = NMS(half_width=1)
    idx, val = obj.update(np.array([5, 7, 7, 7, 3], dtype=np.float32))
    flush_idx, flush_val = obj.flush()
    assert idx.tolist() + flush_idx.tolist() == [1]
    assert val.tolist() + flush_val.tolist() == [7.0]


def test_floor_is_writable_and_half_width_is_not():
    # Rejects a floor that cannot be set after create, and a half_width that
    # can be changed under a live object (it sizes the deque).
    obj = NMS(half_width=1, floor=4.0)
    assert obj.floor == 4.0
    obj.floor = 2.0
    assert obj.floor == 2.0
    assert obj.half_width == 1
    with pytest.raises(AttributeError):
        obj.half_width = 3


def _run_split(split: int, half_width: int) -> tuple[list, list]:
    """Run the stream split at @p split, saving and restoring in between.

    Parameters
    ----------
    split : int
        Number of samples fed before the save.
    half_width : int
        W for both objects.

    Returns
    -------
    tuple[list, list]
        The indices and values of every peak, in order, flush included.
    """
    x = _stream()
    first = NMS(half_width=half_width)
    idx_a, val_a = first.update(x[:split])
    blob = first.get_state()
    second = NMS(half_width=half_width)
    second.set_state(blob)
    idx_b, val_b = second.update(x[split:])
    idx_f, val_f = second.flush()
    idx = idx_a.tolist() + idx_b.tolist() + idx_f.tolist()
    val = val_a.tolist() + val_b.tolist() + val_f.tolist()
    return idx, val


@pytest.mark.parametrize("half_width", [0, 1, 3])
def test_state_round_trip_at_every_split(half_width):
    # A save at any index, restored into a new object, gives the unsplit
    # peaks. Rejects a blob that drops the window, the NaN record or the
    # entries, since each split puts one of them at the cut.
    whole = NMS(half_width=half_width)
    idx_w, val_w = whole.update(_stream())
    idx_f, val_f = whole.flush()
    expected = (
        idx_w.tolist() + idx_f.tolist(),
        val_w.tolist() + val_f.tolist(),
    )
    for split in range(len(_stream()) + 1):
        assert _run_split(split, half_width) == expected, split


def test_state_blob_is_bytes_and_rejects_other_half_width():
    # Rejects a blob that restores into an object of another W: its deque
    # has a different capacity, so the restore must be refused.
    obj = NMS(half_width=1)
    obj.update(np.array([9, 1], dtype=np.float32))
    blob = obj.get_state()
    assert isinstance(blob, bytes)
    with pytest.raises(ValueError):
        NMS(half_width=2).set_state(blob)
