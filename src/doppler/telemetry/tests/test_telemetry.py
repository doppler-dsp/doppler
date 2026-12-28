"""Integration tests for doppler.telemetry.Telemetry.

The C-level contract (registry, decimation, wraparound, overrun, SPSC
threading) is covered by native/tests/test_telemetry_core.c; these tests
cover the Python binding surface: the structured-array read, the
name/id/decim plumbing, error translation, the capsule attach point, and
the producer/consumer split across real Python threads.
"""

import threading
from pathlib import Path

import numpy as np
import pytest

from doppler.telemetry import (
    Capture,
    MemoryCapture,
    Telemetry,
    read_capture,
)
from doppler.wfm import SampleClock

REC_DTYPE = np.dtype(
    [("n", "<u8"), ("value", "<f4"), ("probe", "<u2"), ("flags", "<u2")]
)


def test_create_and_capacity():
    tlm = Telemetry(1 << 12)
    assert tlm.capacity >= 1 << 12
    # capacity is a power of two (page rounding preserves this)
    assert tlm.capacity & (tlm.capacity - 1) == 0
    assert tlm.dropped == 0
    assert tlm.probe_count == 0


def test_create_rejects_bad_sizes():
    # One NULL from dp_tlm_create, so one exception type for all three:
    # `create_error` (gh-482) names it ValueError, because a rejected size is
    # what that NULL almost always means. The old binding said MemoryError
    # for the non-power-of-two case and ValueError for the others, from the
    # identical C return.
    with pytest.raises(ValueError):
        Telemetry(0)
    # A negative size never reaches dp_tlm_create: it is outside size_t, so
    # the binding refuses it (jm 0.125.0). `K` used to mask -4 into a huge
    # ring that create then rejected as a ValueError.
    with pytest.raises(OverflowError, match="out of range for size_t"):
        Telemetry(-4)
    # Any size from 1 up is a ring of exactly that many records; it need
    # not be a power of two (the ring rounds its mapping, not its capacity).
    assert Telemetry(3).capacity == 3


def test_probe_registry():
    tlm = Telemetry(1 << 12)
    a = tlm.probe("agc.gain_db")
    b = tlm.probe("sync.e", decim=4)
    assert (a, b) == (0, 1)
    assert tlm.probe("agc.gain_db", decim=8) == a  # idempotent
    assert tlm.probe_count == 2
    assert tlm.probe_id("sync.e") == b
    # BREAKING (v0.29.0/v0.30.0 shipped a probe_names() method): the registry
    # map is a property now. A declarative `type = "dict"` IS a property in
    # jm — a dict-returning method is not expressible — so this one follows
    # from the module going manifest-owned.
    assert tlm.probe_names == {"agc.gain_db": 0, "sync.e": 1}
    with pytest.raises(KeyError):
        tlm.probe_id("nope")
    with pytest.raises(ValueError):
        tlm.probe("x" * 64)  # overlong name
    with pytest.raises(ValueError):
        tlm.probe("x", decim=0)


def test_read_dtype_and_roundtrip():
    tlm = Telemetry(1 << 12)
    gid = tlm.probe("agc.gain_db")
    tlm.set_now(1000)
    tlm.emit(gid, 1.5)
    tlm.set_now(2000)
    tlm.emit(gid, -3.25)

    recs = tlm.read()
    assert recs.dtype == REC_DTYPE
    assert recs.dtype.itemsize == 16
    assert recs.shape == (2,)
    assert recs["n"].tolist() == [1000, 2000]
    assert recs["value"].tolist() == [1.5, -3.25]
    assert recs["probe"].tolist() == [gid, gid]
    assert recs["flags"].tolist() == [0, 0]
    assert tlm.emitted(gid) == 2

    # Drained: empty (but correctly-typed) array, non-blocking.
    empty = tlm.read()
    assert empty.shape == (0,)
    assert empty.dtype == REC_DTYPE


def test_read_partial():
    # BREAKING: the keyword is `n` (and 0, not -1, means "everything") — the
    # manifest names the C parameter and the Python keyword with one string.
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    for i in range(10):
        tlm.emit(pid, float(i))
    first = tlm.read(n=3)
    rest = tlm.read()
    assert first["value"].tolist() == [0.0, 1.0, 2.0]
    assert len(rest) == 7
    assert rest["value"].tolist() == [float(i) for i in range(3, 10)]


