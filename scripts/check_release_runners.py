#!/usr/bin/env python3
"""Fail when release.yml names a floating runner, or one no PR has tried.

``ubuntu-latest`` and ``windows-latest`` are labels GitHub re-points when a
new image is promoted. The v0.84.0 release ran its x86_64 PyPI smoke on
``ubuntu-latest``, which had rolled from 24.04 (v0.83.0's run) to 26.04 eight
days earlier. ``actions/setup-python`` publishes no 3.9 build for 26.04, so
the py3.9 leg failed before anything was installed -- after the wheels had
been published, so ``make ship`` exited non-zero for a release that had
worked (#3188). A release is the one place an image roll must not be able to
reach: it cannot be re-run on the old image, and PyPI is immutable.

So release.yml pins every runner (``ubuntu-24.04``, ``windows-2025``,
``macos-15``), including matrix entries and ``${{ }}`` expressions that carry
a label. ``ci.yml``'s Windows builds and tests stay on ``-latest`` ON PURPOSE:
there a roll shows up on a pull request, which is the early warning this file
does not get.

One ci.yml job does not: ``wheel-smoke-windows`` builds and smokes a wheel on
the release's own Windows label, so a pull request, and not the release, finds
out that the label is gone or that its image cannot build. That holds only
while the two agree, so that job must run on every Windows label release.yml
names, and on no other. A label counts where a job runs on it: in
``runs-on``, or in the matrix key ``runs-on`` reads. A Windows label also
decides which wheel is built on it, so each needs its row in
``python_versions.RUNNER_PLATFORMS``.

``windows-11-arm`` is as pinned as that image gets. GitHub publishes no dated
label for it, so an image roll reaches a release as it reaches a pull
request, and the wheel smoke of the last pull request is the only warning.

Usage
-----
::

    python scripts/check_release_runners.py                  # the real two
    python scripts/check_release_runners.py RELEASE --ci CI  # named files
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

import yaml
from python_versions import RUNNER_PLATFORMS

ROOT = pathlib.Path(__file__).resolve().parent.parent
RELEASE = ROOT / ".github" / "workflows" / "release.yml"
CI = RELEASE.with_name("ci.yml")
SMOKE = "wheel-smoke-windows"
WINDOWS = re.compile(r"(?<![\w-])windows-[\w.-]+")
MATRIX = re.compile(r"\bmatrix\.([\w.-]+)")
FLOATING = re.compile(r"\b(?:ubuntu|windows|macos)-latest\b")


def _scalars(node, path=""):
    """Every string in a parsed workflow, with where it sits."""
    if isinstance(node, dict):
        for k, v in node.items():
            yield from _scalars(v, f"{path}/{k}")
    elif isinstance(node, list):
        for i, v in enumerate(node):
            yield from _scalars(v, f"{path}[{i}]")
    elif isinstance(node, str):
        yield path, node


def check(file: pathlib.Path) -> list[str]:
    doc = yaml.safe_load(file.read_text(encoding="utf-8"))
    out = []
    for where, text in _scalars(doc):
        for m in FLOATING.finditer(text):
            out.append(f"{file.name}: {where}: `{m.group(0)}`")
    return out


def windows_labels(job: dict, where: str) -> list[tuple[str, str]]:
    """The Windows labels ``job`` runs on, each with where it is written."""
    runs_on = list(_scalars(job.get("runs-on"), f"{where}/runs-on"))
    keys = {
        ref.rsplit(".", 1)[-1]
        for _, text in runs_on
        for ref in MATRIX.findall(text)
    }
    matrix = _scalars(job.get("strategy"), f"{where}/strategy")
    read = [
        (at, text)
        for at, text in matrix
        if re.sub(r"\[\d+\]$", "", at).rsplit("/", 1)[-1] in keys
    ]
    return [
        (at, label)
        for at, text in runs_on + read
        for label in WINDOWS.findall(text)
    ]


def check_same_windows(
    release: pathlib.Path, ci: pathlib.Path
) -> tuple[list[str], str]:
    """Problems, and the labels that release.yml and the smoke share."""
    jobs = yaml.safe_load(release.read_text(encoding="utf-8"))["jobs"]
    used = [
        at_label
        for name, job in jobs.items()
        for at_label in windows_labels(job, f"/jobs/{name}")
    ]
    labels = {label for _, label in used}
    if not labels:
        return [f"{release.name} runs on no Windows label"], ""
    shared = "`, `".join(sorted(labels))
    unknown = [
        f"{release.name}: {at}: `{label}` has no platform in "
        "scripts/python_versions.py's RUNNER_PLATFORMS"
        for at, label in used
        if label not in RUNNER_PLATFORMS
    ]
    smoke = yaml.safe_load(ci.read_text(encoding="utf-8"))["jobs"].get(SMOKE)
    if smoke is None:
        return [*unknown, f"{ci.name} has no `{SMOKE}` job"], shared
    on = {name for _, name in windows_labels(smoke, f"/jobs/{SMOKE}")}
    problems = unknown + [
        f"{release.name}: {at}: `{label}`, which {ci.name}'s {SMOKE} does "
        "not run on"
        for at, label in used
        if label not in on
    ]
    problems += [
        f"{ci.name}: /jobs/{SMOKE}: `{label}`, which {release.name} does "
        "not run on"
        for label in sorted(on - labels)
    ]
    return problems, shared


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("release", nargs="?", type=pathlib.Path, default=RELEASE)
    ap.add_argument("--ci", type=pathlib.Path, default=CI)
    args = ap.parse_args(argv)
    floating = check(args.release)
    apart, label = check_same_windows(args.release, args.ci)
    if not floating and not apart:
        print(
            f"check_release_runners: OK -- no floating runner, and {SMOKE} "
            f"runs on the release's `{label}`"
        )
        return 0
    print("check_release_runners: FAIL")
    for line in floating + apart:
        print(f"  {line}")
    if floating:
        print(
            "\n  `-latest` is re-pointed when GitHub promotes an image, and\n"
            "  a release cannot be re-run on the old one (v0.84.0's py3.9\n"
            "  smoke, #3188). Pin the image: ubuntu-24.04, windows-2025,\n"
            "  macos-15. ci.yml's Windows builds and tests stay on -latest\n"
            "  on purpose: a roll shows up on a pull request there, which is\n"
            "  the early warning release.yml does not get."
        )
    if apart:
        print(
            f"\n  ci.yml's {SMOKE} is how a pull request tries the\n"
            "  release's Windows label before the release does. Change the\n"
            "  label in both files, everywhere it is named."
        )
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
