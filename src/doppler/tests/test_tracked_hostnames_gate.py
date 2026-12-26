"""A tracked file that names a machine is refused unless it is listed, and a
listed file that no longer names one is refused as stale.

``scripts/check_tracked_hostnames.py`` runs the same name set as the commit
leg, and its exempt list is a ratchet: it may only shrink. Each case below
runs the real script in a scratch repository, with a temporary HOME whose ssh
config supplies a generic alias and a PATH that holds only git, so tailscale
cannot add this machine's own name to the set. The alias is never printed in
a test assertion, and the script's output must mask it.

The cases cover both directions: a new name fails, a listed file that is
clean fails as stale, a listed path no longer tracked fails as stale, and a
run whose set holds nothing beyond this host says it is not checking.
"""

from __future__ import annotations

import os
import shutil
import socket
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_tracked_hostnames.py"
SCRIPTS = REPO / "scripts"

#: A generic alias, long enough to be a name (MIN_NAME_LEN is 5).
ALIAS = "probe-alias-node"
EXEMPT = ".tracked-hostnames-exempt"


def _git(cwd: Path, *args: str) -> None:
    subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=cwd,
        check=True,
        capture_output=True,
        text=True,
    )


def _env(tmp_path: Path, config: str) -> dict[str, str]:
    """A HOME with *config* as its ssh config, and a PATH holding git's own
    directory.

    Both HOME and USERPROFILE are set: POSIX reads HOME, Windows reads
    USERPROFILE. PATH is git's directory, not a symlink in a new one: a
    symlink without ``.exe`` cannot run on Windows. Tailscale is not kept off
    PATH; the run names a tailscale command that does not exist instead (see
    :func:`_run`), so the source is absent wherever git lives. The rest of
    the environment is kept from os.environ: SYSTEMROOT and PATHEXT are needed
    by Windows processes, so only the three keys above change.
    """
    home = tmp_path / "home"
    (home / ".ssh").mkdir(parents=True)
    (home / ".ssh" / "config").write_text(config, encoding="utf-8")
    git = shutil.which("git")
    assert git is not None
    return {
        **os.environ,
        "HOME": str(home),
        "USERPROFILE": str(home),
        "PATH": os.path.dirname(git),
    }


def _repo(tmp_path: Path, files: dict[str, str]) -> Path:
    """A repository whose index holds *files*, each committed once."""
    repo = tmp_path / "repo"
    repo.mkdir()
    _git(repo, "init", "-q")
    for rel, text in files.items():
        path = repo / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    _git(repo, "add", "-A")
    _git(repo, "commit", "-q", "-m", "fixture")
    return repo


def _run(
    repo: Path, env: dict[str, str], exempt: str, *extra: str
) -> subprocess.CompletedProcess:
    """The script over *repo*, with *exempt* as its list and *extra* flags."""
    listing = repo.parent / "exempt.txt"
    listing.write_text(exempt, encoding="utf-8")
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--repo",
            str(repo),
            "--exempt",
            str(listing),
            "--tailscale-cmd",
            str(repo.parent / "no-tailscale"),
            *extra,
        ],
        capture_output=True,
        text=True,
        env=env,
    )


SSH = f"Host {ALIAS}\n    HostName 10.0.0.9\n"


def test_a_new_name_in_an_unlisted_file_is_refused(tmp_path: Path) -> None:
    """The failing case: a tracked file names the alias and nothing lists it.
    The output names the path and masks the alias."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": f"measured on {ALIAS}\n"})
    done = _run(repo, env, "")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "new name in an unlisted file: notes.txt" in done.stdout
    assert ALIAS not in done.stdout and ALIAS not in done.stderr


@pytest.mark.parametrize(
    "text",
    [
        f"measured on {ALIAS}-two, whose uv is old\n",
        f"~/runs/old-{ALIAS}/log\n",
        f"{ALIAS}'s clock\n",
    ],
)
def test_a_name_with_a_suffix_or_prefix_is_refused(
    tmp_path: Path, text: str
) -> None:
    """A hyphen joins a name to what follows it; it does not hide it."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": text})
    done = _run(repo, env, "")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "new name in an unlisted file: notes.txt" in done.stdout
    assert ALIAS not in done.stdout and ALIAS not in done.stderr


