"""A frequency past half the sample rate is refused, on every way to samples.

The rule and its edges are one C validator's and are held in C, by
``test_wfm_compose.c``'s ``test_a_frequency_past_half_the_rate_is_refused``.
Here each way a user reaches samples is shown to ask it: a way that rendered
without asking would give a tone at 0 Hz, or an alias, without a word
(#3592). Each test also renders the same scene with ``fs`` given, so a
refusal of everything fails it.
"""

from __future__ import annotations

import json
import subprocess
from typing import TYPE_CHECKING

import numpy as np
import pytest

from doppler.wfm import (
    Composer,
    Plan,
    Segment,
    Synth,
    chirp,
    prepare,
    qpsk,
    rotate,
    tone,
)
from doppler.wfm.cli import _runnable

if TYPE_CHECKING:
    from pathlib import Path

#: What every refusal of 2e5 with no fs says: the field, the value, the rate
#: it was read at, and what to write instead.
SAYS = r"freq 200000 is past half the sample rate: fs is 1, .*Hz give fs"
#: The same, in a scene: the source's place comes first.
SAYS_AT = r"^segments\[0\]: " + SAYS


def _peak_hz(x: np.ndarray, fs: float) -> float:
    """The frequency of the strongest bin, so a test sees where a tone is."""
    return float(np.fft.fftfreq(len(x), 1 / fs)[np.argmax(abs(np.fft.fft(x)))])


def test_a_synth_with_no_fs_is_in_cycles_a_sample():
    """The default rate is 1.0. At the old default, 1e6, ``freq=0.25`` was a
    quarter of a hertz, and the peak was at 0."""
    assert Synth().fs == 1.0
    assert _peak_hz(tone(freq=0.25).steps(1000), 1.0) == 0.25


@pytest.mark.parametrize(
    "draw",
    [
        lambda s: s.steps(8),
        lambda s: s.step(),
        lambda s: s.prod(np.ones(8, np.complex64)),
    ],
    ids=["steps", "step", "prod"],
)
def test_a_synth_alone(draw):
    with pytest.raises(ValueError, match="^" + SAYS):
        draw(tone(freq=2e5))
    draw(tone(freq=2e5, fs=1e6))


def test_a_frequency_set_on_a_live_synth():
    """A synth that has already rendered is asked again after a write."""
    s = tone(freq=0.1)
    s.steps(8)
    s.freq = 0.7
    with pytest.raises(ValueError, match=r"^freq 0\.7 is past half"):
        s.steps(8)


def test_building_is_not_rendering():
    """A source is refused at render, not when it is written: a sum may still
    give the rate its sources are in."""
    x = Composer(Segment.sum(tone(freq=2e5), fs=1e6, num_samples=1000))
    assert _peak_hz(x.compose(), 1e6) == 2e5


def test_a_segment_and_a_sum():
    with pytest.raises(ValueError, match=SAYS_AT):
        Composer(Segment("tone", freq=2e5, num_samples=8))
    with pytest.raises(ValueError, match=r"^segments\[0\]\.sum\[1\]: " + SAYS):
        Composer(Segment.sum(qpsk(), tone(freq=2e5), num_samples=8))
    Composer(Segment("tone", fs=1e6, freq=2e5, num_samples=8)).compose()


def test_a_chirps_end_and_a_range():
    with pytest.raises(ValueError, match=r"^f_end 0\.6 is past half"):
        chirp(f_start=0.0, f_end=0.6, span=8).steps(8)
    chirp(f_start=-0.5, f_end=0.5, span=8).steps(8)
    for span, end in (((0.1, 0.6), "0.6"), ((-0.6, 0.1), "-0.6")):
        with pytest.raises(ValueError, match=f"freq {end} is past half"):
            Composer(Segment("tone", freq=span, num_samples=8))
    Composer(Segment("tone", freq=(-0.5, 0.5), num_samples=8)).compose()


def test_a_stream():
    """Nothing is yielded first: the scene is refused, not its first block."""
    with pytest.raises(ValueError, match=SAYS_AT):
        next(iter(Composer(type="tone", freq=2e5, num_samples=8).stream()))
    c = Composer(type="tone", fs=1e6, freq=2e5, num_samples=8)
    assert sum(len(b) for b in c.stream(block=4)) == 8


def _scene(**kw: float) -> str:
    seg = {"type": "tone", "freq": 2e5, "num_samples": 8, **kw}
    return json.dumps({"segments": [seg]})


def test_a_plan():
    """From a scene and from its JSON text. The text once got a sentence
    about ranges and repeats, whatever was wrong with it."""
    with pytest.raises(ValueError, match=SAYS_AT):
        prepare(_scene())
    with pytest.raises(ValueError, match=SAYS_AT):
        Plan(_scene())
    assert len(Plan(_scene(fs=1e6)).render()) == 8
    # a scene that composes and cannot be a Plan still says why
    ranged = '{"segments":[{"type":"tone","num_samples":[8, 16]}]}'
    Composer.from_json(ranged)
    with pytest.raises(ValueError, match="cannot be prepared as a Plan"):
        Plan(ranged)


def test_a_saved_scene(tmp_path):
    """Files written before the rule hold the rate they were read at, so one
    past half is refused on reading and any other reads as it did."""
    p = tmp_path / "scene.json"
    for text in (_scene(), _scene(fs=1.0)):
        p.write_text(text, encoding="utf-8")
        with pytest.raises(ValueError, match=SAYS_AT):
            Composer.from_file(str(p))
        with pytest.raises(ValueError, match=SAYS_AT):
            Composer.from_json(text)
    p.write_text(_scene(fs=1e6), encoding="utf-8")
    assert len(Composer.from_file(str(p)).compose()) == 8


def test_the_command_line(tmp_path: Path):
    """By flags and by ``--from-file``: exit 2, the sentence, and no file."""
    out = tmp_path / "x.cf32"
    spec = tmp_path / "scene.json"
    spec.write_text(_scene(), encoding="utf-8")
    flags = ["--type", "tone", "--freq", "2e5", "--count", "8"]

    def run(*args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [_runnable(), *args, "--output", str(out)],
            capture_output=True,
            text=True,
        )

    for args in (flags, ["--from-file", str(spec)]):
        r = run(*args)
        assert r.returncode != 0
        assert "segments[0]: freq 200000 is past half" in r.stderr
        assert "give fs" in r.stderr
        assert not out.exists()
    assert run("--fs", "1e6", *flags).returncode == 0
    assert out.stat().st_size == 8 * 8


def test_rotate():
    """Refused too, though a mixer could apply it: a shift past half the rate
    is nearly always one in Hz with the rate forgotten."""
    x = np.ones(1000, np.complex64)
    with pytest.raises(ValueError, match="^" + SAYS):
        rotate(x, 2e5)
    # an end of the sweep, with the middle in range
    with pytest.raises(ValueError, match="is past half"):
        rotate(x, 0.4, rate=1e-3)
    assert _peak_hz(rotate(x, 2e5, fs=1e6), 1e6) == 2e5
