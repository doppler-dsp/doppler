"""A call that leaves input behind raises, and no ordinary call does.

A converter stops when its output is full, or gives up when it gets no
memory. What it had not taken by then is lost, so the eight classes here
raise instead of returning a short array (#4283). The two halves need each
other: the first shows the error on a real loss, the second that a working
program never meets it.
"""

from __future__ import annotations

import re
import subprocess
import sys
import threading
from typing import Any, Callable

import numpy as np
import pytest

from doppler.ddc import DDC, Ddcr, MatchedDDC, MatchedDdcr
from doppler.impairment import DopplerChannel
from doppler.resample import MatchedRateConverter, RateConverter, Resampler
from doppler.tests._repo import repo_root

# Between them, every plan the cascade has: a resampler up and down, one and
# two halfbands, a CIC alone, and a CIC or halfband before a resampler.
_RATES = (2.7, 1.0, 0.7, 0.5, 0.3, 0.25, 0.0625, 0.05, 0.013)
# Half of those for the real-input face, whose rate stays below 0.5.
_REAL_RATES = tuple(r / 2 for r in _RATES if r < 1.0)
_MATCHED = (2.0, 0.7, 0.25, 0.05)


def _matched(cls: Any, rate: float, **kw: Any) -> Any:
    """A matched converter at 4 output samples a symbol."""
    return cls(rate=rate, pulse_sps=4.0, **kw)


_MAKES: dict[str, Callable[[], Any]] = {}
for _r in _RATES:
    _MAKES[f"Resampler-{_r}"] = lambda r=_r: Resampler(r)
    _MAKES[f"RateConverter-{_r}"] = lambda r=_r: RateConverter(rate=r)
    _MAKES[f"DDC-{_r}"] = lambda r=_r: DDC(0.1, r)
for _r in _REAL_RATES:
    _MAKES[f"Ddcr-{_r}"] = lambda r=_r: Ddcr(0.1, r)
for _r in _MATCHED:
    _MAKES[f"MatchedRateConverter-{_r}"] = lambda r=_r: _matched(
        MatchedRateConverter, r
    )
    _MAKES[f"MatchedDDC-{_r}"] = lambda r=_r: _matched(
        MatchedDDC, r, norm_freq=0.1
    )
    if _r < 1.0:
        _MAKES[f"MatchedDdcr-{_r}"] = lambda r=_r: _matched(
            MatchedDdcr, r / 2, norm_freq=0.1
        )
for _ppm in (-400_000.0, -20.0, 0.0, 20.0, 400_000.0):
    _MAKES[f"DopplerChannel-{_ppm}"] = lambda p=_ppm: DopplerChannel(
        fs=1e6, carrier_hz=1e9, doppler_ppm=p, doppler_rate_ppm_s=50.0
    )


def _calls(
    obj: Any, x: np.ndarray, rng: np.random.Generator
) -> list[tuple[Callable[..., Any], tuple[Any, ...]]]:
    """Every block call of *obj* that is held to its whole block."""
    n = len(x)
    if isinstance(obj, DopplerChannel):
        ppm = rng.uniform(-4e5, 4e5, n)
        return [(obj.execute, (x,)), (obj.execute_profile, (x, ppm))]
    # A deviation of up to a fifth, of a rate these all have or exceed.
    dev = 0.2 * obj.rate
    if isinstance(obj, Resampler):
        ctrl = rng.uniform(-dev, dev, n)
        return [
            (obj.execute, (x,)),
            (obj.execute_ctrl, (x, ctrl)),
            (obj.execute_ctrl_pair, (x, ctrl)),
        ]
    steer: tuple[Any, ...] = (x, float(rng.uniform(-dev, dev)))
    if not isinstance(obj, (RateConverter, MatchedRateConverter)):
        steer += (1e-3,)
    return [(obj.execute, (x,)), (obj.execute_ctrl, steer)]


