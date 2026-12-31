"""scripts/get-doppler.sh against a fake curl: no network.

The script runs under ``set -euo pipefail``, so a command that fails outside
an ``if`` ends it before any message written below that command. That is how
a refused version lookup came to print ``curl: (22) ... 403`` and nothing
else (doppler#3548). What is held here:

- the latest version comes from the redirect of ``releases/latest``, never
  from ``api.github.com``, which allows an address 60 requests an hour;
- a refused lookup, a refused download and a broken tarball each end in one
  sentence that says why and what to do next;
- a failed install leaves the previous one in place.

The fake ``curl`` appends its arguments to ``$CALLS``. It refuses a request
whose URL contains ``$REFUSE``, answers a lookup with ``$LATEST`` and a
download with a copy of ``$SERVED``. A fake ``uname`` makes the platform one
that has a tarball, whatever machine runs the test.
"""

from __future__ import annotations

import os
import subprocess
import tarfile
from typing import TYPE_CHECKING

import pytest

from doppler.tests._platform import skip_without_posix_shell
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

SCRIPT = repo_root(__file__) / "scripts" / "get-doppler.sh"
RELEASES = "https://github.com/doppler-dsp/doppler/releases"
REFUSED = "The requested URL returned error: 403"

#: The API's answer is here too, so that a script which asks it gets as far
#: as it would on a real machine, and fails on what the test is about.
_CURL = """#!/usr/bin/env bash
echo "$*" >> "$CALLS"
out="" url=""
while [ $# -gt 0 ]; do
  case "$1" in
    -o) out="$2"; shift ;;
    -w) shift ;;
    https://*) url="$1" ;;
  esac
  shift
done
if [ -n "$REFUSE" ]; then
  case "$url" in *"$REFUSE"*)
    echo "curl: (22) The requested URL returned error: 403" >&2
    exit 22 ;;
  esac
fi
case "$url" in
  https://api.github.com/*) echo '  "tag_name": "v1.2.3",' ;;
  */releases/latest) printf '%s' "$LATEST" ;;
  */releases/download/*) cp "$SERVED" "$out" ;;
  *) echo "fake curl: unexpected $url" >&2; exit 2 ;;
esac
"""

_UNAME = """#!/usr/bin/env bash
if [ "$1" = -m ]; then echo x86_64; else echo Linux; fi
"""


class Machine:
    """A prefix, a fake network and the way to run the script on them."""

    def __init__(self, tmp_path: Path) -> None:
        self.tmp = tmp_path
        self.prefix = tmp_path / "prefix"
        self.calls = tmp_path / "calls"
        self.calls.write_text("", encoding="utf-8")
        self.stubs = tmp_path / "stubs"
        self.stubs.mkdir()
        for name, text in (("curl", _CURL), ("uname", _UNAME)):
            (self.stubs / name).write_text(text, encoding="utf-8")
            (self.stubs / name).chmod(0o755)
        self.tarball = tmp_path / "doppler.tar.gz"
        with tarfile.open(self.tarball, "w:gz") as tar:
            tar.add(self.install(tmp_path / "new", "new"), arcname=".")

    @staticmethod
    def install(root: Path, name: str) -> Path:
        """Make an install at ``root`` whose library reads ``name``.

        It has no ``bin/``: the script must not need one.
        """
        (root / "lib").mkdir(parents=True)
        (root / "include").mkdir()
        (root / "lib" / "libdoppler.a").write_text(name, encoding="utf-8")
        return root

    def library(self) -> str:
        """What the installed library reads."""
        lib = self.prefix / "lib" / "libdoppler.a"
        return lib.read_text(encoding="utf-8")

    def requests(self) -> list[str]:
        """The arguments of every curl call so far."""
        return self.calls.read_text(encoding="utf-8").splitlines()

    def run(
        self,
        *args: str,
        refuse: str = "",
        latest: str = f"{RELEASES}/tag/v1.2.3",
    ) -> subprocess.CompletedProcess[str]:
        """Run the script with ``args`` on this machine's prefix."""
        skip_without_posix_shell("scripts/get-doppler.sh")
        env = {
            **os.environ,
            "PATH": f"{self.stubs}{os.pathsep}{os.environ['PATH']}",
            "CALLS": str(self.calls),
            "SERVED": str(self.tarball),
            "REFUSE": refuse,
            "LATEST": latest,
            "DOPPLER_PREFIX": str(self.prefix),
            "DOPPLER_VERSION": "",
        }
        return subprocess.run(
            ["bash", str(SCRIPT), *args],
            capture_output=True,
            text=True,
            env=env,
        )