def test_decimation():
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x", decim=3)
    for i in range(10):
        tlm.emit(pid, float(i))
    # First event emits (phase primed), then every third.
    assert tlm.read()["value"].tolist() == [0.0, 3.0, 6.0, 9.0]


def test_overrun_drops_and_counts():
    tlm = Telemetry(256)
    pid = tlm.probe("x")
    cap = tlm.capacity
    for i in range(cap + 50):
        tlm.emit(pid, float(i))
    assert tlm.dropped == 50
    assert tlm.emitted(pid) == cap
    # The ring keeps the FIRST cap records (drop-new, never overwrite).
    recs = tlm.read()
    assert len(recs) == cap
    assert recs["value"][-1] == float(cap - 1)


def test_multi_probe_series_split():
    """The exemplary use case: two signals, split by probe id."""
    tlm = Telemetry(1 << 12)
    gid = tlm.probe("agc.gain_db")
    eid = tlm.probe("sync.e")
    for i in range(8):
        tlm.set_now(i * 100)
        tlm.emit(gid, -float(i))
        tlm.emit(eid, float(i) / 10)

    recs = tlm.read()
    gain = recs[recs["probe"] == tlm.probe_id("agc.gain_db")]
    err = recs[recs["probe"] == tlm.probe_id("sync.e")]
    assert gain["value"].tolist() == [-float(i) for i in range(8)]
    assert err["n"].tolist() == [i * 100 for i in range(8)]
    np.testing.assert_allclose(
        err["value"], np.arange(8, dtype=np.float32) / 10, rtol=1e-6
    )


def test_emit_unknown_probe_raises():
    tlm = Telemetry(1 << 12)
    with pytest.raises(ValueError):
        tlm.emit(0, 1.0)  # nothing registered yet


# --- Range tests for the hand-owned binding (#2270, #2271, #2272) ----------
#
# telemetry_ext_dp_tlm.c is a sacred fragment, so jm's generated range test
# (gh-2144) never reached it: `emit` cast a `long` straight to int32_t and
# `probe` / `set_decim` parsed a uint32_t through `k`, which masks. Each
# wrapped into a value that looked valid. OverflowError is an ArithmeticError,
# not a ValueError, so these tests also tell "refused as out of range" apart
# from the registry's own ValueError for an in-range miss.

# One past each end of int32_t, and +-2**32, which the bare cast aliased
# onto probe 0.
BAD_IDS = [2**31, -(2**31) - 1, 2**32, -(2**32)]

# What `k` masked into a plausible decimation: -1 became 4294967295, 2**32 + 3
# became 3, and +-2**32 became 0 (a different error from the right cause).
BAD_DECIMS = [-1, 2**32, 2**32 + 3, -(2**32)]


@pytest.mark.parametrize("bad", BAD_IDS)
def test_emit_refuses_an_id_outside_int32(bad):
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    with pytest.raises(OverflowError):
        tlm.emit(bad, 1.0)
    # Refused before the ring was touched: 2**32 used to record into probe 0.
    assert tlm.emitted(pid) == 0
    assert len(tlm.read()) == 0


@pytest.mark.parametrize("edge", [2**31 - 1, -(2**31)])
def test_emit_reaches_the_registry_at_the_int32_edges(edge):
    tlm = Telemetry(1 << 12)
    tlm.probe("x")
    # In range for int32_t, so the range test passes and the registry, which
    # never issued this id, refuses it: a ValueError, not an OverflowError.
    with pytest.raises(ValueError):
        tlm.emit(edge, 1.0)


@pytest.mark.parametrize("bad", BAD_DECIMS)
def test_probe_refuses_a_decim_outside_uint32(bad):
    tlm = Telemetry(1 << 12)
    with pytest.raises(OverflowError):
        tlm.probe("x", decim=bad)
    # Not registered with a wrapped decimation either.
    assert tlm.probe_count == 0


