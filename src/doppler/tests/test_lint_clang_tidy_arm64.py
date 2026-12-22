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

from doppler.tests._platform import posix_only
from doppler.tests._repo import repo_root

REPO = repo_root(__file__)
pytestmark = posix_only("runs make on the Makefile's shell recipe")


def test_the_refusal_prints_its_whole_sentence() -> None:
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
    )
    assert r.returncode != 0, r.stdout + r.stderr
    assert (
        "lint-clang-tidy: not available on Windows ARM64: clang-tidy "
        "publishes no win_arm64 wheel (#3820). Run it with MSVC_ARCH=x64, "
        "or on another platform."
    ) in r.stdout, r.stdout + r.stderr
