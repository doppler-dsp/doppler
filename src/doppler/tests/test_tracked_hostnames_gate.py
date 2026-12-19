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

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_tracked_hostnames.py"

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
    """A HOME with *config* as its ssh config, and a PATH holding git only."""
    home = tmp_path / "home"
    (home / ".ssh").mkdir(parents=True)
    (home / ".ssh" / "config").write_text(config, encoding="utf-8")
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    git = shutil.which("git")
    assert git is not None
    os.symlink(git, bin_dir / "git")
    return {"HOME": str(home), "PATH": str(bin_dir)}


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
    repo: Path, env: dict[str, str], exempt: str
) -> subprocess.CompletedProcess:
    """The script over *repo*, with *exempt* as its list."""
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


def test_a_listed_file_that_still_names_one_passes(tmp_path: Path) -> None:
    """The negative control: the same file, listed, is accepted."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": f"measured on {ALIAS}\n"})
    done = _run(repo, env, "notes.txt\n")
    assert done.returncode == 0, done.stdout + done.stderr


def test_a_listed_file_that_is_clean_is_stale(tmp_path: Path) -> None:
    """The list shrinks: a listed file with no name fails until its entry is
    removed in the same commit that cleans it."""
    env = _env(tmp_path, SSH)
    repo = _repo(tmp_path, {"notes.txt": "no machine here\n"})
    done = _run(repo, env, "notes.txt\n")
    assert done.returncode == 1, done.stdout + done.stderr
    assert "stale entry (clean now): notes.txt" in done.stdout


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