def test_a_longer_word_is_not_the_name(tmp_path: Path) -> None:
    """The negative control: letters or digits run on, so it is another
    word."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": f"{ALIAS}s my{ALIAS} {ALIAS}2\n"})
    done = _run(repo, env, "")
    assert done.returncode == 0, done.stdout + done.stderr


def test_a_listed_file_that_still_names_one_passes(tmp_path: Path) -> None:
    """The negative control: the same file, listed, is accepted."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": f"measured on {ALIAS}\n"})
    done = _run(repo, env, "notes.txt\n")
    assert done.returncode == 0, done.stdout + done.stderr


def test_a_listed_file_that_is_clean_is_advisory_by_default(
    tmp_path: Path,
) -> None:
    """A listed file that no longer names a machine is advisory in the default
    run. This machine's names do not decide another machine's entry, so the
    run passes and says so."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": "no machine here\n"})
    done = _run(repo, env, "notes.txt\n")
    assert done.returncode == 0, done.stdout + done.stderr
    assert "advisory: 1 listed entr(y/ies) name no machine" in done.stdout
    assert "notes.txt" not in done.stdout, done.stdout


def test_check_stale_fails_on_a_clean_listed_file(tmp_path: Path) -> None:
    """The explicit shrink: ``--check-stale``, run where the names are known,
    fails on the same clean entry, so the list shrinks in that commit."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": "no machine here\n"})
    done = _run(repo, env, "notes.txt\n", "--check-stale")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "stale entry (clean now): notes.txt" in done.stdout


def test_check_stale_refuses_where_names_are_unknown(tmp_path: Path) -> None:
    """On a machine that cannot see the names, ``--check-stale`` exits 2 and
    says why. It must not pass, because a clean verdict would be a guess."""
    env = _env(tmp_path, "")
    repo = _repo(tmp_path, {"notes.txt": "no machine here\n"})
    done = _run(repo, env, "notes.txt\n", "--check-stale")
    assert done.returncode == 2, done.stdout + done.stderr
    assert "cannot run here" in done.stdout


