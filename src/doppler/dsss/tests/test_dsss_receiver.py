"""DsssReceiver: the single-object form of search -> Dll(segments) ->
RateConverter -> MpskReceiver. Uses this repo's own validated CCSDS
Gold-code/SEED=6/CN0=97dB-Hz signal as the
known-good fixture -- if this test's DsssReceiver-based decode disagrees
with that validated operating point, something in the composed object's
wiring is wrong, not the underlying DSP (already covered by Correlator/
Dll/MpskReceiver's own tests). A frame/push composition, not a simple
block-`execute` shape, so the state-serialization round trip is
bespoke here rather than in the generic `test_state_serialization.py`
matrix.
"""

import warnings

import numpy as np
import pytest

from doppler.dsss import DsssReceiver
from doppler.track.tests._mpsk_rx_harness import coherent_errors
from doppler.wfm import Gold

SF = 1023
CHIP_RATE = 3.0e6
SYM_RATE = 2100.0
SPC = 2
FS = CHIP_RATE * SPC
TE = SF * SPC
TSYM = FS / SYM_RATE
DOPPLER_HZ = 50.0
PRE_SILENCE = TE * 20 + 737
CN0_DBHZ = 97.0
SEED = 6
N_SYM = 3500

CODE = np.asarray(Gold().generate(SF)).astype(np.uint8)
_CSIGN = np.where(CODE & 1, -1.0, 1.0)


def _make_signal(cn0_dbhz, seed):
    rng = np.random.default_rng(seed)
    n = int(N_SYM * TSYM) + 2 * TE
    idx = np.arange(n)
    data = (rng.integers(0, 2, N_SYM + 4) * 2 - 1).astype(float)
    si = np.clip(np.floor(idx / TSYM).astype(int), 0, len(data) - 1)
    cph = (idx / SPC).astype(int) % SF
    sig = data[si] * _CSIGN[cph] * np.exp(2j * np.pi * (DOPPLER_HZ / FS) * idx)
    amp_snr = np.sqrt(10.0 ** (cn0_dbhz / 10.0) / FS)
    sigma = 1.0 / amp_snr
    total_n = int(PRE_SILENCE) + n
    noise = (sigma / np.sqrt(2.0)) * (
        rng.standard_normal(total_n) + 1j * rng.standard_normal(total_n)
    )
    x = np.concatenate([np.zeros(int(PRE_SILENCE)), sig]).astype(
        np.complex64
    ) + noise.astype(np.complex64)
    return x, data


def _new_receiver():
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)
        return DsssReceiver(
            CODE,
            chip_rate=CHIP_RATE,
            symbol_rate=SYM_RATE,
            sample_rate=FS,
            cn0_dbhz=55.0,
            doppler_uncertainty=100.0,
            segments=4,
            sps=8,
        )


def test_create_defaults():
    rx = _new_receiver()
    assert rx.tracking == 0
    assert rx.segments == 4
    assert rx.sps == 8
    # `n` lands in MpskReceiver's `m_out` slot, and the cascade rebuild
    # changed what that means: terminal outputs per symbol now, not the
    # retired NDA arm's dumps per symbol. So it is derived as the
    # coherent-bound default (8), not the old "largest divisor of sps in
    # {4,2,1}" -- which gave 4 here and did not decode at all.
    assert rx.n == 8
    assert rx.chip_phase == 0.0


def test_context_manager():
    with _new_receiver() as rx:
        assert rx.tracking == 0


def test_only_signal_params_required():
    """code/chip_rate/symbol_rate are the only required constructor args --
    everything else defaults, matching this object's own "just works"
    design (sample_rate defaults to 2x chip_rate, segments/sps to their own
    validated defaults)."""
    rx = DsssReceiver(CODE, chip_rate=CHIP_RATE, symbol_rate=SYM_RATE)
    assert rx.tracking == 0
    assert rx.segments == 4
    assert rx.sps == 8


