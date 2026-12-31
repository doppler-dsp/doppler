"""One place installs a stop handler, and the gate that holds it (#4268).

``scripts/check_stop_handler.py`` refuses a handler for Ctrl+C or another stop
signal anywhere but in ``native/src/dp_interrupt.c``. Each case plants one in
a small tree: the gate has to go red, and to name the call to use.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "check_stop_handler.py"

C, PY = "dp_interrupt_on_signal()", "Interrupt([...])"


def gate(root: Path, rel: str, text: str) -> subprocess.CompletedProcess[str]:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root)],
        capture_output=True,
        text=True,
    )


@pytest.mark.parametrize(
    ("rel", "text", "line", "use"),
    [
        ("native/examples/a.c", "\nsignal (SIGINT, f);\n", 2, C),
        ("native/src/a/a.c", "sigaction (SIGTERM, &sa, NULL);\n", 1, C),
        ("native/src/a/a.c", "signal (sig, f);\n", 1, C),
        ("native/src/a/a.c", "SetConsoleCtrlHandler (f, TRUE);\n", 1, C),
        ("example-projects/a/a.cpp", "std::signal (SIGHUP, f);\n", 1, C),
        ("deploy/a.cpp", "::signal(SIGQUIT, f);\n", 1, C),
        (
            "native/inc/doppler/a.h",
            "/**\n * @code\n * signal (SIGBREAK, f);\n * @endcode\n */\n",
            3,
            C,
        ),
        (
            "native/inc/doppler/a.h",
            "/**\n * @code\n * >>> signal.signal(signal.SIGINT, f)\n"
            " * @endcode\n */\n",
            3,
            C,
        ),
        ("src/doppler/a.py", "signal.signal(signal.SIGTERM, f)\n", 1, PY),
        ("src/doppler/a.py", "for s in x:\n    signal.signal(s, f)\n", 2, PY),
        ("src/doppler/a.py", "loop.add_signal_handler(SIGINT, f)\n", 1, PY),
        (
            "src/doppler/a.py",
            "from signal import SIGINT, signal\nsignal(SIGINT, f)\n",
            2,
            PY,
        ),
        (
            "src/doppler/a.py",
            '"""x\n\n>>> signal.signal(signal.SIGINT, f)\n"""\n',
            3,
            PY,
        ),
        ("docs/a.md", "x\n\n```c\nsignal (SIGINT, f);\n```\n", 4, C),
        (
            "docs/a.md",
            '=== "Python"\n\n    ```python\n    signal.signal(s, f)\n'
            "    ```\n",
            4,
            PY,
        ),
    ],
)
def test_a_planted_handler_is_refused(tmp_path, rel, text, line, use):
    r = gate(tmp_path, rel, text)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"{rel}:{line}: " in r.stdout
    assert use in r.stdout


@pytest.mark.parametrize(
    ("rel", "text"),
    [
        ("native/src/dp_interrupt.c", "sigaction (sig, &sa, &prev);\n"),
        ("native/tests/a.c", "signal (SIGINT, f);\n"),
        ("native/validation/a.c", "signal (SIGINT, f);\n"),
        ("scripts/a.py", "signal.signal(signal.SIGINT, f)\n"),
        ("src/doppler/a/tests/a.py", "signal.signal(signal.SIGINT, f)\n"),
        ("native/src/a.c", "/* signal (SIGINT, f); */\nint a;\n"),
        ("native/src/a.c", 'puts ("signal (SIGINT, f)");\n'),
        ("native/src/a.c", "signal (SIGPIPE, SIG_IGN);\n"),
        ("native/src/a.c", "void signal (int sig);\n"),
        ("native/src/a.c", "struct sigaction sa;\ndp_signal (x);\n"),
        ("native/src/a.c", "dp_interrupt_on_signal (SIGINT);\n"),
        ("src/doppler/a.py", "# signal.signal(signal.SIGINT, f)\n"),
        ("src/doppler/a.py", '"""Not signal.signal(SIGINT, f)."""\n'),
        ("src/doppler/a.py", "def signal(x): ...\n\n\ny = signal(x)\n"),
        ("src/doppler/a.py", "signal.signal(signal.SIGCHLD, f)\n"),
        ("docs/a.md", "`signal(SIGINT, f)` replaces the signal (a tone).\n"),
    ],
)
def test_what_installs_none_passes(tmp_path, rel, text):
    (tmp_path / "README.md").write_text("x\n", encoding="utf-8")
    r = gate(tmp_path, rel, text)
    assert r.returncode == 0, r.stdout + r.stderr


# The ordinary ways to write one, which a check by the letters missed: each
# text, and the line it is on.
C_FORMS = [
    ("for (;;)\n  signal (SIGS[i], f);\n", 2),
    ("signal (SIGNAL, f);\n", 1),
    ("signal (SIGUSR1, f);\n", 1),
    ("(signal) (SIGINT, f);\n", 1),
    ("signal\n    (SIGINT, f);\n", 1),
    ("std::signal (int (SIGINT), f);\n", 1),
    ("::std::signal (SIGINT, f);\n", 1),
    ("sigaction (SIGS[0], &sa, NULL);\n", 1),
    ("sigset (SIGINT, f);\n", 1),
    ("bsd_signal (SIGINT, f);\n", 1),
    ("sigwait (&set, &sig);\n", 1),
    ("fd = signalfd (-1, &set, 0);\n", 1),
]
PY_FORMS = [
    ("import signal\nsignal.signal(SIGNALS[0], f)\n", 2),
    (
        "from signal import (\n    SIGINT,\n    signal,\n)\nsignal(2, f)\n",
        5,
    ),
    ("import signal as sg\nsg.signal(sg.SIGINT, f)\n", 2),
    ("from signal import signal as on\non(2, f)\n", 2),
    ("from signal import *\nsignal(SIGINT, f)\n", 2),
    ("import signal\nh = signal.signal\nh(2, f)\n", 2),
    ("import signal\nsignal.signal(\n    signal.SIGINT, f)\n", 2),
    ("import signal\nsignal.sigwait({2})\n", 2),
    ("loop.add_signal_handler(s, f)\n", 1),
    ("ctypes.windll.kernel32.SetConsoleCtrlHandler(f, 1)\n", 1),
    ('"""x\n\n```python\nsignal.signal(2, f)\n```\n"""\n', 4),
]
HEADER_FORMS = [
    ("/// @code\n/// signal (SIGINT, f);\n/// @endcode\n", 2),
    ("//! \\code\n//! signal (SIGINT, f);\n//! \\endcode\n", 2),
    ("/** @code{.py}\n * signal.signal(2, f)\n * @endcode */\n", 2),
    ("/**\n * @verbatim\n * signal (2, f);\n * @endverbatim\n */\n", 3),
    ("/**\n * ```c\n * signal (SIGINT, f);\n * ```\n */\n", 3),
]
PAGE_FORMS = [
    (f"{tick}{lang}\n{code} (SIGINT, f)\n{tick}\n", 2)
    for tick, lang, code in (
        ("```", "cxx", "signal"),
        ("```", "{.c}", "signal"),
        ("```", "", "signal"),
        ("~~~", "c", "signal"),
        ("```", "python3", "signal.signal"),
        ("```", 'py title="a"', "signal.signal"),
        ("```", "", "signal.signal"),
        ("```", "python", "if x: ...\n  no program\nsignal.signal"),
    )
]
PAGE_FORMS[-1] = (PAGE_FORMS[-1][0], 4)


@pytest.mark.parametrize(
    ("rel", "text", "line"),
    [("native/examples/a.c", *form) for form in C_FORMS]
    + [("src/doppler/a.py", *form) for form in PY_FORMS]
    + [("native/inc/doppler/a.h", *form) for form in HEADER_FORMS]
    + [("docs/a.md", *form) for form in PAGE_FORMS]
    + [
        (rel, "signal (SIGINT, f);\n", 1)
        for rel in (
            "native/inc/a.hh",
            "native/src/a.inc",
            "example-projects/a.ipp",
            "native/benchmarks/a.c",
            "native/src/a/dp_interrupt.c",  # the owner's name, not its place
        )
    ]
    + [
        (rel, "```c\nsignal (SIGINT, f);\n```\n", 2)
        for rel in ("CONTRIBUTING.md", "deploy/README.md")
    ],
)
def test_no_ordinary_form_gets_past(tmp_path, rel, text, line):
    r = gate(tmp_path, rel, text)
    assert r.returncode == 1, r.stdout + r.stderr
    assert f"{rel}:{line}: " in r.stdout, r.stdout


@pytest.mark.parametrize(
    ("rel", "text"),
    [
        # Here `signal` is what most programs call their samples.
        ("native/src/a.c", "y = signal[n] * g (signal, n);\n"),
        ("src/doppler/a.py", "y = scene.signal(3) + signal[0]\n"),
        ("src/doppler/a.py", "signal = np.zeros(3)\nplot(signal)\n"),
        ("src/doppler/a.py", "signal.signal(signal.SIGALRM, f)\n"),
        ("docs/a.md", "```text\nsignal (SIGINT, f)\n```\n"),
    ],
)
def test_a_signal_of_samples_passes(tmp_path, rel, text):
    (tmp_path / "README.md").write_text("x\n", encoding="utf-8")
    r = gate(tmp_path, rel, text)
    assert r.returncode == 0, r.stdout + r.stderr


def test_a_tree_with_nothing_to_read_is_not_a_pass(tmp_path):
    assert gate(tmp_path, "x/a.c", "").returncode == 1