def test_probe_accepts_the_uint32_edges():
    tlm = Telemetry(1 << 12)
    assert tlm.probe("lo", decim=1) == 0
    assert tlm.probe("hi", decim=2**32 - 1) == 1
    with pytest.raises(ValueError):  # in range; the core refuses 0
        tlm.probe("zero", decim=0)


@pytest.mark.parametrize("bad", BAD_DECIMS)
def test_set_decim_refuses_a_decim_outside_uint32(bad):
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x", decim=3)
    with pytest.raises(OverflowError):
        tlm.set_decim("x", bad)
    # The running probe keeps its factor: the first event, then every third.
    for i in range(10):
        tlm.emit(pid, float(i))
    assert tlm.read()["value"].tolist() == [0.0, 3.0, 6.0, 9.0]


def test_set_decim_accepts_the_uint32_edges():
    tlm = Telemetry(1 << 12)
    tlm.probe("x")
    tlm.set_decim("x", 2**32 - 1)
    tlm.set_decim("x", 1)
    with pytest.raises(ValueError):  # in range; the core refuses 0
        tlm.set_decim("x", 0)


# A size_t / uint64_t argument outside its C range. `K` used to MASK these:
# -1 became 2**64 - 1 and 2**64 + 5 became 5, so read(2**64 + 5) quietly
# drained five records. jm 0.125.0's binding range-checks before the cast.
BAD_COUNTS = [-1, 2**64, 2**64 + 5]


@pytest.mark.parametrize("bad", BAD_COUNTS)
def test_read_refuses_a_count_outside_size_t(bad):
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    for i in range(8):
        tlm.emit(pid, float(i))
    with pytest.raises(OverflowError, match="out of range for size_t"):
        tlm.read(bad)
    # Refused before the drain: every record is still there.
    assert len(tlm.read()) == 8


@pytest.mark.parametrize("bad", BAD_COUNTS)
def test_set_now_refuses_an_index_outside_uint64(bad):
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    tlm.set_now(7)
    with pytest.raises(OverflowError, match="out of range for uint64_t"):
        tlm.set_now(bad)
    # The stamp is unchanged: the next record still carries 7.
    tlm.emit(pid, 1.0)
    assert tlm.read()["n"].tolist() == [7]


def test_set_now_accepts_the_uint64_edges():
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    for edge in (0, 2**64 - 1):
        tlm.set_now(edge)
        tlm.emit(pid, 1.0)
    assert tlm.read()["n"].tolist() == [0, 2**64 - 1]


@pytest.mark.parametrize("bad", BAD_COUNTS)
def test_read_dict_refuses_a_count_outside_size_t(bad):
    # read() is the spec: read_dict() converts `n` the same way and raises
    # the same OverflowError, so a wrapped count never drains the ring.
    tlm = Telemetry(1 << 12)
    pid = tlm.probe("x")
    for i in range(8):
        tlm.emit(pid, float(i))
    with pytest.raises(OverflowError, match=r"n: .* out of range for size_t"):
        tlm.read_dict(bad)
    assert tlm.read_dict()["x"].size == 8


def test_stats_takes_no_arguments():
    # stats() was METH_VARARGS and silently ignored whatever it was given.
    tlm = Telemetry(1 << 12)
    assert tlm.stats().capacity >= 1
    with pytest.raises(TypeError):
        tlm.stats(1)


def test_destroy_then_use_raises():
    tlm = Telemetry(1 << 12)
    tlm.destroy()
    tlm.destroy()  # idempotent
    with pytest.raises(RuntimeError):
        tlm.read()
    with pytest.raises(RuntimeError):
        tlm.probe("x")


def test_capsule_attach_point():
    tlm = Telemetry(1 << 12)
    cap = tlm._capsule
    assert type(cap).__name__ == "PyCapsule"


def test_producer_consumer_threads():
    """SPSC across real threads: emit in one, read in another."""
    tlm = Telemetry(1 << 14)
    pid = tlm.probe("x")
    n_events = 20000

    def produce():
        for i in range(n_events):
            tlm.set_now(i)
            tlm.emit(pid, float(i % 1000))

    got = []
    t = threading.Thread(target=produce)
    t.start()
    while t.is_alive():
        got.append(tlm.read())
    t.join()
    got.append(tlm.read())  # tail after the join

    recs = np.concatenate(got)
    assert len(recs) + tlm.dropped == n_events
    # In-order delivery: stamped sample indices strictly increase.
    assert np.all(np.diff(recs["n"].astype(np.int64)) > 0)


