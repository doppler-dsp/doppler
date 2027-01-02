"""``scripts/plot_capture.py``: the shading and the symbol rule it draws by.

The one capture plotter computes nothing, so what it can get wrong is where
it puts things. Two rules decide that, and each is held here:

- ``--shade PROBE`` greys the spans where a step-held probe reads 0 -- the
  lock validator's lifecycle stories shade their fades and the departure
  from their own ``stim.on`` record this way. A span that started a record
  late or stopped one early would put a cut where the signal was on.
- A probe is drawn as dots only when it carries recovered symbols (its name
  ends ``.i``/``.q``). The rule used to match any ``.sym.`` name, which
  turned the receiver's own ``rx.sym.lock`` metric and ``rx.sym.locked``
  flag into dot clouds the moment those probes existed.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

import numpy as np
import pytest

from doppler.tests._repo import repo_root

sys.path.insert(0, str(repo_root(__file__) / "scripts"))

import plot_capture


def test_off_spans_hold_each_record_to_the_next() -> None:
    """A zero holds from its record to the next one; the last to the end."""
    xs = [0.0, 0.5, 1.0, 1.5, 2.0]
    assert plot_capture._off_spans(xs, [0, 1, 0, 0, 1], 3.0) == [
        (0.0, 0.5),
        (1.0, 2.0),
    ]
    assert plot_capture._off_spans(xs, [1, 1, 1, 1, 0], 3.0) == [(2.0, 3.0)]
    assert plot_capture._off_spans(xs, [1, 1, 1, 1, 1], 3.0) == []


def test_a_partial_block_is_not_off() -> None:
    """``stim.on`` is the fraction of a block that carried the signal: only
    a block with none of it is shaded."""
    assert plot_capture._off_spans([0.0, 1.0, 2.0], [0.0, 0.25, 1.0], 3.0) == [
        (0.0, 1.0)
    ]


@pytest.mark.parametrize(
    ("name", "dots"),
    [
        ("rx.demod.sym.i", True),
        ("rx.demod.sym.q", True),
        ("rx.sym.lock", False),
        ("rx.sym.locked", False),
        ("rx.car.nco", False),
    ],
)
def test_only_symbol_components_are_dots(name: str, dots: bool) -> None:
    assert plot_capture._is_symbol(name) is dots


def _capture(tmp_path: Path) -> Path:
    """A four-probe capture in the dp_tlm_capture format: records, then the
    sidecar naming each probe and the sample rate. Two share the suffix
    ``car.nco``, as the receiver's and its demodulator's do."""
    dt = np.dtype(
        {
            "names": ["n", "value", "probe", "flags"],
            "formats": ["<u8", "<f4", "<u2", "<u2"],
            "offsets": [0, 8, 12, 14],
            "itemsize": 16,
        }
    )
    rows = []
    for k in range(10):
        n = k * 100
        rows.append((n, 1.0 if 3 <= k < 6 else 0.0, 0, 0))  # rx.sym.locked
        rows.append((n, float(k), 1, 0))  # rx.car.nco
        rows.append((n, 0.0 if k in (4, 5) else 1.0, 2, 0))  # stim.on
        rows.append((n, -float(k), 3, 0))  # rx.demod.car.nco
    path = tmp_path / "story.tlm"
    np.array(rows, dtype=dt).tofile(path)
    meta = {
        "fs": 1000.0,
        "probes": {
            "rx.sym.locked": 0,
            "rx.car.nco": 1,
            "stim.on": 2,
            "rx.demod.car.nco": 3,
        },
    }
    (tmp_path / "story.tlm-meta").write_text(json.dumps(meta))
    return path


def test_shade_draws_from_the_capture(tmp_path: Path) -> None:
    """End to end: the named probe's off spans become every panel's grey."""
    cap = _capture(tmp_path)
    out = tmp_path / "story.png"
    assert (
        plot_capture.main(
            [str(cap), "--time", "--shade", "stim.on", "-o", str(out)]
        )
        == 0
    )
    assert out.stat().st_size > 0


def test_shade_needs_the_time_axis(tmp_path: Path) -> None:
    """Without ``--time`` each probe's x is its own record index, which no
    other probe shares, so a span would land anywhere: refused."""
    with pytest.raises(SystemExit, match="add --time"):
        plot_capture.main([str(_capture(tmp_path)), "--shade", "stim.on"])


def test_shade_names_one_probe(tmp_path: Path) -> None:
    """An ambiguous suffix is refused, not resolved to the first match."""
    cap = _capture(tmp_path)
    with pytest.raises(SystemExit, match="names one probe"):
        plot_capture.main([str(cap), "--time", "--shade", "car.nco"])
    with pytest.raises(SystemExit, match="no probe matching"):
        plot_capture.main([str(cap), "--time", "--shade", "stim.off"])


def test_scale_multiplies_and_names_the_unit() -> None:
    """``--scale`` is a factor and a unit, both the caller's. Failing case:
    a spec read without its factor (or its unit) gives 1 (or no unit)."""
    assert plot_capture._scale_spec("car.freq=11e6:Hz") == (
        "car.freq",
        11e6,
        "Hz",
    )
    assert plot_capture._scale_spec("x=2")[1:] == (2.0, "")


def test_running_mean_is_trailing_over_n_records() -> None:
    """The trailing mean over the last N records, the first N - 1 over what
    there is. Failing case: a centred window would give 1.0, 2.0, 4.0 ...
    and a mean over everything so far 0.0, 1.0, 2.0, 3.0."""
    assert plot_capture._running_mean([0.0, 2.0, 4.0, 6.0], 2) == [
        0.0,
        1.0,
        3.0,
        5.0,
    ]
    assert plot_capture._running_mean([3.0], 5) == [3.0]


def test_the_new_options_draw_from_the_capture(tmp_path: Path) -> None:
    """End to end: a scaled, averaged panel with a vertical line, a reference
    line and a caption read from a file writes a figure."""
    cap = _capture(tmp_path)
    cap_txt = tmp_path / "caption.txt"
    cap_txt.write_text("2.8 GHz 4 dB, guideline arm, seed 1")
    out = tmp_path / "pass.png"
    assert (
        plot_capture.main(
            [
                str(cap),
                "rx.car.nco",
                "--time",
                "--scale",
                "rx.car.nco=1000:Hz",
                "--mean",
                "rx.car.nco=3",
                "--vline",
                "0.5:t_pull",
                "--line",
                "rx.car.nco=4000:up 4000",
                "--caption-file",
                str(cap_txt),
                "-o",
                str(out),
            ]
        )
        == 0
    )
    assert out.stat().st_size > 0


def test_one_caption_source_and_a_count_of_records(tmp_path: Path) -> None:
    """Two caption sources are refused, not one silently preferred; a
    missing caption file and a mean over zero records are refused."""
    cap = _capture(tmp_path)
    with pytest.raises(SystemExit, match="give one"):
        plot_capture.main(
            [str(cap), "--caption", "a", "--caption-file", "b.txt"]
        )
    with pytest.raises(SystemExit, match="no such caption file"):
        plot_capture.main([str(cap), "--caption-file", str(tmp_path / "x")])
    with pytest.raises(SystemExit, match="count of records"):
        plot_capture.main([str(cap), "--mean", "rx.car.nco=0"])


def test_vline_labels_stack_in_rows_and_cycle() -> None:
    """Close marks take distinct rows, and the rows repeat after N labels."""
    offsets = [plot_capture._vline_label_offset(i, 3, 10.0) for i in range(6)]
    assert offsets[:3] == sorted(offsets[:3], reverse=True)
    assert len(set(offsets[:3])) == 3
    assert offsets[3:] == offsets[:3]


def test_vline_stagger_draws_a_figure(tmp_path: Path) -> None:
    """End to end: four close --vline marks, staggered into two rows."""
    cap = _capture(tmp_path)
    out = tmp_path / "stagger.png"
    marks = ["--vline", "0.50:a", "--vline", "0.51:b"]
    marks += ["--vline", "0.52:c", "--vline", "0.53:d"]
    assert (
        plot_capture.main(
            [
                str(cap),
                "rx.car.nco",
                "--time",
                "--vline-stagger",
                "2",
                *marks,
                "-o",
                str(out),
            ]
        )
        == 0
    )
    assert out.stat().st_size > 0


def test_panel_height_sets_the_figure_height(tmp_path: Path) -> None:
    """--panel-in sets each panel's height: 69 panels at 1.05 in fit 8,000 px
    at 110 dpi, the most a chat takes a side."""
    cap = _capture(tmp_path)
    out = tmp_path / "tall.png"
    assert (
        plot_capture.main(
            [str(cap), "--time", "--panel-in", "1.05", "-o", str(out)]
        )
        == 0
    )
    from PIL import Image

    meta = json.loads(Path(f"{cap}-meta").read_text(encoding="utf-8"))
    n = len(meta["probes"])
    with Image.open(out) as im:
        # Panels plus the margins tight_layout adds: within 5 percent.
        assert abs(im.size[1] - n * 1.05 * 110) <= 0.05 * n * 1.05 * 110


def _epoch_capture(tmp_path: Path) -> Path:
    """Four epochs of 100 samples in one stream, each closing on its 100th.

    Epoch 2 holds two refine sums, 3 and 4 close in one period of the
    receiver's, with a code record on each and the carrier's on the later, and
    a symbol came out halfway through epoch 3."""
    dt = np.dtype(
        {
            "names": ["n", "value", "probe", "flags"],
            "formats": ["<u8", "<f4", "<u2", "<u2"],
            "offsets": [0, 8, 12, 14],
            "itemsize": 16,
        }
    )
    probes = {
        "rx.epoch.n": 0,
        "rx.ref_fine.i": 1,
        "rx.code.e": 2,
        "rx.car.e": 3,
        "rx.demod.sym.i": 4,
        "rx.state": 5,
        "rx.code.locked": 6,
    }
    rows = [
        (0, 1, "rx.state"),
        (100, 1, "rx.epoch.n"),
        (150, 0.1, "rx.ref_fine.i"),
        (200, 0.2, "rx.ref_fine.i"),
        (200, 2, "rx.epoch.n"),
        (100, 2, "rx.state"),
        (300, 0.3, "rx.code.e"),
        (300, 1, "rx.code.locked"),
        (400, 0.4, "rx.code.e"),
        (400, 0, "rx.code.locked"),
        (400, 0.5, "rx.car.e"),
        (250, 1.0, "rx.demod.sym.i"),
        (300, 3, "rx.epoch.n"),
        (400, 4, "rx.epoch.n"),
        (200, 2, "rx.state"),
    ]
    rec = np.array([(n, v, probes[p], 0) for n, v, p in rows], dtype=dt)
    path = tmp_path / "ep.tlm"
    rec.tofile(path)
    Path(str(path) + "-meta").write_text(
        json.dumps({"fs": 1000.0, "probes": probes})
    )
    return path


def test_the_epoch_axis_follows_the_records_samples(tmp_path: Path) -> None:
    """Each record between the closes its sample falls between, whatever the
    stream's order. Sabotage: the closes read by their place in the stream, or
    epoch 1 taken to close on sample 0, is red."""
    xs, to_epoch, to_ms = plot_capture._epoch_axis(
        _epoch_capture(tmp_path), 1000.0
    )
    assert list(xs["rx.ref_fine.i"]) == [1.5, 2.0]
    assert list(xs["rx.code.e"]) == [3.0, 4.0]
    assert list(xs["rx.car.e"]) == [4.0]
    assert list(xs["rx.demod.sym.i"]) == [2.5]
    # The count begins one period before its first close.
    assert list(xs["rx.state"]) == [0.0, 1.0, 2.0]
    assert [float(to_ms(e)) for e in (0.0, 2.5, 4.0, 5.0)] == [
        0.0,
        250.0,
        400.0,
        500.0,
    ]
    assert float(to_epoch(250.0)) == 2.5


def test_the_epoch_axis_refuses_an_old_capture(tmp_path: Path) -> None:
    """Through 0.94 a record was on its block's first sample and `epoch.t` said
    where: drawn by its sample it would be wrong without a word."""
    cap = _epoch_capture(tmp_path)
    side = Path(f"{cap}-meta")
    meta = json.loads(side.read_text(encoding="utf-8"))
    meta["probes"]["rx.epoch.t"] = 99
    side.write_text(json.dumps(meta))
    with pytest.raises(SystemExit, match=r"0\.94"):
        plot_capture._epoch_axis(cap, 1000.0)


def test_the_epoch_axis_draws_and_refuses(tmp_path: Path) -> None:
    """The figure is written with a flags strip; an axis that is not there,
    or two of them, is refused in words."""
    cap = _epoch_capture(tmp_path)
    out = tmp_path / "ep.png"
    flags = ["--flags", "rx.code.locked"]
    assert (
        plot_capture.main([str(cap), "--epoch", *flags, "-o", str(out)]) == 0
    )
    assert out.stat().st_size > 0
    with pytest.raises(SystemExit, match="give one"):
        plot_capture.main([str(cap), "--epoch", "--time"])
    with pytest.raises(SystemExit, match="add --time"):
        plot_capture.main([str(cap), *flags])
    with pytest.raises(SystemExit, match=r"needs one 'epoch\.n' probe"):
        plot_capture.main([str(_capture(tmp_path)), "--epoch"])


def test_a_single_record_is_a_dot(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A line through one record draws nothing, so it is marked; a probe
    with more keeps the plain line."""
    import matplotlib.pyplot as plt

    marks = {}

    def keep(fig: Any, *args: Any, **kwargs: Any) -> None:
        marks.update(
            {ax.get_ylabel(): ax.lines[-1].get_marker() for ax in fig.axes}
        )

    monkeypatch.setattr(plt.Figure, "savefig", keep)
    cap = str(_epoch_capture(tmp_path))
    out = str(tmp_path / "one.png")
    assert (
        plot_capture.main([cap, "--epoch", "-o", out, "rx.car.e", "rx.code.e"])
        == 0
    )
    assert marks == {"car.e": "o", "code.e": "None"}


def test_what_is_written_on_a_change_is_steps(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A state or a flag has a record when it changes, and holds in between:
    a slanted line would show values it never had. A metric keeps its line."""
    import matplotlib.pyplot as plt

    styles = {}

    def keep(fig: Any, *args: Any, **kwargs: Any) -> None:
        styles.update(
            {ax.get_ylabel(): ax.lines[-1].get_drawstyle() for ax in fig.axes}
        )

    monkeypatch.setattr(plt.Figure, "savefig", keep)
    cap = _capture(tmp_path)
    side = Path(f"{cap}-meta")
    meta = json.loads(side.read_text(encoding="utf-8"))
    meta["cadences"] = {
        "rx.sym.locked": {"samples": 1, "sampler": "change"},
        "stim.on": {"samples": 100, "sampler": "last"},
    }
    side.write_text(json.dumps(meta))
    names = ["sym.locked", "stim.on", "rx.car.nco"]
    out = str(tmp_path / "s.png")
    assert plot_capture.main([str(cap), "--time", "-o", out, *names]) == 0
    assert styles == {
        "sym.locked": "steps-post",
        "on": "default",
        "car.nco": "default",
    }