def test_acquires_and_decodes():
    """Streaming the story's own validated signal through one
    DsssReceiver locks and decodes cleanly at the operating point the
    four-object chain was validated at."""
    x, data = _make_signal(CN0_DBHZ, SEED)
    rx = _new_receiver()

    syms = []
    chunk = TE
    for pos in range(0, len(x) - chunk, chunk):
        out = rx.steps(x[pos : pos + chunk])
        if len(out):
            syms.append(out)
    syms = np.concatenate(syms) if syms else np.zeros(0, dtype=np.complex64)

    assert rx.tracking == 1
    assert len(syms) > 100
    assert rx.cn0_dbhz_est > 0.0

    # The meter detects the lag and the sign; None is a refusal.
    sent = (data < 0).astype(np.uint8)  # +1 is BPSK's symbol 0
    got = coherent_errors(syms, sent, 2, len(syms) // 2, lag_span=100)
    assert got is not None, "the data was not found in the symbols"
    errors, symbols = got
    assert errors < 0.01 * symbols, f"{errors} errors in {symbols} symbols"


def test_reset_returns_to_searching():
    x, _data = _make_signal(CN0_DBHZ, SEED)
    rx = _new_receiver()
    chunk = TE
    for pos in range(0, len(x) - chunk, chunk):
        rx.steps(x[pos : pos + chunk])
        if rx.tracking:
            break
    assert rx.tracking == 1

    rx.reset()
    assert rx.tracking == 0
    assert rx.chip_phase == 0.0


def test_state_roundtrip_while_tracking():
    """Bespoke round trip (this is a frame/push composition, not a simple
    block-execute object -- so a bespoke test rather than the generic
    test_state_serialization.py matrix)."""
    x, _data = _make_signal(CN0_DBHZ, SEED)
    rx = _new_receiver()
    chunk = TE
    for pos in range(0, len(x) - chunk, chunk):
        rx.steps(x[pos : pos + chunk])
        if rx.tracking:
            break
    assert rx.tracking == 1

    blob = rx.get_state()
    rx2 = _new_receiver()
    rx2.set_state(blob)
    assert rx2.tracking == 1
    assert rx2.chip_phase == pytest.approx(rx.chip_phase)
    assert rx2.segments == rx.segments
    assert rx2.sps == rx.sps

    with pytest.raises(ValueError):
        rx2.set_state(b"\x00" * len(blob))

    with pytest.raises(TypeError):
        rx2.set_state("not bytes")


def test_state_roundtrip_while_searching():
    rx = _new_receiver()
    blob = rx.get_state()
    rx2 = _new_receiver()
    rx2.set_state(blob)
    assert rx2.tracking == 0


@pytest.mark.parametrize("sps", [0, 1])
def test_sps_below_two_is_refused_not_aborted(sps):
    """An unbuildable ``sps`` raises, and does not take the process with it.

    ``sps = 1`` used to reach ``dp_mpsk_receiver_create()``, whose
    argument-error NULL went through the abort-on-OOM helper ``dp_xnn()``
    and **SIGABRTed the interpreter** — exit 134, no exception, no
    traceback, nothing on stderr (gh-782). A library that aborts its host
    on a legal-looking argument leaves the caller no way to recover, so
    the regression worth pinning is not the message but the fact that
    control comes back at all.

    Two is the floor because it is the smallest legal ``m_out`` and
    ``MpskReceiver`` requires ``sps >= m_out``; below it there is no
    receiver to build, which is what the constructor now says.
    """
    with pytest.raises(ValueError, match="sps >= 2"):
        DsssReceiver(
            code=CODE, chip_rate=CHIP_RATE, symbol_rate=SYM_RATE, sps=sps
        )


def test_odd_sps_still_builds():
    """The gh-782 fix must not have widened into a parity rule.

    An earlier round of this same bug made every ODD ``sps`` abort, and it
    was fixed by flooring the derived ``m_out`` at 2. The guard added for
    ``sps = 1`` is a floor, not a parity test — so 5 must still build,
    and this is what says the two fixes did not collide.
    """
    rx = DsssReceiver(
        code=CODE, chip_rate=CHIP_RATE, symbol_rate=SYM_RATE, sps=5
    )
    assert rx is not None


# Each receiver at a configuration it builds. A case below changes ONE
# argument, so the refusal is that argument's; the base is built first, so a
# base the receiver refuses fails here rather than passing every case.
_RX_BASE = {
    "DsssReceiver": {"chip_rate": 1.023e6, "symbol_rate": 1e3},
    "AsyncDsssReceiver": {
        "chip_rate": 1.023e6,
        "symbol_rate": 1e3,
        "frame": None,
    },
}
_ALL = tuple(_RX_BASE)
_ASYNC = ("AsyncDsssReceiver",)
_SEARCHING = ("DsssReceiver", "AsyncDsssReceiver")
_NAN = float("nan")

# (classes, the one argument changed, what the message must name). Before
# doppler#2103 most of these took the interpreter down (SIGABRT), from a
# dp_xnn build under create or later in the stream; the PR body lists each.
_REFUSALS = [
    (_ALL, {"code": np.array([1], np.uint8)}, "a code of at least 2 chips"),
    (_ALL, {"chip_rate": _NAN}, "a finite chip_rate > 0"),
    (_ALL, {"symbol_rate": _NAN}, "a finite symbol_rate > 0"),
    (_ALL, {"sps": 1}, "sps >= 2"),
    (_ALL, {"pfa": 2.0}, "0 < pfa < 1"),
    (_ALL, {"pfa": 0.0}, "0 < pfa < 1"),
    (_ALL, {"pd": 1.5}, "0 < pd < 1"),
    (_SEARCHING, {"cn0_dbhz": _NAN}, "a finite cn0_dbhz"),
    (
        _SEARCHING,
        {"doppler_uncertainty": _NAN},
        "a finite doppler_uncertainty >= 0",
    ),
    (_ASYNC, {"carrier_freq_hz": 1e-305}, "above sample_rate / 2"),
    (_ASYNC, {"carrier_freq_hz": 5e-324}, "above sample_rate / 2"),
    (_ASYNC, {"symbol_rate": 1e-6}, "at most 2\\^20 Dll partials"),
    # The cap holds at one segment too, where the aid is off but the
    # chain's resampling ratio still depends on it.
    (_ASYNC, {"symbol_rate": 1e-6, "segments": 1}, "at most 2\\^20"),
    # A tiny rate underflowed the chain's ratio to 0, and a rate past the
    # chip rate sized its scratch at ~4e12 samples: both aborted.
    (_ASYNC, {"symbol_rate": 5e-324}, "at most 2\\^20 Dll partials"),
    (("DsssReceiver",), {"symbol_rate": 5e-324}, "a normal double"),
    (_ALL, {"symbol_rate": 1e15}, "symbol_rate > 0 and <= chip_rate"),
    (
        ("AsyncDsssReceiver",),
        {"refine_n_fft": 0},
        "refine_n_fft >= 1",
    ),
    (
        ("AsyncDsssReceiver",),
        {"refine_zero_pad": 0},
        "refine_zero_pad >= 1",
    ),
    (
        ("AsyncDsssReceiver",),
        {"refine_samples_per_symbol": 0},
        "refine_samples_per_symbol >= 1",
    ),
    # BPSK only (doppler#4159). These sentences do name the argument and its
    # value; the refusal of 2 or 4 before it is the failing case.
    (_ALL, {"m": 4}, "^m = 4 is not supported yet.*BPSK only"),
    (_ALL, {"m": 8}, "^m = 8 is not supported yet.*BPSK only"),
]


def _change_id(change):
    return "-".join(
        f"{k}=len{len(v)}" if isinstance(v, np.ndarray) else f"{k}={v}"
        for k, v in change.items()
    )


@pytest.mark.parametrize(
    "cls, change, names",
    [
        pytest.param(cls, change, names, id=f"{cls}-{_change_id(change)}")
        for classes, change, names in _REFUSALS
        for cls in classes
    ],
)
def test_create_refuses_and_names_the_condition(cls, change, names):
    """A bad argument is a ValueError whose message names the condition it
    broke, where most used to abort the process (doppler#2103). The message
    is one string per class, so the condition it names proves only that the
    message lists it; that this argument is the one refused is proved by the
    same receiver building with it at a good value."""
    import doppler.dsss as dsss

    make = getattr(dsss, cls)
    kw = dict(_RX_BASE[cls], code=CODE)
    make(**kw)
    with pytest.raises(ValueError, match=names):
        make(**dict(kw, **change))


@pytest.mark.parametrize("cls", ["AsyncDsssReceiver"])
def test_seed_refuses_a_doppler_past_half_the_sample_rate(cls):
    """A Doppler is reportable only below half the sample rate, which the
    carrier rule relies on to keep doppler / carrier finite. A seed near
    1e308 sent the hand-off's phase to NaN and aborted building the code
    loop (doppler#2103); seed() refuses it, and takes one just inside."""
    import doppler.dsss as dsss

    rx = getattr(dsss, cls)(**_RX_BASE[cls], code=CODE)
    fs = 1.023e6 * 2  # the default spc
    with pytest.raises(ValueError, match="doppler_hz_est is not finite"):
        rx.seed(0.0, 0.5 * fs, 45.0)
    with pytest.raises(ValueError, match="doppler_hz_est is not finite"):
        rx.seed(0.0, -1e308, 45.0)
    rx.seed(0.0, 0.25 * fs, 45.0)


@pytest.mark.parametrize("cls", ["AsyncDsssReceiver"])
def test_configure_chain_raw_refuses_a_grid_create_would(cls):
    """configure_chain_raw() rebuilds the tracker on a new grid. It now checks
    that grid as create() checks the first, before anything is rebuilt, so a
    grid the chain cannot take is a ValueError and the receiver keeps its own
    (doppler#2103). The cases are what reached an abort mid-rebuild: a symbol
    of more Dll partials than the aid takes, and sps = 1, which carries no
    m_out. A 1023-chip code at 1.023 Mchip/s and 1 kbaud has a symbol of one
    code period, so 2^20 + 1 segments is one partial past the cap."""
    import doppler.dsss as dsss

    rx = getattr(dsss, cls)(**_RX_BASE[cls], code=CODE)
    rx.configure_chain_raw(4, 8, 4)
    held = rx.get_state()
    for grid in ((2**20 + 1, 8, 4), (4, 1, 1)):
        with pytest.raises(ValueError, match="configure_chain_raw failed"):
            rx.configure_chain_raw(*grid)
        assert rx.get_state() == held


@pytest.mark.parametrize("cls", _ALL)
@pytest.mark.parametrize("sps", [3, 5, 10])
def test_configure_chain_raw_takes_the_receivers_own_n(cls, sps):
    """doppler#2650: create() derives ``n`` as ``2*floor(sps/2)`` capped at
    8 -- 2, 4 and 8 here, none dividing ``sps`` -- and configure_chain_raw()
    refused any ``n`` that did not divide ``sps``, so re-applying the
    receiver's own grid raised. Both receivers now share one rule."""
    import doppler.dsss as dsss

    rx = getattr(dsss, cls)(CODE, sps=sps, **_RX_BASE[cls])
    n = rx.n
    rx.configure_chain_raw(rx.segments, sps, n)
    assert rx.n == n


def test_settle_time_is_the_demodulators():
    # The demodulator's figure at the bandwidths the receiver builds it
    # with (test_dsss_receiver_core.c), known before a sample is fed.
    assert _new_receiver().settle_time == pytest.approx(778.47, abs=0.01)


def test_one_sample_calls_deliver_the_whole_calls_symbols() -> None:
    """Several symbols a code period, fed one sample a call, lose nothing.

    #2469's case: a 127-chip code at 1 Mcps and 250 ksym/s, 4 samples a
    chip, is 31.75 symbols a code period, so the call that completes a
    carried period makes the whole period's symbols at once. The binding
    sized ``out`` at ``max(steps_max_out(), x_len)`` and ``steps_max_out()``
    returned 0, so a one-sample call kept one symbol and dropped the rest:
    114,870 symbols in one call against 3,996 one sample a call on the
    issue's capture. Now the binding sizes ``out`` from
    ``steps_max_out(x_len)``, the call's true bound, and the two streams
    are the same symbols. Sabotage: ``steps_max_out`` returning ``x_len``
    again -- the extra symbols wait in the store, and the last call's are
    never delivered, so the one-sample stream comes up short.
    """
    sf, chip, sym, spc = 127, 1.0e6, 250.0e3, 4
    fs = chip * spc
    tsym, te = fs / sym, sf * spc
    code = np.asarray(Gold().generate(sf)).astype(np.uint8)
    csign = np.where(code & 1, -1.0, 1.0)
    rng = np.random.default_rng(5)
    n_sym = 4000
    idx = np.arange(int(n_sym * tsym))
    data = (rng.integers(0, 2, n_sym + 4) * 2 - 1).astype(float)
    sig = data[(idx / tsym).astype(int)] * csign[(idx // spc) % sf]
    x = np.concatenate([np.zeros(3 * te), sig]).astype(np.complex64)
    x += (
        0.05 * (rng.standard_normal(len(x)) + 1j * rng.standard_normal(len(x)))
    ).astype(np.complex64)

    def make() -> DsssReceiver:
        return DsssReceiver(
            code, chip_rate=chip, symbol_rate=sym, sample_rate=fs
        )

    whole_rx, cut_rx = make(), make()
    whole = whole_rx.steps(x)
    cut = np.concatenate([cut_rx.steps(x[i : i + 1]) for i in range(len(x))])
    assert whole_rx.tracking and cut_rx.tracking
    assert len(whole) > n_sym * 3 // 4  # the premise: the symbols are there
    assert len(cut) == len(whole)
    assert np.array_equal(cut, whole)
    assert cut_rx.consumed == 1
