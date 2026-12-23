"""`make lint-clang-tidy` on native Windows ARM64 says why it cannot run.

clang-tidy has no win_arm64 wheel, so the target prints that and fails
(#3820). Its first version held a bare `#`, which make reads as a comment:
the recipe was cut mid-quote, and the shell reported a syntax error in place
of the message. The exit status was non-zero either way, so the sentence is
what is asserted.

The recipe is run, not printed with `make -n`: a shell has to parse it. The
three variables stand in for the platform, so this runs on any POSIX host.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._platform import posix_only
from doppler.tests._repo import nested_make_env, repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
pytestmark = posix_only("runs make on the Makefile's shell recipe")


def test_the_refusal_prints_its_whole_sentence(tmp_path: Path) -> None:
    # No venv and no UV_PYTHON: on 3.9 or 3.10, the checkout's own would have
    # make refuse the Python first. PYTHON_EXECUTABLE, so that make does not
    # have uv create one.
    no_venv = tmp_path / "no-venv"
    env = nested_make_env("UV_PYTHON", "JUST_BUILDIT_PYTHON")
    env["UV_PROJECT_ENVIRONMENT"] = str(no_venv)
    env["PYTHON_EXECUTABLE"] = sys.executable
    r = subprocess.run(
        [
            "make",
            "-s",
            "-C",
            str(REPO),
            "lint-clang-tidy",
            "OS=Windows_NT",
            "MSYSTEM=MINGW64",
            "UV_PYTHON_ARCH=aarch64",
        ],
        capture_output=True,
        text=True,
        check=False,
        env=env,
    )
    assert not no_venv.exists(), "make created a venv"
    assert r.returncode != 0, r.stdout + r.stderr
    assert (
        "lint-clang-tidy: not available on Windows ARM64: clang-tidy "
        "publishes no win_arm64 wheel (#3820). Run it with MSVC_ARCH=x64, "
        "or on another platform."
    ) in r.stdout, r.stdout + r.stderr