class TestReadDict:
    """Grouping by probe name — the split that every consumer used to write.

    The regrouping itself is C (``dp_tlm_demux``, proven in
    ``native/tests/dp_tlm/test_dp_tlm_core.c``); what is checked here is the
    marshalling the binding adds: the key set, the two value shapes, and that
    it drains exactly as ``read()`` does.
    """

    def test_groups_by_name_and_matches_read(self):
        tlm = Telemetry(1 << 12)
        e = tlm.probe("sync.e")
        lock = tlm.probe("sync.lock")
        tlm.set_now(7)
        tlm.emit(e, 0.5)
        tlm.emit(lock, 1.0)
        tlm.set_now(9)
        tlm.emit(e, 0.25)

        d = tlm.read_dict()
        assert sorted(d) == ["sync.e", "sync.lock"]
        assert [float(v) for v in d["sync.e"]] == [0.5, 0.25]
        assert [float(v) for v in d["sync.lock"]] == [1.0]
        assert d["sync.e"].dtype == np.float32

    def test_every_registered_probe_gets_a_key(self):
        """A silent probe is an empty array, not a missing key.

        An absent key reads as "no such probe", which is a different and
        wrong statement — and it would break a plotting loop on the first
        block where a probe happened not to fire.
        """
        tlm = Telemetry(1 << 12)
        e = tlm.probe("sync.e")
        tlm.probe("sync.lock")  # registered, never emitted
        tlm.emit(e, 1.0)

        d = tlm.read_dict()
        assert sorted(d) == ["sync.e", "sync.lock"]
        assert d["sync.lock"].size == 0

    def test_index_pairs_sample_numbers_with_values(self):
        tlm = Telemetry(1 << 12)
        e = tlm.probe("sync.e")
        tlm.set_now(100)
        tlm.emit(e, 1.0)
        tlm.set_now(200)
        tlm.emit(e, 2.0)

        n, v = tlm.read_dict(index=True)["sync.e"]
        assert [int(x) for x in n] == [100, 200]
        assert [float(x) for x in v] == [1.0, 2.0]
        assert n.dtype == np.uint64

    def test_it_drains_like_read(self):
        tlm = Telemetry(1 << 12)
        e = tlm.probe("sync.e")
        tlm.emit(e, 1.0)

        assert tlm.read_dict()["sync.e"].size == 1
        assert tlm.read_dict()["sync.e"].size == 0  # consumed
        assert tlm.read().size == 0

    def test_n_limits_the_drain(self):
        tlm = Telemetry(1 << 12)
        e = tlm.probe("sync.e")
        for i in range(5):
            tlm.emit(e, float(i))

        assert tlm.read_dict(2)["sync.e"].size == 2
        assert tlm.read_dict()["sync.e"].size == 3  # the remainder

    def test_interleaved_probes_keep_their_own_order(self):
        """The property a per-probe filter and a one-pass demux differ on."""
        tlm = Telemetry(1 << 12)
        a = tlm.probe("a")
        b = tlm.probe("b")
        for i in range(4):
            tlm.emit(a, float(i))
            tlm.emit(b, float(-i))

        d = tlm.read_dict()
        assert [float(v) for v in d["a"]] == [0.0, 1.0, 2.0, 3.0]
        assert [float(v) for v in d["b"]] == [0.0, -1.0, -2.0, -3.0]

    def test_no_probes_is_an_empty_dict(self):
        assert Telemetry(1 << 12).read_dict() == {}

    def test_destroyed_context_raises(self):
        tlm = Telemetry(1 << 12)
        tlm.probe("x")
        tlm.destroy()
        with pytest.raises(RuntimeError, match="destroyed"):
            tlm.read_dict()


