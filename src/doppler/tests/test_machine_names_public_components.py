"""A candidate name the repository itself uses as a path is not a machine name.

``bench_report.machine_names`` drops a candidate that equals a path component
of a file tracked in the repository. The example project ``uno-q`` is the case
that forced the rule: an ssh alias with the same name as a public directory
would otherwise flag every file that names the example. The consequence is
stated in the docstring and tested here: a machine named after something in
the tree is not caught.

Each case builds a scratch repository and an ssh config in a temporary HOME,
and runs with a PATH that holds only git, so tailscale cannot add this
machine's own name to the set.
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
from typing import TYPE_CHECKING

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path
    from types import ModuleType

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "bench_report.py"

#: A generic alias, long enough to be a name (MIN_NAME_LEN is 5).
ALIAS = "probe-alias-node"


def _load() -> ModuleType:
    """bench_report as a module, so the test calls the real function."""
    if str(REPO / "scripts") not in sys.path:
        sys.path.insert(0, str(REPO / "scripts"))
    spec = importlib.util.spec_from_file_location("bench_report", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["bench_report"] = mod
    spec.loader.exec_module(mod)
    return mod


def _repo(tmp_path: Path, files: list[str]) -> Path:
    """A git repository whose index holds *files*, empty bodies."""
    repo = tmp_path / "repo"
    repo.mkdir()
    git = ["git", "-c", "user.email=t@t", "-c", "user.name=t"]
    subprocess.run([*git, "init", "-q"], cwd=repo, check=True)
    for rel in files:
        path = repo / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("x\n", encoding="utf-8")
    subprocess.run(["git", "add", "-A"], cwd=repo, check=True)
    subprocess.run(
        [*git, "commit", "-q", "-m", "fixture"], cwd=repo, check=True
    )
    return repo


def _home(tmp_path: Path) -> Path:
    """A temporary HOME whose ssh config carries ALIAS as a Host."""
    home = tmp_path / "home"
    (home / ".ssh").mkdir(parents=True)
    (home / ".ssh" / "config").write_text(
        f"Host {ALIAS}\n    HostName 10.0.0.9\n", encoding="utf-8"
    )
    return home


def _no_tailscale(tmp_path: Path) -> str:
    """A tailscale command that does not exist, so the source is absent.

    Injected rather than faked: a stand-in executable on PATH cannot run on
    Windows, and PATH is left alone so git still resolves.
    """
    return str(tmp_path / "no-tailscale")


def test_an_alias_that_is_a_tracked_directory_is_not_a_machine_name(
    tmp_path: Path,
) -> None:
    """The not-flagged case: the repository publishes ALIAS as a directory,
    so the same alias is public and is dropped from the set."""
    br = _load()
    repo = _repo(tmp_path, [f"{ALIAS}/readme.md"])
    names = br.machine_names(
        home=_home(tmp_path), repo=repo, tailscale_cmd=_no_tailscale(tmp_path)
    )
    assert ALIAS not in names


def test_the_same_alias_with_no_such_path_is_flagged(
    tmp_path: Path,
) -> None:
    """The flagged case: the identical ssh config, and no tracked path named
    ALIAS. The alias is in the set, so a file that names it is refused."""
    br = _load()
    repo = _repo(tmp_path, ["unrelated/readme.md"])
    names = br.machine_names(
        home=_home(tmp_path), repo=repo, tailscale_cmd=_no_tailscale(tmp_path)
    )
    assert ALIAS in names


def test_when_git_cannot_answer_nothing_is_dropped(
    tmp_path: Path,
) -> None:
    """Fail closed: a directory that is not a repository yields no path
    components, so every candidate stays. A failed lookup must not quietly
    remove a name from the gate."""
    br = _load()
    not_a_repo = tmp_path / "plain"
    not_a_repo.mkdir()
    names = br.machine_names(
        home=_home(tmp_path),
        repo=not_a_repo,
        tailscale_cmd=_no_tailscale(tmp_path),
    )
    assert ALIAS in names
