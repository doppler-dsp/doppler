"""A commit message that names a machine this checkout knows is refused.

``scripts/check_commit_hostnames.py`` scans the messages on a branch, and its
one-message form is the commit-msg hook. The names it refuses come from
``bench_report.machine_names``: this machine's own name, the ssh config's
``Host`` aliases and ``HostName`` values, and tailscale peers. None of those
names is written into the repository, so the fixtures below use generic
aliases and read the set from a temporary HOME.

Every case runs the real script in a scratch repository, so the assertion is
about the script's exit status and its output on a git history, not about a
model of it. The output must never print the whole name: a failing report
that printed the set would leak the set.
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
SCRIPT = REPO / "scripts" / "check_commit_hostnames.py"

#: A generic alias, long enough to be a name (MIN_NAME_LEN is 5).
ALIAS = "probe-alias-node"


def _git(cwd: Path, *args: str) -> str:
    return subprocess.run(
        [
            "git",
            "-c",
            "user.email=fixture@example.com",
            "-c",
            "user.name=fixture",
            *args,
        ],
        cwd=cwd,
        check=True,
        capture_output=True,
        text=True,
    ).stdout.strip()


def _home(tmp_path: Path, config: str) -> Path:
    """A temporary HOME whose ssh config is *config*."""
    home = tmp_path / "home"
    (home / ".ssh").mkdir(parents=True)
    (home / ".ssh" / "config").write_text(config, encoding="utf-8")
    return home


def _branch(tmp_path: Path, body: str) -> Path:
    """A repo with origin/main at its first commit and one commit on top
    whose message is *body*, so the range check has exactly that commit."""
    repo = tmp_path / "repo"
    repo.mkdir()
    _git(repo, "init", "-q")
    (repo / "f").write_text("a\n", encoding="utf-8")
    _git(repo, "add", "f")
    _git(repo, "commit", "-q", "-m", "base")
    _git(repo, "update-ref", "refs/remotes/origin/main", "HEAD")
    (repo / "f").write_text("b\n", encoding="utf-8")
    _git(repo, "commit", "-q", "-a", "-m", body)
    return repo


def _run(repo: Path, home: Path, *extra: str) -> subprocess.CompletedProcess:
    """Run the script with a HOME of its own and a PATH that holds git's own
    directory.

    HOME and USERPROFILE both point at the temporary home (POSIX reads HOME,
    Windows reads USERPROFILE). Tailscale is kept out by naming a command that
    does not exist: ``tailscale status`` reports this node by its own name, so
    without that the local hostname would be refused through tailscale and a
    test of the socket source would pass with that source removed.
    """
    git = shutil.which("git")
    assert git is not None, "git is needed to run the script"
    env = {
        **os.environ,
        "HOME": str(home),
        "USERPROFILE": str(home),
        "PATH": os.path.dirname(git),
    }
    no_tailscale = str(home.parent / "no-tailscale")
    return subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--repo",
            str(repo),
            "--tailscale-cmd",
            no_tailscale,
            *extra,
        ],
        capture_output=True,
        text=True,
        env=env,
        check=False,
    )


def test_clean_message_passes(tmp_path: Path) -> None:
    repo = _branch(tmp_path, "docs: tidy the index")
    home = _home(tmp_path, f"Host {ALIAS}\n  HostName 10.0.0.9\n")
    proc = _run(repo, home)
    assert proc.returncode == 0, proc.stdout


def test_ssh_alias_in_a_message_is_refused(tmp_path: Path) -> None:
    """The sabotage: a message naming an alias from the temp HOME's ssh
    config goes red. Stop reading the ssh config in ``machine_names`` and
    this case goes green."""
    repo = _branch(tmp_path, f"bench: measured on {ALIAS} today")
    home = _home(tmp_path, f"Host {ALIAS}\n")
    proc = _run(repo, home)
    assert proc.returncode == 1, proc.stdout
    assert "begins 'pro'" in proc.stdout
    # Only the first characters print, never the whole name.
    assert ALIAS not in proc.stdout


def test_local_hostname_in_a_message_is_refused(tmp_path: Path) -> None:
    """The sabotage: a message naming this machine's own name goes red."""
    own = socket.gethostname()
    if len(own) < 5:
        import pytest

        pytest.skip("this machine's name is shorter than the minimum")
    repo = _branch(tmp_path, f"fix: slow on {own}")
    home = _home(tmp_path, "")
    proc = _run(repo, home)
    assert proc.returncode == 1, proc.stdout
    assert own not in proc.stdout