class TestTimestamps:
    """An event's timestamp is its own block's, not the start of the run's."""

    FS = 11e6
    BLOCK = 4096

    def _capture(self, events, fs=FS):
        tlm = Telemetry(1 << 8)
        p = tlm.probe("rx.x")
        clock = None if fs is None else SampleClock(fs)
        cap = MemoryCapture(tlm, 64, clock)
        for n in events:
            tlm.set_now(int(n))
            tlm.emit(p, 0.0)
        cap.close()
        return cap

    def _stamps(self, cap, rows):
        return cap.read_dict(blocks=rows)["rx.x"][0]

    def test_a_clock_off_nominal_is_held_within_a_sample(self):
        # 10 s of a clock 10 ppm fast, from an index above 2**37, stamped
        # with Unix nanoseconds a block.
        base, t0 = 2**37 + 5, 1_790_000_000_000_000_000
        true_ns = 1e9 / (self.FS * (1 + 10e-6))
        n_blk = int(10 * self.FS / self.BLOCK)
        blocks = [
            (base + k * self.BLOCK, t0 + round(k * self.BLOCK * true_ns))
            for k in range(n_blk)
        ]
        off = np.random.default_rng(1).integers(0, n_blk * self.BLOCK, 5000)
        cap = self._capture(base + off)
        truth = np.rint(off * true_ns).astype(np.int64)

        def worst(rows):
            got = self._stamps(cap, rows).astype(np.int64) - t0
            return np.abs(got - truth).max() / true_ns

        assert worst(blocks) < 0.1
        # The case it rejects: one timestamp, at the start of the run.
        assert worst(blocks[:1]) > 1000

    def test_before_the_first_block_is_no_time(self):
        t = self._stamps(self._capture([5, 10], 1e9), [(10, 7)])
        assert t.dtype == np.dtype("M8[ns]")
        assert np.isnat(t).tolist() == [True, False]
        assert int(t[1].astype("int64")) == 7

    def test_a_block_without_a_time_gives_none(self):
        # Samples lost before 200, and no timestamp for what follows: not
        # the time the block at 0 would run on to.
        cap = self._capture([50, 210], 1e9)
        t = self._stamps(cap, [(0, 0), (200, None)])
        assert int(t[0].astype("int64")) == 50
        assert np.isnat(t[1])
        run_on = self._stamps(cap, [(0, 0)])
        assert int(run_on[1].astype("int64")) == 210

    def test_the_rows_can_be_numpy(self):
        rows = np.array([[0, 100], [64, 200]])
        t = self._stamps(self._capture([0, 64], 1e6), rows)
        assert t.astype("int64").tolist() == [100, 200]

    @pytest.mark.parametrize("rows", [[], [(5, 0), (5, 9)], [(9, 0), (5, 1)]])
    def test_blocks_that_do_not_rise_are_refused(self, rows):
        with pytest.raises(ValueError, match="rising"):
            self._capture([5]).read_dict(blocks=rows)

    @pytest.mark.parametrize("rows", [5, [5], [(1,)], [("a", 0)], [(-1, 0)]])
    def test_rows_of_another_shape_are_refused(self, rows):
        with pytest.raises((TypeError, OverflowError)):
            self._capture([5]).read_dict(blocks=rows)

    def test_no_sample_rate_is_refused(self):
        with pytest.raises(ValueError, match="no sample rate"):
            self._capture([5], None).read_dict(blocks=[(0, 0)])