def test_no_longer_tracked_fails_even_where_names_are_unknown(
    tmp_path: Path,
) -> None:
    """A path that git no longer tracks is stale on every machine, because git
    alone sees it. The names are not needed to decide it."""
    env = _env(tmp_path, "")
    repo = _repo(tmp_path, {"keep.txt": "fine\n"})
    done = _run(repo, env, "gone.txt\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "stale entry (no longer tracked): gone.txt" in done.stdout


def test_a_listed_path_no_longer_tracked_is_stale(tmp_path: Path) -> None:
    """A path removed from the index but still listed is stale too."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"keep.txt": "fine\n"})
    done = _run(repo, env, "gone.txt\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "stale entry (no longer tracked): gone.txt" in done.stdout


def test_with_nothing_beyond_this_host_it_says_it_is_not_checking(
    tmp_path: Path,
) -> None:
    """CI's case: no ssh config and no tailscale, so the set is this host's
    name alone. The check passes and says it did not run, rather than
    passing silently; a clean list would otherwise read as a result."""
    env = _env(tmp_path, "")
    repo = _repo(tmp_path, {"notes.txt": f"measured on {ALIAS}\n"})
    done = _run(repo, env, "")
    assert done.returncode == 0, done.stdout + done.stderr
    assert "not checked" in done.stdout
    assert socket.gethostname() not in done.stdout


def test_with_no_home_at_all_the_gate_runs_and_does_not_crash(
    tmp_path: Path,
) -> None:
    """A platform can have no home to find, as Windows does without
    USERPROFILE. The script must not crash there: no ssh config is an empty
    source, and the run says what it did. This reproduces the no-home case on
    any platform by stripping HOME and USERPROFILE from the environment."""
    env = _env(tmp_path, SSH)
    del env["HOME"]
    del env["USERPROFILE"]
    repo = _repo(tmp_path, {"notes.txt": f"measured on {ALIAS}\n"})
    done = _run(repo, env, "")
    # POSIX falls back to the account's home when HOME is unset, so the names
    # this run sees depend on the machine; the claim is only that it runs.
    assert "Could not determine" not in done.stderr, done.stderr
    assert "Traceback" not in done.stderr, done.stderr
    assert done.returncode in (0, 1), done.stdout + done.stderr
    assert done.stdout.startswith("check_tracked_hostnames:"), done.stdout


def test_machine_names_survives_an_undeterminable_home(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """The Windows failure, reproduced in-process on any platform: with
    ``Path.home()`` raising ``RuntimeError`` the derived set is still built.
    The own-host name is kept, and no ssh config contributes. Removing the
    fallback in ``bench_report.machine_names`` turns this red."""
    import importlib.util
    import pathlib

    spec = importlib.util.spec_from_file_location(
        "bench_report_gate_test", SCRIPTS / "bench_report.py"
    )
    br = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(br)

    def no_home() -> pathlib.Path:
        raise RuntimeError("Could not determine home directory.")

    monkeypatch.setattr(pathlib.Path, "home", staticmethod(no_home))
    monkeypatch.setattr(br, "_tailscale_names", lambda *_a: set())
    names = br.machine_names(repo=REPO)
    assert isinstance(names, frozenset)
    own = socket.gethostname().lower()
    if len(own) >= br.MIN_NAME_LEN and own not in br.tracked_components(REPO):
        assert own in names


PREFIX = "lock/data/dttl/MANIFEST-*"


def test_a_prefix_entry_exempts_the_files_it_names(tmp_path: Path) -> None:
    """The one case the prefix entry exists for: files whose names carry a
    machine, listed as one pattern. Both files name the alias; the pattern
    covers both, so the run passes."""
    env = _env(tmp_path, SSH)
    repo = _repo(
        tmp_path,
        {
            f"lock/data/dttl/MANIFEST-e1-{ALIAS}": f"node {ALIAS}\n",
            f"lock/data/dttl/MANIFEST-e2-{ALIAS}": f"node {ALIAS}\n",
        },
    )
    done = _run(repo, env, PREFIX + "\n")
    assert done.returncode == 0, done.stdout + done.stderr
    assert ALIAS not in done.stdout and ALIAS not in done.stderr


def test_a_new_file_under_the_prefix_is_exempt_the_documented_cost(
    tmp_path: Path,
) -> None:
    """The known cost, pinned so it is not discovered later: a file added
    under the prefix after the list was written is exempt too, because the
    list cannot see it. Removing the prefix match would turn this red."""
    env = _env(tmp_path, SSH)
    repo = _repo(
        tmp_path,
        {
            f"lock/data/dttl/MANIFEST-old-{ALIAS}": f"node {ALIAS}\n",
            f"lock/data/dttl/MANIFEST-new-{ALIAS}": f"node {ALIAS}\n",
        },
    )
    done = _run(repo, env, PREFIX + "\n")
    assert done.returncode == 0, done.stdout + done.stderr


def test_a_prefix_does_not_reach_a_subdirectory(tmp_path: Path) -> None:
    """The prefix stops at its own directory: a file in a subdirectory that
    names the alias is still a new name."""
    env = _env(tmp_path, SSH)
    repo = _repo(
        tmp_path,
        {"lock/data/dttl/sub/notes.txt": f"node {ALIAS}\n"},
    )
    done = _run(repo, env, PREFIX + "\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "new name in an unlisted file" in done.stdout


@pytest.mark.parametrize(
    "entry",
    [
        "*",
        "lock/data/dttl/*",
        "MANIFEST-*",
        "lock/*",
        "lock/MANIFEST-*",
        "lock/*/MANIFEST-*",
        "lock/data/*/MANIFEST-*",
    ],
)
def test_a_broader_pattern_is_refused(tmp_path: Path, entry: str) -> None:
    """Each pattern here would reach a whole tree or a shallow directory, or
    puts the star somewhere other than the end. Each is refused as a failure,
    and it exempts nothing: the file it would have covered is still a new
    name. Removing the refusal in entry_error turns this red."""
    env = _env(tmp_path, SSH)
    repo = _repo(
        tmp_path,
        {f"lock/data/dttl/MANIFEST-x-{ALIAS}": f"node {ALIAS}\n"},
    )
    done = _run(repo, env, entry + "\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "refused exempt pattern" in done.stdout
    assert "new name in an unlisted file" in done.stdout


def test_a_prefix_whose_files_are_clean_is_advisory_then_stale(
    tmp_path: Path,
) -> None:
    """The ratchet applies to a prefix as to a plain entry: when the files it
    matches no longer name a machine, the default run advises, and
    --check-stale fails."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"lock/data/dttl/MANIFEST-a": "no machine here\n"})
    advisory = _run(repo, env, PREFIX + "\n")
    assert advisory.returncode == 0, advisory.stdout + advisory.stderr
    assert "advisory: 1 listed entr(y/ies)" in advisory.stdout
    strict = _run(repo, env, PREFIX + "\n", "--check-stale")
    assert strict.returncode == 1, strict.stdout + strict.stderr
    assert "stale entry (clean now): lock/data/dttl/MANIFEST-*" in (
        strict.stdout
    )


def test_a_prefix_matching_no_tracked_file_is_stale(tmp_path: Path) -> None:
    """A prefix that matches nothing tracked is a stale entry: it would
    otherwise exempt a file that has not existed since."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"keep.txt": "fine\n"})
    done = _run(repo, env, PREFIX + "\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "stale entry (matches no tracked file)" in done.stdout


def test_many_clean_entries_are_one_line(tmp_path: Path) -> None:
    """A machine that knows fewer names than the list was taken from sees
    most entries clean: the default run says so once, with the count, not
    once per entry (#3776's third comment: 249 lines on every lint run)."""
    env = _env(tmp_path, SSH)
    files = {f"n{i}.txt": "no machine here\n" for i in range(5)}
    repo = _repo(tmp_path, files)
    done = _run(repo, env, "".join(f"{f}\n" for f in files))
    assert done.returncode == 0, done.stdout + done.stderr
    lines = [
        ln
        for ln in done.stdout.splitlines()
        if ln.startswith("check_tracked_hostnames: advisory:")
    ]
    assert len(lines) == 1, done.stdout
    assert "5 listed entr(y/ies)" in lines[0]


@pytest.mark.parametrize(
    ("path", "exempt"),
    [
        ("benchmarks/published/v0.88.0/native.json", True),
        ("benchmarks/published/v0.89.0/native.json", False),
        ("benchmarks/published/v0.88.0/notes.md", False),
    ],
)
def test_a_published_set_keeps_its_node_up_to_the_cutoff(
    tmp_path: Path, path: str, exempt: bool
) -> None:
    """A snapshot of a set up to LAST_SET_WITH_NODE that names a machine
    passes unlisted; a later set, or any other file there, is a new name.
    The cutoff is bench_report's, the one published_machine_problems uses."""
    env = _env(tmp_path, SSH)
    doc = f'{{"machine_info": {{"node": "{ALIAS}"}}}}\n'
    repo = _repo(tmp_path, {path: doc})
    done = _run(repo, env, "")
    assert (done.returncode == 0) is exempt, done.stdout + done.stderr
    if not exempt:
        assert "new name in an unlisted file" in done.stdout