def test_a_public_forge_is_not_a_machine(tmp_path: Path) -> None:
    """A forge name in the ssh config names a service, not a neighbour, so a
    message that cites it passes."""
    repo = _branch(tmp_path, "docs: link github.com for the issue")
    home = _home(tmp_path, "Host github.com\n  HostName github.com\n")
    proc = _run(repo, home)
    assert proc.returncode == 0, proc.stdout


def test_a_short_alias_cannot_flag_ordinary_words(tmp_path: Path) -> None:
    """An alias under the minimum length is not in the set, so the word it
    spells passes. A ``Host dev`` alias must not refuse every commit that
    says "dev"."""
    repo = _branch(tmp_path, "feat: the dev loop is faster")
    home = _home(tmp_path, "Host dev\n")
    proc = _run(repo, home)
    assert proc.returncode == 0, proc.stdout


def test_a_wildcard_host_names_nothing(tmp_path: Path) -> None:
    """``Host *.corp`` is a pattern, not a machine, so its text passes."""
    repo = _branch(tmp_path, "docs: the corp network note")
    home = _home(tmp_path, "Host *.corp\n")
    proc = _run(repo, home)
    assert proc.returncode == 0, proc.stdout


def test_one_message_form_refuses_an_alias(tmp_path: Path) -> None:
    """The commit-msg hook's form: one message file, the same rule. Git's own
    comment lines are not part of the commit and do not count."""
    msg = tmp_path / "COMMIT_EDITMSG"
    msg.write_text(
        f"wip: {ALIAS} trial\n# Please enter the commit message\n",
        encoding="utf-8",
    )
    home = _home(tmp_path, f"Host {ALIAS}\n")
    proc = _run(tmp_path, home, "--message", str(msg))
    assert proc.returncode == 1, proc.stdout
    assert ALIAS not in proc.stdout


def test_a_missing_origin_main_scans_nothing_and_says_so(
    tmp_path: Path,
) -> None:
    """No origin/main to measure from is said out loud, not a silent pass."""
    repo = tmp_path / "repo"
    repo.mkdir()
    _git(repo, "init", "-q")
    (repo / "f").write_text("a\n", encoding="utf-8")
    _git(repo, "add", "f")
    _git(repo, "commit", "-q", "-m", f"names {ALIAS}")
    home = _home(tmp_path, f"Host {ALIAS}\n")
    proc = _run(repo, home)
    assert proc.returncode == 0
    assert "nothing scanned" in proc.stdout


def test_a_placeholder_author_is_refused(tmp_path: Path) -> None:
    """The commit-range leg refuses a commit authored by a placeholder
    identity (a single-label domain), the same rule ``make train`` applies.
    The address is not printed; the line names the commit and the role."""
    repo = _branch(tmp_path, "a clean message")
    (repo / "f").write_text("c\n", encoding="utf-8")
    subprocess.run(
        [
            "git",
            "-c",
            "user.email=t@t",
            "-c",
            "user.name=t",
            "commit",
            "-q",
            "-a",
            "-m",
            "a second clean message",
        ],
        cwd=repo,
        check=True,
    )
    done = _run(repo, _home(tmp_path, ""))
    assert done.returncode == 1, done.stdout + done.stderr
    assert "placeholder identity" in done.stdout
    assert "t@t" not in done.stdout


def test_a_dotted_identity_passes_the_range_leg(tmp_path: Path) -> None:
    """The negative control: the same range with a dotted identity is clean."""
    repo = _branch(tmp_path, "a clean message")
    done = _run(repo, _home(tmp_path, ""))
    assert done.returncode == 0, done.stdout + done.stderr
