"""The apt stall gate, over seeded Dockerfiles, a Makefile and workflows.

`scripts/check_apt_stall.py` exists because a `docker build` never reads the
host's apt.conf, where `make apt-stall-config` puts the retry and timeout
options: every apt-get inside a Dockerfile ran with apt's defaults, and one
refused connection to security.ubuntu.com failed train #3434's Docker job.
Each case seeds a tree and points `--root` at it; each red case is one way
the fix can be undone.
"""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "scripts" / "check_apt_stall.py"
OPTS = (
    "-o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30 "
    "-o Acquire::Retries=3"
)
GOOD = (
    "FROM x\nARG APT_OPTS\n"
    "RUN apt-get $APT_OPTS update \\\n"
    " && apt-get $APT_OPTS install -y curl\n"
)
BUILD = (
    "build:\n"
    "\tdocker build -f deploy/docker/Dockerfile.x \\\n"
    '\t    --build-arg "APT_OPTS=$(APT_OPTS)" -t x .\n'
)


def _run(
    tmp_path: Path,
    dockerfile: str = GOOD,
    makefile: str = BUILD,
    workflow: str = "",
):
    d = tmp_path / "deploy" / "docker"
    d.mkdir(parents=True)
    (d / "Dockerfile.x").write_text(dockerfile, encoding="utf-8")
    (tmp_path / "Makefile").write_text(makefile, encoding="utf-8")
    w = tmp_path / ".github" / "workflows"
    w.mkdir(parents=True)
    (w / "w.yml").write_text(workflow or "jobs: {}\n", encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--opts", OPTS, "--root", str(tmp_path)],
        capture_output=True,
        text=True,
    )


def test_the_fixed_shape_passes(tmp_path: Path) -> None:
    r = _run(tmp_path)
    assert r.returncode == 0, r.stdout
    assert "every build passes it" in r.stdout


@pytest.mark.parametrize(
    ("dockerfile", "why"),
    [
        # the #3434 shape: apt with nothing at all
        (
            "FROM x\nRUN apt-get update && apt-get install -y curl\n",
            "no $APT_OPTS and no Acquire::Retries",
        ),
        # update fixed, install left bare on the same line
        (
            "FROM x\nARG APT_OPTS\n"
            "RUN apt-get $APT_OPTS update && apt-get install -y curl\n",
            "no $APT_OPTS and no Acquire::Retries",
        ),
        # another option, not the stall ones (Dockerfile.glibc228's shape)
        (
            "FROM x\nRUN apt-get -o Acquire::Check-Valid-Until=false update\n",
            "no $APT_OPTS and no Acquire::Retries",
        ),
        # literal options that drifted from the one declaration
        (
            "FROM x\nRUN apt-get -o Acquire::Retries=1 \\\n"
            "    -o Acquire::http::Timeout=30 \\\n"
            "    -o Acquire::https::Timeout=30 update\n",
            "literal options differ from APT_OPTS",
        ),
        # an expansion that is not APT_OPTS is not the subcommand
        (
            "FROM x\nRUN apt-get $FLAGS install -y curl\n",
            "no $APT_OPTS and no Acquire::Retries",
        ),
        # uses the options but never declares the build-arg
        ("FROM x\nRUN apt-get $APT_OPTS update\n", "declares no ARG APT_OPTS"),
    ],
)
def test_a_dockerfile_apt_without_the_stall_options_is_named(
    tmp_path: Path, dockerfile: str, why: str
) -> None:
    r = _run(tmp_path, dockerfile=dockerfile)
    assert r.returncode == 1, r.stdout
    assert "deploy/docker/Dockerfile.x" in r.stdout
    assert why in r.stdout


def test_literal_options_equal_to_the_declaration_pass(tmp_path: Path) -> None:
    """docker/ci.Dockerfile's form: a pinned-image source keeps literals."""
    lit = (
        "FROM x\nRUN apt-get -o Acquire::Retries=3 \\\n"
        "    -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30 \\\n"
        "    update\n"
    )
    r = _run(tmp_path, dockerfile=lit, makefile="")
    assert r.returncode == 0, r.stdout


def test_a_non_network_apt_get_is_not_held(tmp_path: Path) -> None:
    r = _run(tmp_path, dockerfile="FROM x\nRUN apt-get clean\n", makefile="")
    assert r.returncode == 0, r.stdout


def test_a_makefile_build_without_the_build_arg_is_named(
    tmp_path: Path,
) -> None:
    mk = (
        "X_DOCKERFILE := deploy/docker/Dockerfile.x\n"
        "build:\n\tdocker build -f $(X_DOCKERFILE) -t x .\n"
    )
    r = _run(tmp_path, makefile=mk)
    assert r.returncode == 1, r.stdout
    assert "docker build -f deploy/docker/Dockerfile.x passes no APT_OPTS" in (
        r.stdout
    )


def test_a_release_build_without_the_build_arg_is_named(
    tmp_path: Path,
) -> None:
    """The case a release would find too late: a build-push-action step."""
    wf = (
        "jobs:\n  publish:\n    steps:\n"
        "      - uses: docker/build-push-action@v7\n"
        "        with:\n"
        "          file: deploy/docker/Dockerfile.x\n"
        "          build-args: |\n"
        "            STOCK_REGISTRY=r\n"
    )
    r = _run(tmp_path, workflow=wf)
    assert r.returncode == 1, r.stdout
    assert "job publish: build-push-action of deploy/docker/Dockerfile.x" in (
        r.stdout
    )
    ok = wf + "            APT_OPTS=${{ steps.apt.outputs.apt_opts }}\n"
    fixed = tmp_path / "fixed"
    fixed.mkdir()
    assert _run(fixed, workflow=ok).returncode == 0


def test_no_dockerfiles_is_not_a_pass(tmp_path: Path) -> None:
    r = subprocess.run(
        [sys.executable, str(SCRIPT), "--opts", OPTS, "--root", str(tmp_path)],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 1
    assert "nothing was checked" in r.stdout