@pytest.fixture
def machine(tmp_path: Path) -> Machine:
    return Machine(tmp_path)


def _one_sentence(r: subprocess.CompletedProcess[str]) -> str:
    """The script's only line on stderr, after a failure it reported."""
    lines = r.stderr.splitlines()
    assert r.returncode == 1, r.stderr
    assert len(lines) == 1, r.stderr
    assert lines[0].startswith("get-doppler: "), r.stderr
    return lines[0]


def test_the_latest_release_is_installed_without_the_api(
    machine: Machine,
) -> None:
    r = machine.run()
    assert r.returncode == 0, r.stderr
    assert machine.library() == "new"
    lookup, download = machine.requests()
    assert lookup.endswith(f"{RELEASES}/latest")
    assert download.endswith(
        f"{RELEASES}/download/v1.2.3/doppler-1.2.3-linux-x86_64.tar.gz"
    )


def test_a_refused_lookup_says_why_and_what_to_do(machine: Machine) -> None:
    # "latest" is in the API's address too, so this refuses either lookup.
    line = _one_sentence(machine.run(refuse="/releases/latest"))
    assert "latest release" in line
    assert REFUSED in line
    assert "--version X.Y.Z" in line
    assert len(machine.requests()) == 1


@pytest.mark.parametrize(
    "latest",
    [RELEASES, f"{RELEASES}/tag/nightly", f"{RELEASES}/tag/v1.2.3/x", ""],
)
def test_an_answer_that_is_no_version_is_refused(
    machine: Machine, latest: str
) -> None:
    line = _one_sentence(machine.run(latest=latest))
    assert f"no version in {latest}" in line
    assert "--version X.Y.Z" in line
    assert len(machine.requests()) == 1


def test_a_refused_download_says_why_and_what_to_do(
    machine: Machine,
) -> None:
    line = _one_sentence(
        machine.run("--version", "1.2.3", refuse="/releases/download/")
    )
    assert "doppler-1.2.3-linux-x86_64.tar.gz" in line
    assert REFUSED in line
    assert "--version X.Y.Z" in line


def test_a_given_version_is_not_looked_up(machine: Machine) -> None:
    r = machine.run("--version", "4.5.6", refuse="/releases/latest")
    assert r.returncode == 0, r.stderr
    (download,) = machine.requests()
    assert "/releases/download/v4.5.6/doppler-4.5.6-" in download


def test_a_broken_tarball_leaves_the_previous_install(
    machine: Machine,
) -> None:
    machine.install(machine.prefix, "old")
    machine.tarball.write_bytes(b"not a tarball")
    r = machine.run()
    assert r.returncode == 1
    assert "get-doppler: could not extract" in r.stderr
    assert "--version X.Y.Z" in r.stderr
    assert machine.library() == "old"


def test_an_install_without_bin_is_backed_up_and_restored(
    machine: Machine,
) -> None:
    machine.install(machine.prefix, "old")
    r = machine.run()
    assert r.returncode == 0, r.stderr
    assert machine.library() == "new"
    r = machine.run("--restore")
    assert r.returncode == 0, r.stderr
    assert "Restored to" in r.stdout
    assert machine.library() == "old"


@pytest.mark.parametrize("option", ["--prefix", "--version"])
def test_an_option_without_its_value_is_named(
    machine: Machine, option: str
) -> None:
    line = _one_sentence(machine.run(option))
    assert f"{option} needs a value" in line
    assert machine.requests() == []
