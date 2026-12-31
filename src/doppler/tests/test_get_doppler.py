"""scripts/get-doppler.sh against a fake curl: no network.

The script runs under ``set -euo pipefail``, so a command that fails outside
an ``if`` ends it before any message written below that command. That is how
a refused version lookup came to print ``curl: (22) ... 403`` and nothing
else (doppler#3548). What is held here:

- the latest version comes from the redirect of ``releases/latest``, never
  from ``api.github.com``, which allows an address 60 requests an hour;
- a refused lookup, a refused download and a broken tarball each end in a
  sentence that says why and what to do next;
- an install, an upgrade and ``--restore`` touch only files that doppler
  installed, whatever else is in the prefix (doppler#4290): the script used
  to move the prefix's whole ``include/``, ``lib/`` and ``bin/`` into its
  backup, and the next upgrade deleted that backup;
- one that stops halfway leaves the prefix as it was.

The fake ``curl`` appends its arguments to ``$CALLS``. It refuses a request
whose URL contains ``$REFUSE``, answers a lookup with ``$LATEST`` and a
download with a copy of ``$SERVED``. A fake ``uname`` makes the platform one
that has a tarball, whatever machine runs the test. A fake ``mv`` does
what ``$MV_HOW`` says at the ``$MV_STOP``-th call: it fails, sends the script
a Ctrl+C or a ``kill -9``, or starts a second run and waits for it.
"""

from __future__ import annotations

import os
import signal
import subprocess
import tarfile
import tempfile
from pathlib import Path

import pytest

from doppler.tests._platform import skip_without_posix_shell
from doppler.tests._repo import repo_root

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

_MV = """#!/usr/bin/env bash
echo mv >> "$MV_CALLS"
if [ "$(wc -l < "$MV_CALLS")" -eq "${MV_STOP:-0}" ]; then
  case "$MV_HOW" in
    ctrl-c) kill -INT "$PPID" ;;
    killed) kill -9 "$PPID"; exit 1 ;;
    # Across two file systems mv copies: half a copy, and the original.
    half) printf half > "${@: -1}"; kill -9 "$PPID"; exit 1 ;;
    second)
      MV_STOP=0 bash "$SCRIPT" $SECOND > "$MV_CALLS.out" 2> "$MV_CALLS.err"
      echo "$?" > "$MV_CALLS.rc" ;;
    *) echo "mv: No space left on device" >&2; exit 1 ;;
  esac
fi
PATH="$REAL_PATH" exec mv "$@"
"""

#: Two releases that differ in files: v2 lacks old.h and has new.h.
V1 = {
    "bin/wfmgen": "\x7fELF 1",
    "include/doppler/fft.h": "fft 1",
    "include/doppler/old/old.h": "old 1",
    "lib/libdoppler.a": "lib 1",
    "lib/libdoppler.so.1.0.0": "so 1",
    "lib/pkgconfig/doppler.pc": "Version: 1.0.0\n",
    "lib/cmake/doppler/doppler-config.cmake": "cmake 1",
    "share/doc/doppler/LICENSE": "license",
}
V2 = {
    "bin/wfmgen": "\x7fELF 2",
    "include/doppler/fft.h": "fft 2",
    "include/doppler/new/new.h": "new 2",
    "lib/libdoppler.a": "lib 2",
    "lib/libdoppler.so.2.0.0": "so 2",
    "lib/pkgconfig/doppler.pc": "Version: 2.0.0\n",
    "lib/cmake/doppler/doppler-config.cmake": "cmake 2",
    "share/doc/doppler/LICENSE": "license",
}
#: What other programs have in the same prefix.
OTHERS = {
    "bin/other-tool": "tool",
    "include/other.h": "other",
    "include/fft/fft.h": "another fft",
    "lib/libother.so": "other so",
    "lib/pkgconfig/other.pc": "other pc",
    "lib/cmake/other/other-config.cmake": "other cmake",
    "share/doc/other/README": "other readme",
}


def put(root: Path, files: dict[str, str]) -> None:
    """Write ``files``, a name and its text each, below ``root``."""
    for name, text in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_text(text, encoding="utf-8")