class TestReadingAFileBack:
    def _file(self, tmp_path):
        path = tmp_path / "rx.tlm"
        tlm = Telemetry(1 << 8)
        p = tlm.probe("rx.x")
        tlm.probe("rx.silent")
        with Capture(tlm, 64, path, SampleClock(1e6)):
            for k in range(3):
                tlm.set_now(64 * k)
                tlm.emit(p, float(k))
        return path

    def test_read_capture(self, tmp_path):
        path = self._file(tmp_path)
        assert read_capture(path)["rx.x"].tolist() == [0.0, 1.0, 2.0]
        assert read_capture(str(path))["rx.silent"].size == 0
        t, v = read_capture(path, index=True)["rx.x"]
        assert t.dtype == np.uint64
        assert t.tolist() == [0, 64, 128]
        rows = [(0, 100), (128, 200_000)]
        t, v = read_capture(path, blocks=rows)["rx.x"]
        assert t.astype("int64").tolist() == [100, 64_100, 200_000]
        assert v.tolist() == [0.0, 1.0, 2.0]

    def test_what_is_loaded_is_what_was_written(self, tmp_path):
        path = self._file(tmp_path)
        cap = MemoryCapture.load(path)
        assert cap.records().tobytes() == path.read_bytes()
        assert cap.count == 3
        assert cap.dropped == 0
        cap.close()

    def test_refusals(self, tmp_path):
        with pytest.raises(FileNotFoundError):
            MemoryCapture.load(tmp_path / "none.tlm")
        path = self._file(tmp_path)
        path.write_bytes(path.read_bytes()[:-16])
        with pytest.raises(ValueError, match="not all of one"):
            read_capture(path)


