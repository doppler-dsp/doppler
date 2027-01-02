"""A record's `n` is the input sample its event was observed on, everywhere.

One table, a row an object. The truth is not one of the object's numbers: the
signal goes in one sample at a time, and the push after which a record is
there is the sample its event was observed on. Every other way of cutting the
same signal has to give the same records, to the bit but for the values of
`NEAR`.

What each object's event is, and that a part reports on its owner's, is in the
objects' own C tests.
"""

import numpy as np
import pytest

from doppler.telemetry.tests._placed import (
    FLAGGED,
    OBJECTS,
    START,
    N,
    changes,
    flags,
    flags_wrong,
    lateness,
    run,
    same,
)


@pytest.fixture(scope="module", params=OBJECTS)
def case(request):
    row = OBJECTS[request.param]
    x = row.signal()
    return request.param, x, row.make, *run(row.make, x, 1)


def test_a_record_is_on_the_sample_that_brought_it(case):
    _, _, _, recs, push = case
    assert recs.size > 100
    assert not lateness(recs, push).any()


@pytest.mark.parametrize("size", [1_000, 4_096, "random", N])
def test_the_blocks_leave_no_trace(case, size):
    name, x, make, recs, _ = case
    got, began = run(make, x, size)
    assert same(name, got, recs)
    # The case it rejects: the block's own index, which records carried.
    assert not np.array_equal(got["n"] - np.uint64(START), began)


def test_without_an_index_the_object_counts(case):
    name, x, make, recs, _ = case
    got, _ = run(make, x, 1_000, number=False)
    got["n"] += np.uint64(START)
    assert same(name, got, recs)


@pytest.mark.parametrize("name", FLAGGED)
def test_a_flag_is_recorded_when_it_changes(name):
    signal, make = FLAGGED[name]
    seen = flags(make, signal())
    assert seen
    for flag, (got, every) in seen.items():
        assert flags_wrong(got, every) == 0, flag
    assert max(changes(every).size for _, every in seen.values()) > 1
    # The case it rejects: the flags at every event.
    assert any(flags_wrong(every, every) for _, every in seen.values())