def tree(root: Path) -> dict[str, str]:
    """Every file below ``root``, but for the script's own folders."""
    return {
        name: p.read_text(encoding="utf-8")
        for p in sorted(root.rglob("*"))
        if p.is_file()
        and not (name := p.relative_to(root).as_posix()).startswith(
            ".get-doppler"
        )
    }


class Machine:
    """A prefix, a fake network and the way to run the script on them."""

    def __init__(self, tmp_path: Path) -> None:
        self.tmp = tmp_path
        self.prefix = tmp_path / "prefix"
        self.calls = tmp_path / "calls"
        self.calls.write_text("", encoding="utf-8")
        self.stubs = tmp_path / "stubs"
        self.stubs.mkdir()
        self.mv_calls = tmp_path / "mv-calls"
        for name, text in (("curl", _CURL), ("uname", _UNAME), ("mv", _MV)):
            (self.stubs / name).write_text(text, encoding="utf-8")
            (self.stubs / name).chmod(0o755)
        self.tarball = tmp_path / "doppler.tar.gz"
        self.serve(V1)

    def serve(self, files: dict[str, str]) -> None:
        """Make ``files`` the content of the tarball the network has."""
        with tempfile.TemporaryDirectory(dir=self.tmp) as root:
            put(Path(root), files)
            with tarfile.open(self.tarball, "w:gz") as tar:
                tar.add(root, arcname=".")

    def requests(self) -> list[str]:
        """The arguments of every curl call so far."""
        return self.calls.read_text(encoding="utf-8").splitlines()

    def run(
        self,
        *args: str,
        refuse: str = "",
        latest: str = f"{RELEASES}/tag/v1.2.3",
        mv_stop: int = 0,
        mv_how: str = "",
    ) -> subprocess.CompletedProcess[str]:
        """Run the script with ``args`` on this machine's prefix."""
        skip_without_posix_shell("scripts/get-doppler.sh")
        self.mv_calls.write_text("", encoding="utf-8")
        env = {
            **os.environ,
            "REAL_PATH": os.environ["PATH"],
            "MV_CALLS": str(self.mv_calls),
            "MV_STOP": str(mv_stop),
            "MV_HOW": mv_how,
            "SCRIPT": str(SCRIPT),
            "SECOND": " ".join(args),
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
    assert tree(machine.prefix) == V1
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


def test_a_v_before_the_version_is_dropped(machine: Machine) -> None:
    assert machine.run("--version", "v4.5.6").returncode == 0
    assert "/download/v4.5.6/doppler-4.5.6-" in machine.requests()[0]


def test_a_broken_tarball_changes_nothing(machine: Machine) -> None:
    put(machine.prefix, OTHERS | V1)
    machine.tarball.write_bytes(b"not a tarball")
    r = machine.run()
    assert r.returncode == 1
    assert "get-doppler: could not extract" in r.stderr
    assert tree(machine.prefix) == OTHERS | V1


def test_a_tarball_without_the_library_changes_nothing(
    machine: Machine,
) -> None:
    put(machine.prefix, OTHERS | V1)
    machine.serve({"include/doppler/fft.h": "fft"})
    assert "no lib/libdoppler.a" in _one_sentence(machine.run())
    assert tree(machine.prefix) == OTHERS | V1


def test_an_install_without_bin_is_upgraded_and_restored(
    machine: Machine,
) -> None:
    no_bin = {n: t for n, t in V1.items() if not n.startswith("bin/")}
    put(machine.prefix, no_bin)
    machine.serve(V2)
    assert machine.run().returncode == 0
    assert tree(machine.prefix) == V2
    assert machine.run("--restore").returncode == 0
    assert tree(machine.prefix) == no_bin


def test_other_programs_keep_their_files_over_upgrades_and_a_restore(
    machine: Machine,
) -> None:
    put(machine.prefix, OTHERS)
    (machine.prefix / "include" / "empty").mkdir()
    for files in (V1, V2 | {"include/empty/a.h": "a"}, V1, V2):
        machine.serve(files)
        r = machine.run()
        assert r.returncode == 0, r.stderr
        # Equal, so a file the release no longer has is gone as well.
        assert tree(machine.prefix) == OTHERS | files
    late = {"include/doppler-extra.h": "late", "bin/late": "late"}
    put(machine.prefix, late)
    r = machine.run("--restore")
    assert r.returncode == 0, r.stderr
    assert tree(machine.prefix) == OTHERS | late | V1
    assert not (machine.prefix / "include" / "doppler" / "new").exists()
    assert (machine.prefix / "include" / "empty").is_dir()
    assert "nothing to restore" in _one_sentence(machine.run("--restore"))
    assert tree(machine.prefix) == OTHERS | late | V1


def test_an_install_without_a_list_is_upgraded_by_doppler_names(
    machine: Machine,
) -> None:
    put(machine.prefix, OTHERS | V1)
    machine.serve(V2)
    r = machine.run()
    assert r.returncode == 0, r.stderr
    assert tree(machine.prefix) == OTHERS | V2
    assert machine.run("--restore").returncode == 0
    assert tree(machine.prefix) == OTHERS | V1


def test_the_backup_of_an_earlier_script_is_never_touched(
    machine: Machine,
) -> None:
    put(machine.prefix, V1)
    backup = machine.prefix / ".get-doppler-backup"
    put(backup, OTHERS | V1)
    for args in ((), (), (), ("--restore",)):
        r = machine.run(*args)
        assert r.returncode == 0, r.stderr
        (line,) = r.stderr.splitlines()
        assert str(backup) in line
        assert "may hold other programs' files" in line
        assert tree(backup) == OTHERS | V1
    assert tree(machine.prefix) == V1


@pytest.mark.parametrize(
    "name", ["include/fft/fft.h", "bin/wfmgen", "include/doppler/fft.h"]
)
def test_a_file_that_is_not_dopplers_is_not_replaced(
    machine: Machine, name: str
) -> None:
    """A release's name that another program has: nothing is touched.

    ``include/fft/`` was in releases before 0.53.0, ``bin/wfmgen`` is also a
    script of the Python package, and ``include/doppler`` may be a link to a
    source tree.
    """
    machine.serve(V2 | {name: "from the release"})
    there = OTHERS
    if name == "bin/wfmgen":
        there = OTHERS | {name: "#!/usr/bin/python3\n"}
    if name == "include/doppler/fft.h":
        put(machine.tmp / "source", {"fft.h": "the source"})
        (machine.prefix / "include").mkdir(parents=True)
        (machine.prefix / "include" / "doppler").symlink_to(
            machine.tmp / "source"
        )
    put(machine.prefix, there)
    before = tree(machine.prefix)
    r = machine.run()
    assert r.returncode == 1
    assert "nothing was changed" in r.stderr
    assert str(machine.prefix / name).startswith(
        r.stderr.splitlines()[1].strip()
    )
    assert tree(machine.prefix) == before
    assert ("pip installs" in r.stderr) == (name == "bin/wfmgen")
    if name == "include/doppler/fft.h":
        assert tree(machine.tmp / "source") == {"fft.h": "the source"}


def _ready(
    machine: Machine, restore: bool
) -> tuple[tuple[str, ...], dict[str, str], dict[str, str]]:
    """An upgrade or a restore to run: its arguments, the files of doppler
    before it, and those after it."""
    put(machine.prefix, OTHERS)
    assert machine.run().returncode == 0
    machine.serve(V2)
    if not restore:
        return (), V1, V2
    assert machine.run().returncode == 0
    return ("--restore",), V2, V1


#: Every file leaves and every file arrives, each by one mv.
MOVES = len(V1) + len(V2)


@pytest.mark.parametrize("how", ["fails", "ctrl-c"])
@pytest.mark.parametrize("restore", [False, True])
def test_a_stop_halfway_puts_everything_back(
    machine: Machine, restore: bool, how: str
) -> None:
    """Stop at every single move, the first to the last."""
    args, here, there = _ready(machine, restore)
    for n in range(1, MOVES + 1):
        r = machine.run(*args, mv_stop=n, mv_how=how)
        assert r.returncode == (130 if how == "ctrl-c" else 1), r.stderr
        assert "is as it was before" in r.stderr
        assert tree(machine.prefix) == OTHERS | here, f"stopped at move {n}"
        assert not (machine.prefix / ".get-doppler" / "old").exists()
    r = machine.run(*args)
    assert r.returncode == 0, r.stderr
    assert tree(machine.prefix) == OTHERS | there


@pytest.mark.parametrize("how", ["killed", "half"])
@pytest.mark.parametrize("restore", [False, True])
def test_a_killed_run_is_undone_by_the_next(
    machine: Machine, restore: bool, how: str
) -> None:
    """``kill -9`` at every single move, also with half a file copied."""
    args, here, there = _ready(machine, restore)
    for n in range(1, MOVES + 1):
        r = machine.run(*args, mv_stop=n, mv_how=how)
        assert r.returncode == -signal.SIGKILL
        # The next run gets no further than the download.
        r = machine.run(refuse="/releases/download/")
        assert "put back the install from before it" in r.stderr
        assert tree(machine.prefix) == OTHERS | here, f"killed at move {n}"
    # The backup is whole as well, so a restore still gives all of it.
    r = machine.run(*args)
    assert r.returncode == 0, r.stderr
    assert tree(machine.prefix) == OTHERS | there


@pytest.mark.parametrize("restore", [False, True])
def test_a_run_killed_after_its_last_move_is_finished_by_the_next(
    machine: Machine, restore: bool
) -> None:
    args, here, there = _ready(machine, restore)
    # The two after the last file: moving becomes done, then the list.
    for n, now in ((MOVES + 1, here), (MOVES + 2, there)):
        r = machine.run(*args, mv_stop=n, mv_how="killed")
        assert r.returncode == -signal.SIGKILL
        machine.run(refuse="/releases/download/")
        assert tree(machine.prefix) == OTHERS | now
    r = machine.run("--restore")
    assert r.returncode == (1 if restore else 0), r.stderr
    assert tree(machine.prefix) == OTHERS | V1


@pytest.mark.parametrize("restore", [False, True])
def test_a_second_run_at_the_same_time_refuses(
    machine: Machine, restore: bool
) -> None:
    args, here, there = _ready(machine, restore)
    for n in (1, len(here), len(here) + 1, MOVES):
        r = machine.run(*args, mv_stop=n, mv_how="second")
        assert r.returncode == 0, r.stderr
        assert tree(machine.prefix) == OTHERS | there
        second = Path(f"{machine.mv_calls}.err").read_text("utf-8")
        assert "another get-doppler, process " in second
        assert Path(f"{machine.mv_calls}.rc").read_text("utf-8") == "1\n"
        # Back to where this began.
        machine.serve(here)
        assert machine.run().returncode == 0
        machine.serve(V2)
        if restore:
            machine.serve(V1)
            assert machine.run().returncode == 0
            machine.serve(V2)
            assert machine.run().returncode == 0


def test_a_lock_of_a_process_that_runs_is_named(machine: Machine) -> None:
    """Process 1 always runs, and is another user's for all but root."""
    state = machine.prefix / ".get-doppler"
    state.mkdir(parents=True)
    (state / "lock").symlink_to("1")
    line = _one_sentence(machine.run())
    assert "process 1," in line
    assert f"delete {state}/lock" in line
    (state / "lock").unlink()
    assert machine.run().returncode == 0


def test_a_prefix_that_cannot_be_written_is_said_at_once(
    machine: Machine,
) -> None:
    machine.prefix.write_text("a file, so that root fails too", "utf-8")
    line = _one_sentence(machine.run())
    assert f"cannot write to {machine.prefix}" in line
    assert "sudo" in line
    assert len(machine.requests()) == 1


@pytest.mark.parametrize("option", ["--prefix", "--version"])
def test_an_option_without_its_value_is_named(
    machine: Machine, option: str
) -> None:
    line = _one_sentence(machine.run(option))
    assert f"{option} needs a value" in line
    assert machine.requests() == []