class TestCadenceAndCsv:
    def _run(self, cap_of, tlm):
        a, b = tlm.probe("rx.a"), tlm.probe("rx.b")
        tlm.set_cadence("rx.a", 100, "last,max")
        with cap_of(tlm) as cap:
            for n in range(0, 500, 50):
                tlm.set_now(n)
                if n < 250:
                    tlm.emit(a, n / 7)
                if n % 100 == 0:
                    tlm.emit(b, n)
        return cap

    def test_a_table_reads_back_to_the_records(self, tmp_path):
        tlm = Telemetry(1 << 8)
        cap = self._run(lambda t: MemoryCapture(t, 50, None), tlm)
        out = tmp_path / "rx.csv"
        cap.write_csv(out)
        got = np.genfromtxt(out, delimiter=",", names=True, dtype=np.float32)
        assert (
            out.read_text("utf-8").splitlines()[0]
            == "sample,rx.a,rx.b,rx.a.max"
        )
        assert got["sample"].tolist() == [0, 100, 200, 300, 400]
        d = cap.read_dict()
        # The register holds on to the end; the greatest value does not.
        assert got["rxa"][:3].tolist() == d["rx.a"].tolist()
        assert got["rxa"][3:].tolist() == [d["rx.a"][-1]] * 2
        assert got["rxamax"][:3].tolist() == d["rx.a.max"].tolist()
        assert np.isnan(got["rxamax"][3:]).all()

    def test_a_file_writes_the_same_table(self, tmp_path):
        out = [tmp_path / "m.csv", tmp_path / "f.csv"]
        path = tmp_path / "rx.tlm"
        for f, make in zip(
            out,
            (
                lambda t: MemoryCapture(t, 50, None),
                lambda t: Capture(t, 50, path, None),
            ),
        ):
            self._run(make, Telemetry(1 << 8)).write_csv(f)
        assert out[0].read_bytes() == out[1].read_bytes()
        MemoryCapture.load(path).write_csv(out[0], "rx.b")
        assert out[0].read_text("utf-8").splitlines()[:2] == [
            "sample,rx.b",
            "0,0",
        ]

    def test_seconds_are_the_sample_again(self, tmp_path):
        """For a day at 12 MSa/s, in the arrays, in the table and from a file;
        a rate comes from the clock or from the caller. Sabotage: the column
        in 9 digits, as a value is, is red."""
        fs = 12e6
        day = int(86400 * fs)
        at = [0, 1, 7, 12_000_001, day - 12_345, day - 1, day]
        path = tmp_path / "day.tlm"
        tlm = Telemetry(1 << 8)
        a = tlm.probe("rx.a")
        with Capture(tlm, 1, path, SampleClock(fs)):
            for n in at:
                tlm.set_now(n)
                tlm.emit(a, 1.0)
        cap = MemoryCapture.load(path)
        for t in (
            cap.read_dict(seconds=True)["rx.a"][0],
            read_capture(path, seconds=True)["rx.a"][0],
        ):
            assert t.dtype == np.float64
            assert np.round(t * fs).astype(np.uint64).tolist() == at
        out = tmp_path / "day.csv"
        cap.write_csv(out, seconds=True)
        rows = [r.split(",") for r in out.read_text("utf-8").splitlines()]
        assert rows[0] == ["sample", "seconds", "rx.a"]
        assert [int(r[0]) for r in rows[1:]] == at
        assert [round(float(r[1]) * fs) for r in rows[1:]] == at
        # The caller's rate, over the clock's.
        t, _ = cap.read_dict(seconds=True, fs=1.0)["rx.a"]
        assert t.tolist() == at

    @pytest.mark.parametrize("load", [False, True])
    def test_a_filed_table_takes_the_callers_rate(self, tmp_path, load):
        """Over the clock's, and the clock's without one: from the capture
        that wrote the file, which reads it back, and from the file loaded.
        Sabotage: the capture's reload not given fs, or the clock's rate
        first, is red."""
        path = tmp_path / "x.tlm"
        tlm = Telemetry(1 << 8)
        a = tlm.probe("rx.a")
        cap = Capture(tlm, 1, path, SampleClock(1e3))
        for n in (0, 500):
            tlm.set_now(n)
            tlm.emit(a, 1.0)
        cap.close()
        table = MemoryCapture.load(path) if load else cap
        out = tmp_path / "x.csv"
        for more, last in (({}, 0.5), ({"fs": 250.0}, 2.0)):
            table.write_csv(out, seconds=True, **more)
            rows = out.read_text("utf-8").splitlines()
            assert [float(r.split(",")[1]) for r in rows[1:]] == [0.0, last]

    def test_seconds_ask_for_a_rate(self, tmp_path):
        tlm = Telemetry(1 << 8)
        a = tlm.probe("rx.a")
        with MemoryCapture(tlm, 50, None) as cap:
            tlm.set_now(50)
            tlm.emit(a, 1.0)
        with pytest.raises(ValueError, match="give fs"):
            cap.read_dict(seconds=True)
        with pytest.raises(ValueError, match="fs"):
            cap.write_csv(tmp_path / "x.csv", seconds=True)
        for bad in (-1.0, float("nan"), float("inf")):
            with pytest.raises(ValueError):
                cap.read_dict(seconds=True, fs=bad)
            with pytest.raises(ValueError):
                cap.write_csv(tmp_path / "x.csv", seconds=True, fs=bad)
        with pytest.raises(ValueError, match="ask for one"):
            cap.read_dict(index=True, seconds=True, fs=1.0)
        assert cap.read_dict(seconds=True, fs=100.0)["rx.a"][0].tolist() == [
            0.5
        ]
        # Off the ring nothing knows the rate.
        tlm.emit(a, 2.0)
        with pytest.raises(ValueError, match="give fs"):
            tlm.read_dict(seconds=True)
        t, v = tlm.read_dict(seconds=True, fs=100.0)["rx.a"]
        assert (t.tolist(), v.tolist()) == ([0.5], [2.0])

    def test_a_capture_is_not_replaced_by_its_table(self, tmp_path):
        """By the one that wrote it, or one loaded from it, and by any name:
        the table would take the place of the records."""
        path = tmp_path / "rx.tlm"
        wrote = self._run(lambda t: Capture(t, 50, path, None), Telemetry(256))
        side = Path(f"{path}-meta")
        before = path.read_bytes(), side.read_bytes()
        (tmp_path / "sub").mkdir()
        other = tmp_path / "sub" / ".." / "rx.tlm"
        for cap in (wrote, MemoryCapture.load(path)):
            for own in (path, side, other):
                with pytest.raises(ValueError):
                    cap.write_csv(own)
        assert (path.read_bytes(), side.read_bytes()) == before
        MemoryCapture.load(path).write_csv(tmp_path / "rx.csv")

    def test_refusals(self, tmp_path):
        tlm = Telemetry(1 << 8)
        tlm.probe("rx.a")
        for bad in ("median", "", "last,"):
            with pytest.raises(ValueError):
                tlm.set_cadence("rx.a", 100, bad)
        cap = MemoryCapture(tlm, 50, None)
        with pytest.raises(ValueError, match="close the capture"):
            cap.write_csv(tmp_path / "x.csv")
        cap.close()
        with pytest.raises(ValueError):
            cap.write_csv(tmp_path / "x.csv", "rx.b")