@pytest.mark.parametrize("name", _MAKES)
def test_an_ordinary_call_never_raises(name: str) -> None:
    """Random blocks, 0 and 1 among them, over calls, resets and restores.

    Shown to fail by making any of the counters answer one sample short.
    """
    rng = np.random.default_rng(4283)
    obj = _MAKES[name]()
    real = "Ddcr" in name
    for k in range(400):
        n = int(rng.choice([0, 1, 2, 3, int(rng.integers(4, 3000))]))
        x = rng.standard_normal(n).astype(np.float32)
        if not real:
            x = (x + 1j * rng.standard_normal(n)).astype(np.complex64)
        calls = _calls(obj, x, rng)
        call, args = calls[int(rng.integers(len(calls)))]
        if call.__name__ == "execute" and k % 3 == 0:
            # A buffer of exactly the size the class asks for: with one
            # sample less it is refused before anything is taken.
            room = obj.execute_max_out(n)
            call(*args, out=np.empty(max(room, 1), np.complex64))
        else:
            call(*args)
        what = int(rng.integers(20))
        if what == 0:
            obj.reset()
        elif what == 1:
            obj.set_state(obj.get_state())
        elif what == 2 and "RateConverter" in name:
            obj.rate = obj.rate


# A CIC and then a resampler above 1: the sample that completes the CIC's sum
# can owe two outputs, more than the block is long. Ddcr made room for one.
_TWO_FROM_ONE = (0.00904, 0.0045)


def _in_blocks(obj: Any, x: np.ndarray, sizes: np.ndarray) -> np.ndarray:
    """*x* through *obj* in blocks of *sizes*, which cover it."""
    cuts = np.cumsum(sizes)
    assert cuts[-1] >= len(x)
    parts = np.split(x, cuts[cuts < len(x)])
    return np.concatenate([obj.execute(p) for p in parts])


@pytest.mark.parametrize("cls", [Ddcr, MatchedDdcr])
@pytest.mark.parametrize("rate", _TWO_FROM_ONE)
def test_one_sample_a_call_is_the_long_call(cls: Any, rate: float) -> None:
    """Red before the size call took the length: outputs went missing."""
    x = np.random.default_rng(1).standard_normal(6000).astype(np.float32)
    whole = cls(0.1, rate).execute(x)
    ones = np.ones(len(x), int)
    assert cls(0.1, rate).execute_max_out(1) == 2
    np.testing.assert_array_equal(_in_blocks(cls(0.1, rate), x, ones), whole)


@pytest.mark.parametrize("cls", [Ddcr, MatchedDdcr])
def test_short_blocks_at_any_rate_are_the_long_call(cls: Any) -> None:
    """Blocks of 1 to 4 samples, at rates over the whole range."""
    rng = np.random.default_rng(4283)
    x = rng.standard_normal(4000).astype(np.float32)
    for rate in np.exp(rng.uniform(np.log(0.002), np.log(0.5), 60)):
        whole = cls(0.1, rate).execute(x)
        for sizes in (np.ones(len(x), int), rng.integers(1, 5, len(x))):
            got = _in_blocks(cls(0.1, rate), x, sizes)
            np.testing.assert_array_equal(got, whole, err_msg=f"{rate=}")


# What a call says when it raises: the count is exact where the class has one.
_NEXT = (
    "input samples were not processed, because the output was full or memory "
    "ran out. This block's output is lost. Call reset() before you go on. "
    "Unless memory ran out, please report this: it is a fault in the library, "
    "not in your program."
)
_EXACT = f"%zu of %zu {_NEXT}"
_SOME = f"some of the %zu {_NEXT}"

# Every call that is held to its whole block, by the binding that raises.
_TWO = ("execute", "execute_ctrl")
_RAISES = {
    "resample/resample_ext_Resampler.c": (
        "Resampler",
        (*_TWO, "execute_ctrl_pair"),
        _EXACT,
    ),
    "impairment/impairment_ext_doppler_channel.c": (
        "DopplerChannel",
        ("execute", "execute_profile"),
        _EXACT,
    ),
    "resample/resample_ext_RateConverter.c": ("RateConverter", _TWO, _SOME),
    "resample/resample_ext_matchedrateconverter.c": (
        "MatchedRateConverter",
        _TWO,
        _SOME,
    ),
    "ddc/ddc_ext_ddc.c": ("DDC", _TWO, _SOME),
    "ddc/ddc_ext_matchedddc.c": ("MatchedDDC", _TWO, _SOME),
    "ddc/ddc_ext_ddcr.c": ("Ddcr", _TWO, _SOME),
    "ddc/ddc_ext_matchedddcr.c": ("MatchedDdcr", _TWO, _SOME),
}


