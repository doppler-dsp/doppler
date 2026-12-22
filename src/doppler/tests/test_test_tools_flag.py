"""Only a configure a suite reads requires the tools its tests need (#3821).

``CMAKE_FLAGS`` carries ``-DDP_REQUIRE_TEST_TOOLS=ON``, so a make-driven
configure fails when the Python ``wfmgen_flag_matrix`` needs does not run,
instead of quietly registering fewer tests. A configure into a tree NO suite
reads must not inherit that: ``glibc-gate`` builds in a floor image with no
python3 at all, runs the examples and the symbol check and no ctest, and it
stopped at configure on PR 3873. So each such configure states
``DP_TEST_TOOLS_OFF``, and these tests make a new one state it too:

- a nested ``make`` that builds (``build``, ``pyext``, ``debug``,
  ``release``) into its own ``BUILD_DIR=`` and runs no suite passes
  ``DP_TEST_TOOLS_FLAG=`` on its command line;
- a ``$(CMAKE) -B <dir>`` configure that takes ``$(CMAKE_FLAGS)`` into a
  directory other than ``$(BUILD_DIR)`` adds ``$(DP_TEST_TOOLS_OFF)``.

A build into the default tree keeps the requirement: ``make test`` reads it.
"""

from __future__ import annotations

import re

import pytest

from doppler.tests._repo import repo_root

REPO = repo_root(__file__)
BUILDS = {"build", "pyext", "debug", "release"}
SUITES = {
    "test",
    "test-fast",
    "test-all",
    "test-python",
    "test-sweep",
    "coverage",
    "test-asan",
    "test-ubsan",
    "test-tsan",
}


def logical_lines(text: str) -> list[str]:
    """Makefile lines with their backslash continuations joined, comments
    dropped.

    >>> logical_lines("a \\\\\\n  b\\n# c\\n\\td")
    ['a b', '\\td']
    """
    out, cur = [], ""
    for raw in text.splitlines():
        if not cur and raw.lstrip().startswith("#"):
            continue
        if raw.endswith("\\"):
            cur += raw[:-1].rstrip() + " "
            continue
        out.append((cur + raw.lstrip()) if cur else raw)
        cur = ""
    return out


def nested_builds_without_a_stance(text: str) -> list[str]:
    """Nested makes that build a private tree, run no suite, and say
    nothing about test tools."""
    bad = []
    for line in logical_lines(text):
        for m in re.finditer(
            r"(?:^|[\s;&|(])(?:make|\$\(MAKE\))\s+([^;&|]*)", line
        ):
            words = m.group(1).split()
            goals = {
                w for w in words if not w.startswith("-") and "=" not in w
            }
            overrides = {w.split("=", 1)[0] for w in words if "=" in w}
            if (
                goals & BUILDS
                and "BUILD_DIR" in overrides
                and not goals & SUITES
                and "DP_TEST_TOOLS_FLAG" not in overrides
            ):
                bad.append(" ".join(line.split())[:120])
    return bad


def private_configures_without_off(text: str) -> list[str]:
    """``$(CMAKE) -B`` lines taking CMAKE_FLAGS into a tree that is not
    $(BUILD_DIR), without $(DP_TEST_TOOLS_OFF)."""
    bad = []
    for line in logical_lines(text):
        m = re.search(r"\$\(CMAKE\)\s+-B\s+(\S+)", line)
        if (
            m
            and "$(CMAKE_FLAGS)" in line
            and m.group(1) != "$(BUILD_DIR)"
            and "$(DP_TEST_TOOLS_OFF)" not in line
        ):
            bad.append(" ".join(line.split())[:120])
    return bad


@pytest.fixture(scope="module")
def makefiles() -> str:
    return "\n".join(
        (REPO / f).read_text(encoding="utf-8")
        for f in ("Makefile", "standard.mk")
    )


def test_every_private_build_states_whether_it_needs_test_tools(
    makefiles: str,
) -> None:
    """Sabotage: dropping DP_TEST_TOOLS_FLAG= from glibc-gate's inner make,
    or $(DP_TEST_TOOLS_OFF) from warnings-check, turns this red."""
    assert nested_builds_without_a_stance(makefiles) == []
    assert private_configures_without_off(makefiles) == []


def test_the_read_finds_the_two_it_exists_for(makefiles: str) -> None:
    """The negative control: both shapes are present and were read, so the
    empty results above are the tree's, not a blind read's."""
    stated = makefiles.replace("DP_TEST_TOOLS_FLAG=", "X=").replace(
        "$(DP_TEST_TOOLS_OFF)", ""
    )
    assert any(
        "glibc-check" in b for b in nested_builds_without_a_stance(stated)
    )
    assert any(
        "WARN_FLAGS" in b or "WARN_DIR" in b
        for b in private_configures_without_off(stated)
    )


@pytest.mark.parametrize(
    ("line", "flagged"),
    [
        ("\tmake build glibc-check BUILD_DIR=b2", True),
        (
            "\t$(MAKE) pyext BUILD_DIR=b2 "
            "DP_TEST_TOOLS_FLAG=$(DP_TEST_TOOLS_OFF)",
            False,
        ),
        ("\tmake build test BUILD_DIR=b2", False),
        ("\t$(MAKE) build BUILD_TARGET=x", False),
    ],
)
def test_the_nested_make_rule(line: str, flagged: bool) -> None:
    assert bool(nested_builds_without_a_stance(line)) is flagged
