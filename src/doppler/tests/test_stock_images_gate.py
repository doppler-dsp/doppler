"""The stock-image gate, exercised over seeded trees.

CI pulled stock images (debian, ubuntu, python, almalinux, fedora, nats) from
Docker Hub by bare name, anonymously, and with several PRs in flight its 429
rate limit failed the Docker, glibc and package legs of unrelated PRs
(doppler#1950). `scripts/check_stock_images.py` refuses a stock image named
any way but through the Makefile's STOCK_REGISTRY. Each case seeds a tree
and points `--root` at it; the last runs the real make target on the tree.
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
SCRIPT = REPO / "scripts" / "check_stock_images.py"
DIGEST = "sha256:" + "9" * 64


def _run(tmp_path: Path, files: dict[str, str], *args: str):
    for rel, text in files.items():
        f = tmp_path / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text, encoding="utf-8")
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(tmp_path), *args],
        capture_output=True,
        text=True,
    )


# ── refused: a stock image by its Docker Hub name ────────────────────────────


@pytest.mark.parametrize(
    ("rel", "text", "said"),
    [
        ("Dockerfile", "FROM debian:bookworm\n", "FROM debian:bookworm"),
        (
            "deploy/Dockerfile.x",
            "FROM docker.io/library/debian:bookworm AS b\n",
            "docker.io/library/debian",
        ),
        # The BuildKit frontend is a Docker Hub pull too.
        (
            "ci.Dockerfile",
            "# syntax=docker/dockerfile:1\nARG STOCK_REGISTRY\n"
            "FROM ${STOCK_REGISTRY}/debian:bookworm\n",
            "syntax=docker/dockerfile:1",
        ),
        # What `FROM ${BASE}` pulls is BASE's default.
        (
            "Dockerfile",
            "ARG BASE=ubuntu:24.04\nFROM ${BASE}\n",
            "FROM ubuntu:24.04",
        ),
        ("Dockerfile", "FROM x.io/a:b\nCOPY --from=nats:2.10 /n /n\n", "nats"),
        ("scripts/a.sh", "docker run --rm debian:stable true\n", "debian"),
        (
            "scripts/a.sh",
            'image=nats:2.10\ndocker run -d --name n "$image" -js\n',
            "nats:2.10",
        ),
        # The package-smoke shape: a loop over a make list of distros.
        (
            "Makefile",
            "DISTROS ?= almalinux:8 fedora:latest\n"
            "RUN = for d in $(DISTROS); do \\\n"
            '\t    net=; docker run --rm $$net -v "$(CURDIR)":/w $$d \\\n'
            "\t        true; done\n",
            "fedora:latest",
        ),
        (
            "Makefile",
            "IMG = ubuntu:24.04\nx:\n\tdocker run --rm $(IMG) true\n",
            "ubuntu:24.04",
        ),
        (
            ".github/workflows/w.yml",
            "jobs:\n  a:\n    steps:\n      - run: docker pull alpine:3\n",
            "alpine:3",
        ),
        (
            ".github/workflows/w.yml",
            "jobs:\n  a:\n    steps:\n      - uses: docker://alpine:3\n",
            "docker://alpine:3",
        ),
    ],
)
def test_a_docker_hub_stock_image_is_named(
    tmp_path: Path, rel: str, text: str, said: str
) -> None:
    r = _run(tmp_path, {rel: text})
    assert r.returncode == 1, r.stdout
    assert f"{rel}:" in r.stdout
    assert said in r.stdout


# ── fine: through the registry, another registry, our own, or a stage ───────


@pytest.mark.parametrize(
    ("rel", "text"),
    [
        (
            "Dockerfile",
            "ARG STOCK_REGISTRY\nFROM ${STOCK_REGISTRY}/debian:bookworm AS b\n"
            "FROM b\nCOPY --from=b /x /x\nCOPY --from=0 /y /y\n",
        ),
        (
            "Dockerfile",
            "ARG STOCK_REGISTRY\nARG BASE=${STOCK_REGISTRY}/ubuntu:24.04\n"
            "FROM ${BASE}\n",
        ),
        ("Dockerfile", f"FROM ghcr.io/x/ci@{DIGEST}\n"),
        ("Dockerfile", "FROM quay.io/pypa/manylinux_2_28_x86_64\n"),
        # The repo's own image, named for DOCKER_IMAGE (--own-prefix).
        ("Dockerfile", "ARG G=doppler-glibc228:dev\nFROM ${G}\n"),
        # No default: the build-arg is the caller's to pass.
        ("Dockerfile", "ARG BASE\nFROM ${BASE}\n"),
        (
            "scripts/a.sh",
            'image="${STOCK_REGISTRY:?use make}/nats:2.10"\n'
            'bash scripts/stock-pull.sh "$image"\n'
            'docker run -d --pull=never "$image" -js\n',
        ),
        (
            "Makefile",
            "STOCK_REGISTRY ?= public.ecr.aws/docker/library\n"
            "DISTROS ?= $(STOCK_REGISTRY)/fedora:latest $(CI_IMAGE_2404)\n"
            "RUN = for d in $(DISTROS); do $(STOCK_PULL) $$d; "
            "docker run --rm --pull=never $$d true; done\n"
            "OWN = $(DOCKER_IMAGE)-pkg:local\nDOCKER_IMAGE ?= doppler\n"
            "x:\n\tdocker run --rm $(call CHECKOUT,b) $(OWN) make\n",
        ),
        # An argument nothing here resolves is opaque, not a finding.
        ("scripts/a.sh", 'docker run --rm "${1}" cat /etc/os-release\n'),
        ("scripts/a.sh", "# docker run --rm debian:stable -- a comment\n"),
    ],
)
def test_a_registry_own_or_stage_reference_passes(
    tmp_path: Path, rel: str, text: str
) -> None:
    # A baseline reference, so a case that holds none (an opaque argument, a
    # comment) is judged on its own shape, not refused as an empty scan.
    base = {"base/Dockerfile": f"FROM ghcr.io/x/ci@{DIGEST}\n"}
    r = _run(tmp_path, {**base, rel: text})
    assert r.returncode == 0, r.stdout


# ── refused: a stock pull that bypasses scripts/stock-pull.sh (#1979) ───────
#
# ECR Public rate-limits anonymous pulls per IP, and the helper is the one
# place that retries it. Each case is one rule's seeded violation.

_MK = "STOCK_REGISTRY ?= public.ecr.aws/docker/library\n"
_BUILD = (
    "\tdocker build -f d/Dockerfile "
    "--build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) .\n"
)
_BUILDX = (
    "jobs:\n  b:\n    steps:\n"
    "      - uses: docker/setup-buildx-action@v4\n"
    "      - uses: docker/build-push-action@v7\n"
    "        with:\n          file: d/Dockerfile\n          target: sdk\n"
)


@pytest.mark.parametrize(
    ("files", "said"),
    [
        (  # a run that would pull on its own, unretried
            {
                "scripts/a.sh": "docker run --rm "
                "${STOCK_REGISTRY}/debian:stable\n"
            },
            "pulls the stock image itself",
        ),
        (  # the same, through a make loop
            {
                "Makefile": _MK + "D ?= $(STOCK_REGISTRY)/fedora:latest\n"
                "x:\n\tfor d in $(D); do docker run --rm $$d true; done\n"
            },
            "pulls the stock image itself",
        ),
        (  # a pull anywhere but the helper
            {"scripts/a.sh": "docker pull ${STOCK_REGISTRY}/nats:2.10\n"},
            "a stock pull outside scripts/stock-pull.sh",
        ),
        (  # a build with stock FROMs and no pre-pull
            {"Makefile": _MK + "x:\n" + _BUILD},
            "no pre-pull",
        ),
        (  # a pre-pull in ANOTHER recipe does not cover this one
            {
                "Makefile": _MK
                + "a:\n\t$(STOCK_PULL) --dockerfile d/Dockerfile\n"
                "b:\n" + _BUILD
            },
            "no pre-pull",
        ),
        (  # a pre-pull of a different Dockerfile does not either
            {
                "Makefile": _MK
                + "x:\n\t$(STOCK_PULL) --dockerfile e/Dockerfile\n"
                + _BUILD
            },
            "no pre-pull",
        ),
        (  # a container-driver build nobody listed
            {".github/workflows/r.yml": _BUILDX},
            "container-driver build of d/Dockerfile:sdk",
        ),
        (  # a listed site that is gone: the list only shrinks
            {
                "scripts/.stock-pull-exempt": ".github/workflows/r.yml "
                "d/Dockerfile:sdk gone\n"
            },
            "names no container-driver build any more",
        ),
        (  # a FROM with a fallback: the pre-pull reads only the whole form,
            # so this one would be BuildKit's to pull, unretried
            {
                "d/Dockerfile": "ARG STOCK_REGISTRY\nFROM ${STOCK_REGISTRY:-"
                "public.ecr.aws/docker/library}/debian:stable\n"
            },
            "names STOCK_REGISTRY with a fallback",
        ),
        (  # a stock FROM through another variable: opaque to the gate and
            # to the pre-pull alike, so BuildKit would pull it unretried
            {
                "d/Dockerfile": "ARG STOCK_REGISTRY\n"
                "ARG MIRROR=${STOCK_REGISTRY}\nFROM ${MIRROR}/debian:12\n"
            },
            "FROM ${MIRROR}/debian:12 -- names its image through a variable",
        ),
        (  # ... or an ARG whose default is another ARG
            {"d/Dockerfile": "ARG B=${BUILD_BASE}\nFROM ${B}\n"},
            "FROM ${BUILD_BASE} -- names its image through a variable",
        ),
        (  # a stock image handed in as another build-arg: the pre-pull
            # reads the ARG's default, not the override
            {
                "Makefile": _MK
                + "x:\n\t$(STOCK_PULL) --dockerfile d/Dockerfile\n"
                "\tdocker build -f d/Dockerfile "
                "--build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) "
                "--build-arg BASE=$(STOCK_REGISTRY)/debian:stable .\n"
            },
            "--build-arg BASE=$(STOCK_REGISTRY)/debian:stable",
        ),
        (  # STOCK_REGISTRY reaches the build through a make variable
            {
                "Makefile": _MK
                + "STOCK_ARGS = --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY)\n"
                "x:\n\tdocker build $(STOCK_ARGS) -f d/Dockerfile .\n"
            },
            "no pre-pull",
        ),
        (  # `docker run` reaches the recipe through a make variable
            {
                "Makefile": _MK + "CI_RUN = docker run --rm\n"
                "x:\n\t$(CI_RUN) $(STOCK_REGISTRY)/debian:stable true\n"
            },
            "pulls the stock image itself",
        ),
        (  # the SECOND docker command on a line
            {
                "scripts/a.sh": "docker run --rm --pull=never "
                "${STOCK_REGISTRY}/a:1 true && docker run --rm "
                "${STOCK_REGISTRY}/b:1 true\n"
            },
            "${STOCK_REGISTRY}/b:1 -- pulls the stock image itself",
        ),
        (  # ... and in a continued make macro, one logical line
            {
                "Makefile": _MK + "RUN = docker run --rm --pull=never "
                "$(STOCK_REGISTRY)/a:1 true; \\\n"
                "\tdocker run --rm $(STOCK_REGISTRY)/b:1 true\n"
            },
            "$(STOCK_REGISTRY)/b:1 -- pulls the stock image itself",
        ),
        (  # --pull=never AFTER the image is the container's argument
            {
                "scripts/a.sh": "docker run --rm ${STOCK_REGISTRY}/a:1 "
                "cmd --pull=never\n"
            },
            "pulls the stock image itself",
        ),
    ],
)
def test_a_stock_pull_that_bypasses_the_helper_is_named(
    tmp_path: Path, files: dict[str, str], said: str
) -> None:
    base = {"base/Dockerfile": f"FROM ghcr.io/x/ci@{DIGEST}\n"}
    r = _run(tmp_path, {**base, **files})
    assert r.returncode == 1, r.stdout
    assert said in r.stdout, r.stdout


@pytest.mark.parametrize(
    "files",
    [
        {
            "Makefile": _MK
            + "x:\n\t$(STOCK_PULL) --dockerfile d/Dockerfile\n"
            + _BUILD
        },
        {
            "scripts/a.sh": 'bash scripts/stock-pull.sh "$i"\n'
            "docker run --rm --pull never ${STOCK_REGISTRY}/nats:2.10\n"
        },
        # An ARG with no default: the build-arg names the image, and the
        # build-arg rule judges that (docker/ci.Dockerfile's FROM ${BASE}).
        {"d/Dockerfile": "ARG BASE\nFROM ${BASE}\n"},
        # `:?` is the variable whole: it fails when unset, never falls back.
        {
            "scripts/a.sh": "docker run --rm --pull=never "
            "${STOCK_REGISTRY:?run it through make}/nats:2.10\n"
        },
        # The helper is the one place a stock image is pulled.
        {"scripts/stock-pull.sh": "docker pull ${STOCK_REGISTRY}/nats:2.10\n"},
        {
            ".github/workflows/r.yml": _BUILDX,
            "scripts/.stock-pull-exempt": "# why\n.github/workflows/r.yml "
            "d/Dockerfile:sdk listed until #1982\n",
        },
    ],
)
def test_a_stock_pull_through_the_helper_passes(
    tmp_path: Path, files: dict[str, str]
) -> None:
    base = {"base/Dockerfile": f"FROM ghcr.io/x/ci@{DIGEST}\n"}
    r = _run(tmp_path, {**base, **files})
    assert r.returncode == 0, r.stdout


def test_stock_froms_lists_what_a_build_pulls(tmp_path: Path) -> None:
    """What `stock-pull.sh --dockerfile` pre-pulls: each stock FROM once,
    an ARG default resolved, a stage and another registry left out."""
    df = tmp_path / "Dockerfile"
    df.write_text(
        "ARG STOCK_REGISTRY\nARG BASE=${STOCK_REGISTRY}/ubuntu:24.04\n"
        "FROM ${BASE} AS a\nFROM ${STOCK_REGISTRY}/ubuntu:24.04 AS b\n"
        "FROM ${STOCK_REGISTRY}/debian:bookworm-slim\nFROM a\n"
        "FROM ${STOCK_REGISTRY:?unset}/alpine:3\n"
        f"FROM ghcr.io/x/ci@{DIGEST}\n",
        encoding="utf-8",
    )
    r = subprocess.run(
        [
            sys.executable,
            str(SCRIPT),
            "--stock-froms",
            str(df),
            "--registry",
            "r.io/lib",
        ],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stderr
    assert r.stdout.split() == [
        "r.io/lib/ubuntu:24.04",
        "r.io/lib/debian:bookworm-slim",
        "r.io/lib/alpine:3",
    ]


def _git(root: Path, *args: str) -> None:
    subprocess.run(
        ["git", "-c", "user.email=t@t", "-c", "user.name=t", *args],
        cwd=root,
        check=True,
        capture_output=True,
        text=True,
    )


def _exempt_repo(root: Path) -> None:
    """A checkout whose main lists one container-driver build."""
    files = {
        "base/Dockerfile": f"FROM ghcr.io/x/ci@{DIGEST}\n",
        ".github/workflows/r.yml": _BUILDX,
        "scripts/.stock-pull-exempt": ".github/workflows/r.yml "
        "d/Dockerfile:sdk listed\n",
    }
    for rel, text in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_text(text, encoding="utf-8")
    _git(root, "init", "-q", "-b", "main")
    _git(root, "add", "-A")
    _git(root, "commit", "-q", "-m", "base")


def test_an_exemption_the_base_did_not_have_is_refused(
    tmp_path: Path,
) -> None:
    """The list only SHRINKS: a new container-driver build that arrives with
    its own exemption is refused, read against the merge base (#1982)."""
    _exempt_repo(tmp_path)
    assert _run(tmp_path, {}, "--base", "main").returncode == 0
    _git(tmp_path, "checkout", "-q", "-b", "feature")
    # The gate reads tracked files, so the new build is staged, not left
    # untracked where it would not be seen at all.
    (tmp_path / ".github/workflows/r2.yml").write_text(
        _BUILDX.replace("d/Dockerfile", "e/Dockerfile"), encoding="utf-8"
    )
    with (tmp_path / "scripts/.stock-pull-exempt").open(
        "a", encoding="utf-8"
    ) as f:
        f.write(".github/workflows/r2.yml e/Dockerfile:sdk new\n")
    _git(tmp_path, "add", "-A")
    r = _run(tmp_path, {}, "--base", "main")
    assert r.returncode == 1, r.stdout
    added = "'.github/workflows/r2.yml e/Dockerfile:sdk' is not in the list"
    assert added in r.stdout
    assert "r.yml d/Dockerfile:sdk' is not" not in r.stdout


@pytest.mark.parametrize(
    ("helper_at_base", "refused"),
    [
        # The helper was there and the list was not: the list held nothing,
        # so its entry is ADDED. A list moved or deleted on the way to the
        # base must not switch the ratchet off (_gitbase.added_since_base).
        (True, True),
        # Neither was there: this is the change that brings the gate, and
        # it brings its first list (#1979).
        (False, False),
    ],
)
def test_a_list_missing_at_the_base_is_empty_unless_the_gate_is_too(
    tmp_path: Path, helper_at_base: bool, refused: bool
) -> None:
    base = {
        "base/Dockerfile": f"FROM ghcr.io/x/ci@{DIGEST}\n",
        ".github/workflows/r.yml": _BUILDX,
    }
    if helper_at_base:
        base["scripts/stock-pull.sh"] = "# the helper\n"
    for rel, text in base.items():
        (tmp_path / rel).parent.mkdir(parents=True, exist_ok=True)
        (tmp_path / rel).write_text(text, encoding="utf-8")
    _git(tmp_path, "init", "-q", "-b", "main")
    _git(tmp_path, "add", "-A")
    _git(tmp_path, "commit", "-q", "-m", "base")
    _git(tmp_path, "checkout", "-q", "-b", "feature")
    branch = {
        "scripts/stock-pull.sh": "# the helper\n",
        "scripts/.stock-pull-exempt": ".github/workflows/r.yml "
        "d/Dockerfile:sdk listed\n",
    }
    for rel, text in branch.items():
        (tmp_path / rel).parent.mkdir(parents=True, exist_ok=True)
        (tmp_path / rel).write_text(text, encoding="utf-8")
    _git(tmp_path, "add", "-A")
    r = _run(tmp_path, {}, "--base", "main")
    assert (r.returncode == 1) == refused, r.stdout
    assert ("is not in the list at the merge base" in r.stdout) == refused


def test_a_base_that_will_not_resolve_has_not_passed(tmp_path: Path) -> None:
    """A ratchet that cannot read its baseline fails closed."""
    _exempt_repo(tmp_path)
    r = _run(tmp_path, {}, "--base", "no-such-ref")
    assert r.returncode == 1, r.stdout
    assert "cannot resolve no-such-ref" in r.stdout


def test_a_vendored_file_is_listed_not_failed(tmp_path: Path) -> None:
    """standard.mk's VENDORED_FILES are canonical's to fix."""
    files = {
        "docker/ci.Dockerfile": "# syntax=docker/dockerfile:1\nFROM a.io/b\n",
    }
    r = _run(tmp_path, files, "--vendored", "docker/ci.Dockerfile x.mk")
    assert r.returncode == 0, r.stdout
    assert "[vendored] docker/ci.Dockerfile:1" in r.stdout


def test_a_scan_that_finds_no_image_has_not_passed(tmp_path: Path) -> None:
    r = _run(tmp_path, {"scripts/a.sh": "echo hello\n"})
    assert r.returncode == 1, r.stdout
    assert "nothing checked" in r.stdout


def test_the_live_tree_passes_through_make() -> None:
    """The real target, so the vendored list is the Makefile's own.

    ``STOCK_IMAGES_BASE=HEAD`` neuters only the exemption ratchet, whose
    execution home is ``make lint-stock-images`` at its default
    ``origin/main`` in the pre-commit job (fetch-depth 0). This test runs in
    the Python job, whose shallow checkout has no origin/main: left at the
    default it would test the fetch depth, not the tree.
    """
    r = subprocess.run(
        [
            "make",
            "-s",
            "-C",
            str(REPO),
            "lint-stock-images",
            "STOCK_IMAGES_BASE=HEAD",
        ],
        capture_output=True,
        text=True,
    )
    assert r.returncode == 0, r.stdout + r.stderr
    assert "check_stock_images: OK" in r.stdout


# ── a container-driver build handed a probed registry is covered (#2572) ─────
#
# release.yml's image builds pull inside BuildKit's own container, where no
# pre-pull reaches. A step before them runs the helper's `--registry-for`
# probe (`make stock-registry`), and each build takes the registry it
# needed. Such a build needs no exemption; one wired any other way still
# does.

_PROBE_MK = (
    _MK + "STOCK_REGISTRY_FILES ?= d/Dockerfile\n"
    "stock-registry:\n\t$(STOCK_PULL) --registry-for $(STOCK_REGISTRY_FILES)\n"
)
_PROBE_STEP = (
    "      - name: Pick the registry\n        id: registry\n"
    '        run: STOCK_REGISTRY_OUT="$GITHUB_OUTPUT" make -s stock-registry\n'
)
_PROBED_ARG = "STOCK_REGISTRY=${{ steps.registry.outputs.stock_registry }}"


def _probed_buildx(probe: str = _PROBE_STEP, arg: str = _PROBED_ARG) -> str:
    return (
        "jobs:\n  b:\n    steps:\n"
        "      - uses: docker/setup-buildx-action@v4\n"
        + probe
        + "      - uses: docker/build-push-action@v7\n"
        "        with:\n          file: d/Dockerfile\n          target: sdk\n"
        "          build-args: |\n            " + arg + "\n"
    )


def test_a_build_from_the_probed_registry_needs_no_exemption(
    tmp_path: Path,
) -> None:
    r = _run(
        tmp_path,
        {"Makefile": _PROBE_MK, ".github/workflows/r.yml": _probed_buildx()},
    )
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize(
    ("makefile", "workflow"),
    [
        # the build-arg is the fixed registry, not the probe's answer
        (
            _PROBE_MK,
            _probed_buildx(
                arg="STOCK_REGISTRY=${{ needs.v.outputs.stock_registry }}"
            ),
        ),
        # the step it names does not probe
        (
            _PROBE_MK,
            _probed_buildx(
                probe="      - id: registry\n        run: echo hi\n"
            ),
        ),
        # the probe does not pull this build's Dockerfile
        (
            _PROBE_MK.replace("d/Dockerfile", "e/Dockerfile"),
            _probed_buildx(),
        ),
        # the probe comes AFTER the build
        (
            _PROBE_MK,
            _probed_buildx(probe="") + _PROBE_STEP,
        ),
    ],
    ids=["fixed-registry", "not-a-probe", "other-dockerfile", "probe-after"],
)
def test_a_build_not_wired_to_the_probe_is_refused(
    tmp_path: Path, makefile: str, workflow: str
) -> None:
    r = _run(
        tmp_path, {"Makefile": makefile, ".github/workflows/r.yml": workflow}
    )
    assert r.returncode == 1, r.stdout
    assert "buildx container-driver build of d/Dockerfile" in r.stdout


# ── covered: a CI-image rebuild from canonical's base probe (#1982) ──────────
#
# The CI-image build is `docker buildx build --build-arg BASE=...` on the
# container driver. Canonical's `make ci-image-base` probes the pinned base's
# manifest through CI_IMAGE_BASE_REGISTRY, retried, falling back to
# CI_IMAGE_BASE_MIRROR, and prints where to pull it from. A build fed that
# answer needs no exemption, while the Makefile points the probe at this
# repo's registry and mirror and every FROM comes through it.

_BASE_MK = (
    _MK + "STOCK_MIRROR ?= mirror.gcr.io/library\n"
    "CI_IMAGE_BASE_REGISTRY = $(STOCK_REGISTRY)\n"
    "CI_IMAGE_BASE_MIRROR = $(STOCK_MIRROR)\n"
)
_BASE_DOCKERFILE = "ARG BASE\nFROM ${BASE}\nRUN true\n"
_BASE_PROBE_LINE = (
    '          base_ref=$(make -s ci-image-base REF="$(eval echo x)")\n'
)


def _base_buildx(
    probe: str = _BASE_PROBE_LINE,
    arg: str = '"$base_ref"',
    file: str = "docker/ci.Dockerfile",
) -> str:
    return (
        "jobs:\n  b:\n    steps:\n"
        "      - uses: docker/setup-buildx-action@v4\n"
        "      - name: Build\n        run: |\n"
        + probe
        + f"          docker buildx build --load -f {file} \\\n"
        f"            --build-arg BASE={arg} -t img .\n"
    )


def _base_files(**over: str) -> dict[str, str]:
    files = {
        "Makefile": _BASE_MK,
        "docker/ci.Dockerfile": _BASE_DOCKERFILE,
        ".github/workflows/ci-image.yml": _base_buildx(),
    }
    files.update(over)
    return files


def test_a_base_from_the_probe_needs_no_exemption(tmp_path: Path) -> None:
    r = _run(tmp_path, _base_files())
    assert r.returncode == 0, r.stdout + r.stderr


@pytest.mark.parametrize(
    "over",
    [
        # unset, the probe asks no registry and names Docker Hub
        {"Makefile": _MK + "STOCK_MIRROR ?= mirror.gcr.io/library\n"},
        # a registry other than this repo's
        {
            "Makefile": _BASE_MK.replace(
                "CI_IMAGE_BASE_REGISTRY = $(STOCK_REGISTRY)",
                "CI_IMAGE_BASE_REGISTRY = quay.io/x",
            )
        },
        # no mirror to fall back to
        {
            "Makefile": _BASE_MK.replace(
                "CI_IMAGE_BASE_MIRROR = $(STOCK_MIRROR)",
                "CI_IMAGE_BASE_MIRROR =",
            )
        },
        # BASE is not the probe's answer
        {".github/workflows/ci-image.yml": _base_buildx(arg='"$other"')},
        # nothing probed at all
        {".github/workflows/ci-image.yml": _base_buildx(probe="")},
        # a second FROM the probe never saw
        {"docker/ci.Dockerfile": _BASE_DOCKERFILE + "FROM ${OTHER}\n"},
        # a frontend BuildKit fetches before the build
        {
            "docker/ci.Dockerfile": "# syntax=docker/dockerfile:1\n"
            + _BASE_DOCKERFILE
        },
        # an image copied in from elsewhere
        {
            "docker/ci.Dockerfile": _BASE_DOCKERFILE
            + "COPY --from=busybox:1 /bin/sh /x\n"
        },
    ],
    ids=[
        "registry-unset",
        "other-registry",
        "no-mirror",
        "arg-not-probed",
        "no-probe",
        "second-from",
        "syntax-directive",
        "copy-from-image",
    ],
)
def test_a_base_not_wholly_from_the_probe_is_refused(
    tmp_path: Path, over: dict[str, str]
) -> None:
    r = _run(tmp_path, _base_files(**over))
    assert r.returncode == 1, r.stdout
    assert "buildx container-driver build of docker/ci.Dockerfile" in r.stdout


# ci-image.yml names the Dockerfile by a variable, one per base (#2803), so
# every Dockerfile it could pick has to come through the probe.
_CI_IMAGE = ".github/workflows/ci-image.yml"


def _var_workflow(
    value: str = "${{ matrix.dockerfile }}", arg: str = '"$base_ref"'
) -> str:
    """The build with its Dockerfile in ``$DOCKERFILE``, set to ``value``."""
    return _base_buildx(arg=arg, file='"$DOCKERFILE"').replace(
        "        run: |\n",
        f"        env:\n          DOCKERFILE: {value}\n        run: |\n",
    )


def test_a_dockerfile_named_by_a_variable_is_covered_when_all_are(
    tmp_path: Path,
) -> None:
    files = _base_files(**{_CI_IMAGE: _var_workflow()})
    files["docker/dnf.Dockerfile"] = _BASE_DOCKERFILE
    r = _run(tmp_path, files)
    assert r.returncode == 0, r.stdout + r.stderr


_ELSEWHERE = "ARG STOCK_REGISTRY\nFROM ${STOCK_REGISTRY}/debian:12\n"


@pytest.mark.parametrize(
    "over",
    [
        {"docker/dnf.Dockerfile": _BASE_DOCKERFILE + "FROM ${OTHER}\n"},
        {_CI_IMAGE: _var_workflow(arg='"$other"')},
        # a file outside docker/, which nothing judged
        {
            _CI_IMAGE: _var_workflow("tests/install/x.Dockerfile"),
            "tests/install/x.Dockerfile": _ELSEWHERE,
        },
        # the same, set in the script after the matrix's value
        {
            _CI_IMAGE: _var_workflow().replace(
                "        run: |\n",
                "        run: |\n          DOCKERFILE=x.Dockerfile\n",
            ),
            "x.Dockerfile": _ELSEWHERE,
        },
        # a matrix typed into the workflow, not the image tool's
        {
            _CI_IMAGE: _var_workflow().replace(
                "    steps:\n",
                "    strategy:\n      matrix:\n"
                "        dockerfile: [x.Dockerfile]\n    steps:\n",
            ),
            "x.Dockerfile": _ELSEWHERE,
        },
        # set nowhere this can read
        {_CI_IMAGE: _base_buildx(file='"$DOCKERFILE"')},
    ],
    ids=[
        "one-is-not",
        "arg-not-probed",
        "outside-docker",
        "reassigned",
        "typed-matrix",
        "never-set",
    ],
)
def test_a_dockerfile_named_by_a_variable_is_refused(
    tmp_path: Path, over: dict[str, str]
) -> None:
    r = _run(tmp_path, _base_files(**{_CI_IMAGE: _var_workflow(), **over}))
    assert r.returncode == 1, r.stdout
    assert "buildx container-driver build of $DOCKERFILE" in r.stdout


def test_a_variable_with_no_dockerfile_to_judge_is_refused(
    tmp_path: Path,
) -> None:
    files = _base_files(**{_CI_IMAGE: _var_workflow()})
    del files["docker/ci.Dockerfile"]
    r = _run(tmp_path, files)
    assert r.returncode == 1, r.stdout
    assert "buildx container-driver build of $DOCKERFILE" in r.stdout