def _texts(source: str) -> list[str]:
    """The string literals of C *source*, adjacent ones joined."""
    lit = r'"(?:[^"\\]|\\.)*"'
    runs = re.findall(rf"{lit}(?:\s*{lit})*", source)
    return ["".join(q[1:-1] for q in re.findall(lit, r)) for r in runs]


@pytest.mark.parametrize("path", _RAISES)
def test_every_call_says_the_same(path: str) -> None:
    """Each call raises this text, and nothing else in its file does.

    Read from the bindings, since a size call that is right gives no call a
    reason to raise. A binding that kept an older text fails here.
    """
    cls, calls, text = _RAISES[path]
    core = repo_root(__file__) / "native/src" / path
    source = core.read_text(encoding="utf-8")
    said = [t for t in _texts(source) if "not processed" in t]
    assert set(said) == {f"{cls}.{call}: {text}" for call in calls}


# The cascade's buffers are as long as the block and its output is a
# twentieth of that, so there is a limit under which only the buffers fail.
_NO_MEMORY = """
import resource
import numpy as np
from doppler.resample import RateConverter
rng = np.random.default_rng(1)
def block(n):
    return (rng.normal(size=n) + 1j * rng.normal(size=n)).astype("c8")
rc = RateConverter(rate=0.05)
rc.execute(block(999))
x = np.zeros(1 << 23, np.complex64)
with open("/proc/self/statm") as f:
    used = int(f.read().split()[0]) * resource.getpagesize()
soft, hard = resource.getrlimit(resource.RLIMIT_AS)
resource.setrlimit(resource.RLIMIT_AS, (used + (48 << 20), hard))
try:
    said = f"returned {len(rc.execute(x))} samples"
except RuntimeError as e:
    said = str(e)
resource.setrlimit(resource.RLIMIT_AS, (soft, hard))
print(said)
y = block(5000)
want = RateConverter(rate=0.05).execute(y)
print(len(want) > 0, np.array_equal(rc.execute(y), want))
rc.reset()
print(np.array_equal(rc.execute(y), want))
"""


@pytest.mark.skipif(
    sys.platform != "linux", reason="only Linux holds a process to RLIMIT_AS"
)
def test_a_block_that_is_lost_raises() -> None:
    """A real loss: the converter gets no memory for the block.

    Without the check the call returned an empty array. After reset(), which
    the text asks for, the object is as good as a new one, and without it the
    samples from before still show.
    """
    r = subprocess.run(
        [sys.executable, "-c", _NO_MEMORY],
        capture_output=True,
        text=True,
        timeout=120,
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout.splitlines() == [
        f"RateConverter.execute: {_SOME}".replace("%zu", str(1 << 23)),
        "True False",
        "True",
    ]


def _run_until_done(
    obj: Any, x: np.ndarray, started: threading.Event, seen: list[Any]
) -> None:
    """One call on *obj*; what it gave, or the text it raised, in *seen*."""
    started.set()
    try:
        seen.append(len(obj.execute(x)))
    except RuntimeError as e:
        seen.append(str(e))


# The calls that run without the interpreter lock, so that destroy() can come
# while one is running. The count is read after the call: of an object that
# is gone by then, unless the binding kept it.
@pytest.mark.parametrize(
    "name",
    ["RateConverter-0.3", "DDC-0.3", "Ddcr-0.15", "DopplerChannel-20.0"],
)
def test_destroy_beside_a_call(name: str) -> None:
    """The call ends with its whole result or says the object is destroyed."""
    x = np.ones(1 << 20, np.float32 if "Ddcr" in name else np.complex64)
    whole = len(_MAKES[name]().execute(x))
    for _ in range(10):
        obj = _MAKES[name]()
        started = threading.Event()
        seen: list[Any] = []
        t = threading.Thread(
            target=_run_until_done, args=(obj, x, started, seen)
        )
        t.start()
        started.wait()
        obj.destroy()
        t.join(60)
        assert not t.is_alive()
        assert len(seen) == 1
        assert seen[0] == whole or "destroyed" in str(seen[0]), seen
