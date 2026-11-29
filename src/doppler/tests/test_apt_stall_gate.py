"""The apt stall gate, over seeded Dockerfiles, a Makefile and workflows.

`scripts/check_apt_stall.py` exists because a `docker build` never reads the
host's apt.conf, where `make apt-stall-config` puts the retry and timeout
options: every apt-get inside a Dockerfile ran with apt's defaults. On
train #3434's Docker job, archive.ubuntu.com timed out, security.ubuntu.com
failed after it, and `apt-get update` exited 0 with a `W:` line.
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
    "-o Acquire::Retries=8 -o Acquire::Retries::Delay::Maximum=30 "
    "-o APT::Update::Error-Mode=any"
)
CONF = (
    'Acquire::http::Timeout "30";\nAcquire::https::Timeout "30";\n'
    'Acquire::Retries "8";\nAcquire::Retries::Delay::Maximum "30";\n'
    'APT::Update::Error-Mode "any";\n'
)
FLOOR = "104"


def _git_add_all(root: Path) -> None:
    """The gate reads git's index, so a seeded tree is a tracked one."""
    if not (root / ".git").exists():
        subprocess.run(["git", "init", "-q", str(root)], check=True)
    subprocess.run(["git", "-C", str(root), "add", "-A"], check=True)


def _argv(
    root: Path, opts: str = OPTS, conf: str = CONF, floor: str = FLOOR
) -> list[str]:
    return [
        sys.executable,
        str(SCRIPT),
        "--opts",
        opts,
        "--conf",
        conf,
        "--floor",
        floor,
        "--root",
        str(root),
    ]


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
    scripts: dict[str, str] | None = None,
    opts: str = OPTS,
    conf: str = CONF,
    floor: str = FLOOR,
    bootstrap: str | None = None,
):
    if bootstrap is not None:
        (tmp_path / "bootstrap.toml").write_text(bootstrap, encoding="utf-8")
    for name, body in (scripts or {}).items():
        f = tmp_path / "tests" / "install" / name
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(body, encoding="utf-8")
    d = tmp_path / "deploy" / "docker"
    d.mkdir(parents=True)
    (d / "Dockerfile.x").write_text(dockerfile, encoding="utf-8")
    (tmp_path / "Makefile").write_text(makefile, encoding="utf-8")
    w = tmp_path / ".github" / "workflows"
    w.mkdir(parents=True)
    (w / "w.yml").write_text(workflow or "jobs: {}\n", encoding="utf-8")
    _git_add_all(tmp_path)
    return subprocess.run(
        _argv(tmp_path, opts, conf, floor),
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
        # docker/ci.Dockerfile's old literal: Retries 3 and no Error-Mode
        (
            "FROM x\nRUN apt-get -o Acquire::Retries=3 \\\n"
            "    -o Acquire::http::Timeout=30 \\\n"
            "    -o Acquire::https::Timeout=30 update\n",
            "APT::Update::Error-Mode=None (want any)",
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
    lit = f"FROM x\nRUN apt-get {OPTS} update\n"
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
    _git_add_all(tmp_path)
    r = subprocess.run(
        _argv(tmp_path),
        capture_output=True,
        text=True,
    )
    assert r.returncode == 1
    assert "nothing was checked" in r.stdout


# Rule 4: a container started with `docker run` never reads the host's
# apt.conf either (#3437 review: package-linux-smoke's stock distros).
SMOKE_OK = (
    "#!/bin/bash\nSRC=/w\n"
    '. "$SRC/tests/install/apt-stall.sh"\n'
    "apt-get update -q\n"
)
SMOKE_LATE = (
    "#!/bin/bash\napt-get update -q\n. /w/tests/install/apt-stall.sh\n"
)
LAUNCH = (
    "smoke:\n"
    "\tdocker run --rm -e APT_STALL_CONFIG -v $(CURDIR):/w x \\\n"
    "\t    bash tests/install/smoke.sh /w\n"
)
HOST = (
    "#!/bin/bash\n"
    'run() { "$CONTAINER" run --rm {E}"$@"; }\n'
    "if ! run -v /src:/w img bash /w/tests/install/smoke.sh; then\n"
    "  exit 1\nfi\n"
)


def test_a_container_launch_that_passes_the_stall_config_passes(
    tmp_path: Path,
) -> None:
    r = _run(tmp_path, makefile=LAUNCH, scripts={"smoke.sh": SMOKE_OK})
    assert r.returncode == 0, r.stdout
    assert "1 container launch(es)" in r.stdout


def test_a_container_launch_without_the_stall_config_is_named(
    tmp_path: Path,
) -> None:
    """The #3437 review's shape: package-linux-smoke's docker run."""
    mk = LAUNCH.replace("-e APT_STALL_CONFIG ", "")
    r = _run(tmp_path, makefile=mk, scripts={"smoke.sh": SMOKE_OK})
    assert r.returncode == 1, r.stdout
    assert "runs tests/install/smoke.sh" in r.stdout
    assert "passes no -e APT_STALL_CONFIG" in r.stdout


def test_a_script_whose_apt_runs_before_the_drop_in_is_named(
    tmp_path: Path,
) -> None:
    r = _run(tmp_path, makefile=LAUNCH, scripts={"smoke.sh": SMOKE_LATE})
    assert r.returncode == 1, r.stdout
    assert "before it sources tests/install/apt-stall.sh" in r.stdout


@pytest.mark.parametrize(("e", "ok"), [("-e APT_STALL_CONFIG ", 0), ("", 1)])
def test_a_wrapper_called_under_if_is_held_by_its_definition(
    tmp_path: Path, e: str, ok: int
) -> None:
    """docs-walk-host.sh's form: `if ! run ...; then`, run() wraps the call."""
    r = _run(
        tmp_path,
        makefile="",
        scripts={"smoke.sh": SMOKE_OK, "host.sh": HOST.replace("{E}", e)},
    )
    assert r.returncode == ok, r.stdout
    if ok:
        assert "tests/install/host.sh:3: runs tests/install/smoke.sh" in (
            r.stdout
        )


def test_a_launched_script_with_no_apt_is_not_held(tmp_path: Path) -> None:
    mk = LAUNCH.replace("-e APT_STALL_CONFIG ", "")
    r = _run(
        tmp_path, makefile=mk, scripts={"smoke.sh": "#!/bin/bash\necho hi\n"}
    )
    assert r.returncode == 0, r.stdout


# -- rule 5: the declaration --------------------------------------------------


@pytest.mark.parametrize(
    ("opts", "conf", "why"),
    [
        # Error-Mode dropped from both lists: update exits 0 on a failure
        (
            OPTS.replace(" -o APT::Update::Error-Mode=any", ""),
            CONF.replace('APT::Update::Error-Mode "any";\n', ""),
            "does not set APT::Update::Error-Mode=any",
        ),
        # the two lists drift: the host drop-in keeps apt's default
        (
            OPTS,
            CONF.replace('Retries "8"', 'Retries "3"'),
            "APT_STALL_CONFIG and APT_OPTS differ",
        ),
        # #3437's value, apt's own default: 1+2+4 = 7 s of backoff
        (
            OPTS.replace("Retries=8", "Retries=3"),
            CONF.replace('Retries "8"', 'Retries "3"'),
            "covers the 104 s floor at a 30 s cap is 8",
        ),
        # an inflated count is not derived either
        (
            OPTS.replace("Retries=8", "Retries=12"),
            CONF.replace('Retries "8"', 'Retries "12"'),
            "covers the 104 s floor at a 30 s cap is 8",
        ),
        # the cap is the declaration's, not apt's unstated default
        (
            OPTS.replace(" -o Acquire::Retries::Delay::Maximum=30", ""),
            CONF.replace('Acquire::Retries::Delay::Maximum "30";\n', ""),
            "names no Acquire::Retries::Delay::Maximum",
        ),
    ],
)
def test_a_declaration_that_does_not_cover_the_floor_is_named(
    tmp_path: Path, opts: str, conf: str, why: str
) -> None:
    lit = f"FROM x\nRUN apt-get {opts} update\n"
    r = _run(tmp_path, dockerfile=lit, makefile="", opts=opts, conf=conf)
    assert r.returncode == 1, r.stdout
    assert why in r.stdout


def test_the_count_follows_the_floor(tmp_path: Path) -> None:
    """A 7 s floor derives apt's own default of 3: 1+2+4."""
    opts = OPTS.replace("Retries=8", "Retries=3")
    conf = CONF.replace('Retries "8"', 'Retries "3"')
    lit = f"FROM x\nRUN apt-get {opts} update\n"
    r = _run(
        tmp_path, dockerfile=lit, makefile="", opts=opts, conf=conf, floor="7"
    )
    assert r.returncode == 0, r.stdout


# -- rule 6: bootstrap.toml's literal -----------------------------------------

BOOT = (
    '[clang-rt.apt]\ncmd = [\n    "sh", "-c",\n'
    "    \"o='{o}'; $s apt-get $o update -qq\",\n]\n"
)


def test_a_bootstrap_literal_equal_to_the_declaration_passes(
    tmp_path: Path,
) -> None:
    r = _run(tmp_path, bootstrap=BOOT.format(o=OPTS))
    assert r.returncode == 0, r.stdout


def test_a_stale_bootstrap_literal_is_named(tmp_path: Path) -> None:
    stale = (
        "-o Acquire::Retries=3 -o Acquire::http::Timeout=30 "
        "-o Acquire::https::Timeout=30"
    )
    r = _run(tmp_path, bootstrap=BOOT.format(o=stale))
    assert r.returncode == 1, r.stdout
    assert "bootstrap.toml:4: literal apt options differ" in r.stdout


# -- rule 7: an apt older than 2.3 runs its update in the bounded loop --------

OLD_BARE = (
    "FROM x/debian:buster-slim\nARG APT_OPTS\n"
    "RUN apt-get $APT_OPTS -o Acquire::Check-Valid-Until=false update\n"
)
GLIBC228 = REPO / "deploy" / "docker" / "Dockerfile.glibc228"


def test_an_old_apt_update_outside_the_loop_is_named(tmp_path: Path) -> None:
    r = _run(tmp_path, dockerfile=OLD_BARE)
    assert r.returncode == 1, r.stdout
    assert "runs an apt older than 2.3" in r.stdout


def test_the_glibc228_loop_passes(tmp_path: Path) -> None:
    """The real image's loop is the shape the rule accepts."""
    r = _run(tmp_path, dockerfile=GLIBC228.read_text(encoding="utf-8"))
    assert r.returncode == 0, r.stdout


@pytest.mark.parametrize(
    ("old", "new"),
    [
        # the W:/E: check dropped: a silent exit 0 passes again
        (
            "       && ! grep -q '^[WE]:' /tmp/apt-update.log; do",
            "       ; do",
        ),
        # the cap no longer read out of APT_OPTS
        (
            "sed -n 's/.*Acquire::Retries::Delay::Maximum=",
            "sed -n 's/.*Delay=",
        ),
        # no sleep: buster's own no-delay retry again
        ('        sleep "$d"; \\\n', ""),
    ],
)
def test_a_weakened_loop_is_named(tmp_path: Path, old: str, new: str) -> None:
    text = GLIBC228.read_text(encoding="utf-8")
    assert text.count(old) == 1, old
    r = _run(tmp_path, dockerfile=text.replace(old, new))
    assert r.returncode == 1, r.stdout
    assert "not in the bounded loop" in r.stdout


# -- the tree is git's, not the filesystem's ----------------------------------

STALE = "FROM x\nRUN apt-get update && apt-get install -y curl\n"


def test_an_untracked_stale_copy_is_ignored(tmp_path: Path) -> None:
    """A nested worktree's copy (.claude/worktrees/*) is not the tree."""
    r = _run(tmp_path)
    assert r.returncode == 0, r.stdout
    nested = tmp_path / ".claude" / "worktrees" / "w" / "deploy" / "docker"
    nested.mkdir(parents=True)
    (nested / "Dockerfile.glibc228").write_text(STALE, encoding="utf-8")
    r = subprocess.run(_argv(tmp_path), capture_output=True, text=True)
    assert r.returncode == 0, r.stdout


def test_a_tracked_stale_copy_is_caught(tmp_path: Path) -> None:
    """The same file, once git tracks it, is held like any other."""
    nested = tmp_path / "other" / "deploy" / "docker"
    nested.mkdir(parents=True)
    (nested / "Dockerfile.glibc228").write_text(STALE, encoding="utf-8")
    r = _run(tmp_path)
    assert r.returncode == 1, r.stdout
    assert "other/deploy/docker/Dockerfile.glibc228" in r.stdout


def test_a_shift_in_a_run_is_named(tmp_path: Path) -> None:
    """BuildKit reads `<<` in a RUN as a heredoc: the image never builds."""
    text = GLIBC228.read_text(encoding="utf-8").replace(
        "        d=$((d * 2)); \\\n", "        d=$((1 << k)); \\\n"
    )
    assert "1 << k" in text
    r = _run(tmp_path, dockerfile=text)
    assert r.returncode == 1, r.stdout
    assert "`<<` in a RUN" in r.stdout
