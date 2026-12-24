#!/usr/bin/env python3
"""The CI toolchain image's pin: what it is built from, and whether it is owed.

An adopter with ``HAS_CI_IMAGE = 1`` runs its Linux CI jobs inside one image
per base (``CI_IMAGE_BASES``), built from the vendored ``docker/ci.Dockerfile``
(a dnf base, from ``docker/dnf.Dockerfile``: ``dockerfile_for``) and pinned by
digest in ``.github/ci-images.env``. Every input to that image is pinned in the
same file, so a rebuild reproduces it and the toolchain a PR is tested with
changes only when a commit says so:

``CI_APT_SNAPSHOT``
    a snapshot.ubuntu.com timestamp; every apt source is rewritten to it. It is
    the default for every base. ``CI_APT_SNAPSHOT_<key>`` overrides it for one
    base, and exists in the pin only when that base's snapshot differs from
    the global one. Nobody writes it by hand: a base with no pinned digest is a
    first build, and it picks its own fresh snapshot, so existing bases keep
    the pinned global one byte-for-byte (``snapshot_plan``, ``snapshot_for``).
    A dnf base has no snapshot: it installs from the live mirrors, and its
    digest and fingerprint are what hold it.
``CI_BASE_<key>``
    each base image, by digest (``<key>`` is the version's digits:
    ``ubuntu:24.04`` -> ``2404``; a dnf base's carries its distro,
    ``almalinux:8`` -> ``ALMALINUX_8``).
``CI_JB_VERSION`` / ``CI_JB_SHA256``
    the just-runit release whose ``install-deps.sh`` installs the
    ``bootstrap.toml`` groups. Pinning ``jrx`` would pin nothing: it resolves
    install-deps through ``aliases.toml`` at run time. A pin below
    ``JB_FIRST`` names a release of just-bashit, just-runit's old name and
    another repository, so the next build replaces it with the latest.
``CI_PACKAGER_BASE_AMD64`` / ``CI_PACKAGER_BASE_ARM64`` (HAS_PACKAGER_IMAGE)
    each arch's manylinux_2_28 base, by digest. The packager is the one image
    that must stay manylinux: its glibc 2.28 floor is the claim its packages
    make. It is pinned beside the CI image and shares its installer pin.

and what was built from them:

``CI_IMAGE_<key>``
    the multi-arch index, by digest.
``CI_IMAGE_FINGERPRINT_<key>``
    a hash of every package and version in the image, over BOTH arches. A
    digest moves on every rebuild (timestamps, layer ids); this moves only
    when the content does, so it -- not the digest -- decides whether a
    rebuild owes a repin.
``CI_IMAGE_SOURCE_HASH_<key>``
    per base, a hash of the files that base's image is built from: the
    Dockerfile, the optional ``docker/ci-extra.sh``, and from
    ``bootstrap.toml`` only the tables of the groups that base installs
    (``groups_for``). ``check`` refuses a tree whose sources moved without a
    repin. A table no base or packager claims is hashed into every base, as
    the old single hash did, so no table goes unhashed.
    A base's groups are one declaration, ``CI_IMAGE_BASE_GROUPS``, which the
    build and the hash both read. ``bootstrap.toml``'s
    ``[project]`` table is left out: no layer reads it, and it holds the
    release version, so hashing it made every version bump owe a full
    rebuild of every base on both arches (doppler-dsp/doppler#1765).

Only a refresh (the weekly run, or a dispatch asking for one) picks new
inputs, and builds every base; every other run reads the pinned inputs and
builds only the bases its pin says owe.

Subcommands
-----------
``source-hash BASE``
    Print this tree's ``CI_IMAGE_SOURCE_HASH_<key>`` for BASE.
``groups BASE``
    Print the groups BASE's image installs (``CI_IMAGE_BASE_GROUPS``, else
    ``CI_IMAGE_GROUPS``): the one list the build and the hash both read.
``migrate [--out FILE]``
    Move a pin written by an older script to this one's source hashes, with
    no rebuild: the old global ``CI_IMAGE_SOURCE_HASH``, or the per-base and
    packager hashes under the old reading of ``bootstrap.toml``
    (``_tables_kept``). Refused unless every hash still matches this tree
    under the reading that wrote it, which proves the pinned images were
    built from these bytes.
``packager-source-hash``
    Print this tree's ``CI_PACKAGER_SOURCE_HASH`` (HAS_PACKAGER_IMAGE only).
``inputs [--refresh]``
    Print the build inputs as ``KEY=VALUE`` lines: the pinned ones, or with
    ``--refresh`` today's (a new snapshot, each base's current digest, the
    latest just-runit release and its asset's sha256).
``key BASE``
    Print a base's pin key (``ubuntu:24.04`` -> ``2404``).
``dockerfile BASE``
    Print the Dockerfile BASE is built from (``dockerfile_for``).
``smoke BASE``
    Print the make target that smokes BASE's image from the host
    (``CI_IMAGE_BASE_SMOKE``), or nothing when the default smoke applies.
``source REF``
    Print where to fetch pinned base REF from: REF itself, or with
    ``CI_IMAGE_BASE_REGISTRY`` set, REF under that registry, or under
    ``CI_IMAGE_BASE_MIRROR`` when the registry stays unreachable. The build
    takes it as its ``BASE``.
``join-fingerprint FP...``
    Hash per-arch fingerprints, as ``arch=fp`` words, into one.
``write-pin --out FILE``
    Read ``KEY=VALUE`` lines on stdin and write a complete, ordered pin file.
``changed --new FILE``
    Exit 0 and print ``changed=1`` when FILE's fingerprints or source hash
    differ from the pin's, else ``changed=0``. The weekly run repins only on
    ``changed=1``: a new snapshot date alone is not a change.
``check``
    Fail unless the pin is complete and well formed, its overrides are valid,
    and each base's ``CI_IMAGE_SOURCE_HASH_<key>`` is this tree's. A pin an
    older script wrote, which this tree still matches, is refused with the
    migrate step to run.
``owing [--all]``
    Print the bases that owe a rebuild, space-separated: a base whose pin
    keys are missing or misformed, whose pinned digest is for another tag, or
    whose source hash moved. ``--all`` (a refresh) lists every base.
``packager-owes [--all]``
    Print ``1`` when the packager owes (its keys or sources moved, or
    ``--all``), else ``0``. Off means ``0``.
``assemble --owing "BASES" --packager-owes 0|1 --out FILE``
    Read the fresh ``KEY=VALUE`` lines on stdin and write the new pin: the
    fresh lines for the bases built, the committed lines, byte for byte, for
    the rest. Refused when an owing base was not built, or a built base or
    packager lacks a fresh key.
``tag BASE``
    Print the image tag for BASE: its own snapshot and ``GITHUB_SHA``'s seven
    characters.
``snapshot BASE``
    Print the apt snapshot BASE is built from (its override, else the global).
``env``
    Print the environment every call runs in, as ``export`` lines, for the
    workflow to ``eval``. Make's helpers set the same names, so the two cannot
    disagree.
``matrix --owing "BASES"``
    Print the build matrix JSON: one entry per owing base and arch, each with
    its key, runner, groups and tag.

Stdlib only, like every vendored script, so it runs before anything is
installed.

Examples
--------
>>> key("ubuntu:24.04")
'2404'
>>> join_fingerprint(["arm64=b", "amd64=a"]) == join_fingerprint(
...     ["amd64=a", "arm64=b"]
... )
True
"""

from __future__ import annotations

import argparse
import datetime as _dt
import hashlib
import json
import os
import re
import shlex
import subprocess
import sys
import time
import urllib.request
from pathlib import Path
from typing import Callable

PIN = Path(".github/ci-images.env")
DOCKERFILE = Path("docker/ci.Dockerfile")
DNF_DOCKERFILE = Path("docker/dnf.Dockerfile")
PACKAGER_DOCKERFILE = Path("docker/packager.Dockerfile")
EXTRA = Path("docker/ci-extra.sh")
# The distros built from DNF_DOCKERFILE. Any other base is apt's, as every
# base was before this list, so naming one here is what moves it.
DNF_DISTROS = ("almalinux", "rockylinux", "fedora")
BOOTSTRAP = Path("bootstrap.toml")
JB_REPO = "just-buildit/just-runit"
JB_ASSET = "just-runit.tar.gz"
# The installer was pinned from just-buildit/just-bashit until #346, and that
# repository is frozen at v0.19.0. So every pin below this is one of its
# releases, which JB_REPO either does not have or has with other bytes.
JB_FIRST = (0, 20, 0)

_DIGEST = r"sha256:[0-9a-f]{64}"
_SNAPSHOT = r"\d{8}T\d{6}Z"
_HEX64 = r"[0-9a-f]{64}"

HEADER = """\
# GENERATED by .github/workflows/ci-image.yml (scripts/ci-image.py) -- do
# not hand-edit. The CI toolchain image every Linux job runs in, pinned by
# digest, and every input it was built from, pinned beside it, so a rebuild
# reproduces it. `make ci-image-check` refuses a tree whose image sources
# moved without a repin.
"""


def bases() -> "list[str]":
    """``CI_IMAGE_BASES`` as make passes it, in order."""
    found = os.environ.get("CI_IMAGE_BASES", "").split()
    if not found:
        sys.exit("ci-image: CI_IMAGE_BASES is empty (set it in the Makefile)")
    return found


def _distro(base: str) -> str:
    """A base's distro: the last part of its image name."""
    return base.split("@", 1)[0].split(":", 1)[0].rsplit("/", 1)[-1]


def is_dnf(base: str) -> bool:
    """Whether ``base`` installs with dnf (``DNF_DISTROS``), not apt.

    >>> is_dnf("almalinux:8"), is_dnf("quay.io/x/almalinux:8@sha256:a")
    (True, True)
    >>> is_dnf("ubuntu:24.04")
    False
    """
    return _distro(base) in DNF_DISTROS


def dockerfile_for(base: str) -> Path:
    """The Dockerfile ``base`` is built from: the one place that is decided.

    The build (make and the workflow) and the source hash both read it.
    """
    return DNF_DOCKERFILE if is_dnf(base) else DOCKERFILE


def key(base: str) -> str:
    """A base's pin key: the digits of its tag, behind a dnf base's distro.

    An Ubuntu key is the digits alone, as every pin already has it. A dnf
    base names its distro too: ``CI_IMAGE_8`` says nothing, and two distros
    share version numbers.

    >>> key("almalinux:8"), key("ubuntu:26.10@sha256:x")
    ('ALMALINUX_8', '2610')
    """
    digits = re.sub(r"\D", "", base.split(":", 1)[-1].split("@", 1)[0])
    if not digits:
        sys.exit(f"ci-image: cannot derive a pin key from {base!r}")
    return f"{_distro(base).upper()}_{digits}" if is_dnf(base) else digits


def smoke_for(base: str) -> str:
    """The make target that smokes ``base``'s image, or "" for the default.

    ``CI_IMAGE_BASE_SMOKE`` names it as ``tag=target`` entries. The target
    runs on the HOST, with ``IMAGE=<ref>``. The default smoke runs git and
    ``CI_IMAGE_SMOKE_TARGET`` inside the image, which a dnf image is not
    equipped for, so a dnf base with no entry is refused rather than pushed
    unsmoked.

    >>> import os
    >>> os.environ["CI_IMAGE_BASE_SMOKE"] = "almalinux:8=pkg-image-smoke"
    >>> smoke_for("almalinux:8@sha256:x"), smoke_for("ubuntu:24.04")
    ('pkg-image-smoke', '')
    """
    tag = base.split("@", 1)[0]
    named: "dict[str, str]" = {}
    for entry in os.environ.get("CI_IMAGE_BASE_SMOKE", "").split():
        t, _, target = entry.partition("=")
        if not target or t in named:
            sys.exit(
                f"ci-image: CI_IMAGE_BASE_SMOKE entry {entry!r} is not one "
                "tag=target per base"
            )
        named[t] = target
    if is_dnf(base) and tag not in named:
        sys.exit(
            f"ci-image: {tag} has no smoke: name a make target for it in "
            f"CI_IMAGE_BASE_SMOKE ({tag}=<target>)"
        )
    return named.get(tag, "")


def packager_on() -> bool:
    """Whether this adopter builds the packager image (HAS_PACKAGER_IMAGE).

    Off by default, and off means every pin key, source hash and input here
    is exactly what it was before the packager existed: an adopter that never
    sets the flag sees no change at all.
    """
    return os.environ.get("PACKAGER_IMAGE_ENABLED") == "1"


def packager_bases() -> "dict[str, str]":
    """The packager's base tag per arch, from make (``PACKAGER_BASE_AMD64``).

    The manylinux images are one per arch, not a multi-arch index, so the pin
    holds one digest per arch, where the CI image holds one per base.
    """
    out = {}
    for arch in ("AMD64", "ARM64"):
        tag = os.environ.get(f"PACKAGER_BASE_{arch}", "")
        if not tag:
            sys.exit(
                f"ci-image: PACKAGER_BASE_{arch} is empty "
                "(set PACKAGER_IMAGE_BASE_* in the Makefile)"
            )
        out[arch] = tag
    return out


def read_pin(path: Path = PIN) -> "dict[str, str]":
    """The pin's ``KEY=VALUE`` lines; comments and blanks ignored."""
    if not path.exists():
        return {}
    out = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.strip() and not line.lstrip().startswith("#"):
            k, _, v = line.partition("=")
            out[k.strip()] = v.strip()
    return out


# A TOML table header on a line of its own: ``[a.b]`` or ``[[a.b]]``, keys
# bare or quoted, an optional trailing comment. Only read outside an array
# value: inside one, ``['project']`` alone on a line is an element, and
# reading it as a header would drop the lines after it unhashed.
_TABLE = re.compile(r"""^\s*\[\[?\s*([\w.\-"' ]+?)\s*\]\]?\s*(#.*)?$""")
# What brackets a line opens or closes cannot see inside: its strings, then
# its comment.
_NOT_BRACKETS = re.compile(r"""("(?:\\.|[^"\\])*"|'[^']*')|#.*""")


def _unread_by_the_image(name: str) -> bool:
    """Whether a table is one no image layer reads: ``[project]``, nested too.

    Excluding the one table nothing reads, rather than listing the ones the
    image does, is deliberate: an include-list silently misses a group a
    later ``bootstrap.toml`` adds. ``docker/ci-extra.sh`` is the adopter's
    and could read anything; one that reads ``[project]`` must say so in a
    table of its own.
    """
    first = name.split(".", 1)[0].strip().strip("\"'")
    return first == "project"


def _is_winget(name: str) -> bool:
    """Whether a table is ``[<group>.winget]`` or below it.

    Only ``install-deps.ps1`` reads those, on native Windows, so no image
    layer does and they are in no hash (#330).

    >>> _is_winget("dev.winget"), _is_winget('dev.winget."A.B"')
    (True, True)
    >>> _is_winget("dev.apt"), _is_winget("winget.apt")
    (False, False)
    """
    parts = [p.strip().strip("\"'") for p in name.split(".")]
    return parts[1:2] == ["winget"]


def _image_bytes(path: Path) -> bytes:
    """A source file's bytes as the image sees them.

    ``bootstrap.toml`` without its ``[project]`` table(s), every other byte
    kept: a comment or whitespace edit still owes a repin, which only ever
    errs toward rebuilding. A line filter rather than ``tomllib``, which
    needs Python 3.11 where this runs on the floor Python; one reading, not
    a parser with a fallback that could disagree with it.

    ``bootstrap.toml`` is read the OLD way here: its one caller is
    ``_legacy_source_hash``, which has to reproduce a hash already written.
    """
    if not path.exists():
        return b"<absent>"
    if path != BOOTSTRAP:
        return path.read_bytes()
    return _tables_kept(
        path, lambda name: not _unread_by_the_image(name), True, old=True
    )


def _tables_kept(
    path: Path, keep: Callable[[str], bool], start: bool, old: bool = False
) -> bytes:
    """The bytes of ``path`` whose table ``keep`` accepts, by its header's name.

    ``start`` says whether lines above the first table are kept. This one
    reading serves the image's view (every table an image layer reads) and a
    group's view (one group's tables), so the two cannot disagree about where
    a table begins.

    A table begins at the comment block DIRECTLY above its header: comment
    lines with no blank line between them or before the header. So a comment
    about one table is not hashed as part of the table before it (#330). That
    holds for the first table too. A comment followed by a blank line stays
    where it is: in the table it follows, or, above the first table, in the
    preamble.

    ``old`` is the reading before that rule, in which a table began at its
    header. ``migrate`` needs it to recognise a pin written under it.
    """
    kept, depth, out, held = start, 0, [], []
    for line in path.read_bytes().decode("utf-8").splitlines(keepends=True):
        if not old and line.lstrip().startswith("#"):
            held.append(line)  # whose it is depends on the next line
            continue
        m = _TABLE.match(line) if depth == 0 else None
        if m:
            kept = keep(m.group(1))
        else:
            bare = _NOT_BRACKETS.sub("", line)
            depth = max(0, depth + bare.count("[") - bare.count("]"))
        if kept:
            out += [*held, line]
        held = []
    if kept:
        out += held
    return "".join(out).encode("utf-8")


def _group_bytes(path: Path, groups: "list[str]", old: bool = False) -> bytes:
    """``bootstrap.toml`` reduced to the tables of the named groups.

    ``[<group>]`` and ``[<group>.<manager>]`` and nothing else: the packager is
    fed by its own groups alone, so an edit to the dev group owes it nothing.
    A winget table is left out, as in ``_base_bytes``; ``old`` is the reading
    before that (``_tables_kept``).
    """
    if not path.exists():
        return b"<absent>"

    def ours(name: str) -> bool:
        if _is_winget(name) and not old:
            return False
        return _group_of(name) in groups

    # The preamble is kept: top-level keys above the first table are no
    # group's, so keeping them is the only way an edit to them can move a
    # hash (start=False silently hashed them by nobody).
    return _tables_kept(path, ours, True, old)


def groups_for(base: str) -> "list[str]":
    """The bootstrap.toml groups ``base``'s image installs: ONE declaration.

    ``CI_IMAGE_BASE_GROUPS`` names a base's groups as ``tag=group,group``
    entries, separated by spaces. A base it does not name installs
    ``CI_IMAGE_GROUPS``. The build passes this list to the Dockerfile, and the
    base's source hash reads the same list, so the two cannot disagree about
    what a layer installs.

    >>> import os
    >>> os.environ["CI_IMAGE_GROUPS"] = "dev docs"
    >>> os.environ["CI_IMAGE_BASE_GROUPS"] = "ubuntu:26.10=dev,bench"
    >>> groups_for("ubuntu:26.10"), groups_for("ubuntu:24.04@sha256:x")
    (['dev', 'bench'], ['dev', 'docs'])
    """
    tag = base.split("@", 1)[0]
    named: "dict[str, list[str]]" = {}
    for entry in os.environ.get("CI_IMAGE_BASE_GROUPS", "").split():
        t, sep, names = entry.partition("=")
        if not sep or not names:
            sys.exit(
                f"ci-image: CI_IMAGE_BASE_GROUPS entry {entry!r} is not "
                "tag=group,..."
            )
        if t in named:
            sys.exit(f"ci-image: CI_IMAGE_BASE_GROUPS names {t} twice")
        named[t] = names.split(",")
    groups = named.get(tag) or os.environ.get("CI_IMAGE_GROUPS", "").split()
    if not groups:
        sys.exit(
            f"ci-image: {base} installs no groups (set CI_IMAGE_GROUPS, or "
            "CI_IMAGE_BASE_GROUPS for this base)"
        )
    return groups


def _group_of(name: str) -> str:
    """The group a table header belongs to: its first name segment.

    ``[dev.apt]`` and ``[dev]`` are both the group ``dev``; quotes around the
    segment are stripped, so ``["dev"]`` is also ``dev``. The one place a
    header becomes a group name, shared by the group reader and the claim.
    """
    return name.split(".", 1)[0].strip().strip("\"'")


def claimed_groups() -> "set[str]":
    """Every group some base's image installs, or the packager does.

    A bootstrap table whose group is in this set belongs to the image(s) that
    claim it and to no other. A table in no claim is one nothing installs; it
    is hashed into every base (``_base_bytes``), so no table is ever read by
    nobody.
    """
    claimed = {g for b in bases() for g in groups_for(b)}
    if packager_on():
        claimed |= set(os.environ.get("PACKAGER_GROUPS", "").split())
    return claimed


def _base_bytes(groups: "list[str]", old: bool = False) -> bytes:
    """``bootstrap.toml`` as one base's image reads it, for its source hash.

    Three kinds of bytes, each with a reason:

    - the tables of the base's own ``groups`` (what it installs);
    - every table no image or packager claims (``claimed_groups``): nothing
      installs it, but the old single hash covered it, and the doppler-shaped
      ``[tools.*]`` tables are exactly this kind, so they still move every pin;
    - the preamble above the first table, which is no table at all and so is
      kept by ``start=True`` rather than by any group.

    A table claimed by ANOTHER base is left out, which is the point of the
    per-base hash: adding a bench-only group moves only the bench base. So is
    every ``[<group>.winget]`` table: a Windows-only edit owes no Linux image
    a rebuild (#330). ``old`` is the reading before that (``_tables_kept``).
    """
    claimed = claimed_groups()

    def keep(name: str) -> bool:
        if _unread_by_the_image(name) or (_is_winget(name) and not old):
            return False
        g = _group_of(name)
        return g in groups or g not in claimed

    return _tables_kept(BOOTSTRAP, keep, True, old)


def source_hash(base: str, old: bool = False) -> str:
    """Hash what ``base``'s image is built from: its Dockerfile, the extra,
    and the ``bootstrap.toml`` bytes ``_base_bytes`` selects for it.

    The group NAMES are hashed too, so changing which groups a base installs
    moves its hash. A table claimed by another base is none of this base's
    business: adding a bench-only group moves the bench base's hash and leaves
    every other base's pin byte-for-byte (#3712). A table no base claims is
    hashed into every base, as the old single hash did, so no table is read by
    nobody.

    A dnf base reads its own groups' tables and its own Dockerfile, as the
    packager does, and no ``docker/ci-extra.sh``: its image installs neither
    that nor anything else.

    ``old`` gives the hash an older script wrote for this tree, for
    ``_matches`` alone.
    """
    groups = groups_for(base)
    if is_dnf(base):
        return _own_groups_hash(DNF_DOCKERFILE, groups, old)
    h = hashlib.sha256()
    h.update(("groups " + " ".join(sorted(groups))).encode() + b"\0")
    for path in (DOCKERFILE, EXTRA):
        h.update(str(path).encode() + b"\0")
        h.update(_image_bytes(path))
        h.update(b"\0")
    h.update(str(BOOTSTRAP).encode() + b"\0")
    h.update(_base_bytes(groups, old))
    h.update(b"\0")
    return h.hexdigest()


def _legacy_source_hash() -> str:
    """The pre-per-base hash: one value over every base's sources, every
    table of ``bootstrap.toml`` but ``[project]``. Kept for ``migrate`` alone.

    ``migrate`` may move a pin only when this one still matches it: that
    proves the pinned images were built from exactly these bytes, so the
    per-base values can be written without a rebuild. Nothing else reads it.
    """
    h = hashlib.sha256()
    for path in (DOCKERFILE, EXTRA, BOOTSTRAP):
        h.update(str(path).encode() + b"\0")
        h.update(_image_bytes(path))
        h.update(b"\0")
    return h.hexdigest()


def packager_source_hash(old: bool = False) -> str:
    """Hash what the packager image is built from: its Dockerfile, and its groups.

    The packager's Dockerfile, and from ``bootstrap.toml`` only the tables of
    ``PACKAGER_GROUPS`` -- the one declaration of what feeds the image. An edit
    to the dev group, or a version bump, owes the packager nothing; the group
    NAMES are hashed too, so changing which groups install moves the hash.
    docker/ci-extra.sh is not an input: the packager installs no extras.

    What the packages themselves are is NOT in this hash. dnf reads the live
    distro mirrors at refresh time, with no snapshot to pin (unlike
    CI_APT_SNAPSHOT); the fingerprint of the installed packages is what catches
    a package that moved, and that is why a refresh owes a repin on it.

    ``old`` is ``source_hash``'s.
    """
    groups = os.environ.get("PACKAGER_GROUPS", "").split()
    if not groups:
        sys.exit("ci-image: PACKAGER_GROUPS is empty (set it in the Makefile)")
    return _own_groups_hash(PACKAGER_DOCKERFILE, groups, old)


def _own_groups_hash(dockerfile: Path, groups: "list[str]", old: bool) -> str:
    """Hash an image built from ``dockerfile`` and its own groups alone."""
    h = hashlib.sha256()
    h.update(("groups " + " ".join(sorted(groups))).encode() + b"\0")
    h.update(str(dockerfile).encode() + b"\0")
    h.update(_image_bytes(dockerfile))
    h.update(b"\0")
    h.update(str(BOOTSTRAP).encode() + b"\0")
    h.update(_group_bytes(BOOTSTRAP, groups, old))
    h.update(b"\0")
    return h.hexdigest()


def _matches(pinned: str, hash_of: "Callable[[bool], str]") -> bool:
    """Is ``pinned`` this tree's hash, under today's reading or the old one?

    Either way the pinned image was built from the bytes now in the tree, so
    it owes no rebuild. A pin under the old reading is still refused by
    ``check``, which names the migrate step (``_stale_reading``).
    """
    return pinned in (hash_of(False), hash_of(True))


def _stale_reading(pin: "dict[str, str]") -> bool:
    """Does ``pin`` hold a hash only the old reading gives?

    Asked of a pin that owes nothing, so every hash matches one reading.
    """
    stale = any(
        pin[f"CI_IMAGE_SOURCE_HASH_{key(b)}"] != source_hash(b)
        for b in bases()
    )
    return stale or (
        packager_on()
        and pin["CI_PACKAGER_SOURCE_HASH"] != packager_source_hash()
    )


def join_fingerprint(words: "list[str]") -> str:
    """One fingerprint over every arch's, independent of their order."""
    return hashlib.sha256("\n".join(sorted(words)).encode()).hexdigest()


#: What a retry can fix: a rate limit, a 5xx, a dropped or timed-out
#: connection. Word-bounded codes, so a digest's hex is not a 429.
_TRANSIENT = re.compile(
    r"toomanyrequests|too many requests|rate exceeded"
    r"|\b(?:429|500|502|503|504)\b|tls handshake timeout|i/o timeout"
    r"|timed out|context deadline exceeded|request canceled"
    r"|connection reset|connection refused|unexpected eof"
    r"|temporarily unavailable",
    re.IGNORECASE,
)

#: A volume quota no retry seconds later clears: ECR Public answers this
#: once an IP has pulled its anonymous allowance, and it outlasted every
#: retry window doppler logged (doppler-dsp/doppler#2256). It goes straight
#: to the mirror.
_QUOTA = re.compile(r"data limit exceeded", re.IGNORECASE)


class _Unreachable(Exception):
    """A transient failure that outlasted the retries, or a quota."""


def _inspect(ref: str) -> str:
    """``ref``'s index digest, fetched as a manifest: nothing is pulled.

    A rate limit, a 5xx or a dropped connection is retried with backoff
    (``CI_IMAGE_PULL_ATTEMPTS`` tries, default 5, ``CI_IMAGE_PULL_DELAY``
    seconds before the first retry, default 5, doubling); a quota raises
    ``_Unreachable`` at once, as does a transient failure that outlasts the
    retries. Anything else -- a tag the registry does not have, a denied
    repository -- exits with docker's own words, which are what the reader
    needs, and is never sent to a mirror: a missing tag is a typo, not an
    outage.
    """
    attempts = int(os.environ.get("CI_IMAGE_PULL_ATTEMPTS", "5"))
    wait = float(os.environ.get("CI_IMAGE_PULL_DELAY", "5"))
    for n in range(1, attempts + 1):
        r = subprocess.run(
            [
                "docker",
                "buildx",
                "imagetools",
                "inspect",
                ref,
                "--format",
                "{{json .Manifest}}",
            ],
            capture_output=True,
            text=True,
        )
        if r.returncode == 0:
            digest: str = json.loads(r.stdout)["digest"]
            return digest
        err = (r.stderr or r.stdout).strip()
        if _QUOTA.search(err):
            print(err, file=sys.stderr)
            raise _Unreachable(ref)
        if not _TRANSIENT.search(err):
            sys.exit(f"ci-image: {ref}: {err}")
        if n == attempts:
            print(err, file=sys.stderr)
            raise _Unreachable(ref)
        last = err.splitlines()[-1] if err else "failed"
        print(
            f"ci-image: {ref}: {last} -- retry {n + 1}/{attempts} in "
            f"{wait:g}s",
            file=sys.stderr,
        )
        time.sleep(wait)
        wait *= 2
    # Reached only when CI_IMAGE_PULL_ATTEMPTS is below 1, so nothing was
    # tried: that is a ref left unreached, not a None digest for the caller.
    raise _Unreachable(ref)


def _official(ref: str) -> bool:
    """Whether ``ref`` names a Docker Official Image: no ``/`` in its name.

    Only those have a home on a registry mirror: ECR Public's
    ``docker/library`` and ``mirror.gcr.io/library`` carry the official
    images, under the same tags and index digests. Anything with a ``/`` --
    another registry's image, or a Docker Hub user's -- is fetched as named.
    """
    return "/" not in ref.split("@", 1)[0]


def source(ref: str) -> "tuple[str, str]":
    """Where to fetch base ``ref`` from, and its index digest.

    ``ref`` is a base as the pin holds it, registry-free
    (``ubuntu:24.04@sha256:...``), or a tag as ``CI_IMAGE_BASES`` names it.
    With ``CI_IMAGE_BASE_REGISTRY`` unset this is ``ref`` itself, fetched
    once with no retry, exactly as before the setting existed. Set, an
    official image is fetched from that registry, with retries, and from
    ``CI_IMAGE_BASE_MIRROR`` when the registry stays unreachable.

    Why: Docker Hub rate-limits anonymous pulls per IP, GitHub runners share
    IPs, and a buildx docker-container build pulls its ``FROM`` inside
    BuildKit's own container, where nothing retries it
    (doppler-dsp/doppler#1982). Probing the manifest here, under retry, and
    building from the registry that answered narrows the failure to a
    refusal that begins in the seconds between the two.

    A pinned digest is the same image on every registry that carries it,
    so the pin stays registry-free and names the image, not where it was
    fetched; a registry serving different bytes under that digest cannot
    exist. A registry that does not carry the digest fails the probe.
    """
    registry = os.environ.get("CI_IMAGE_BASE_REGISTRY", "").rstrip("/")
    mirror = os.environ.get("CI_IMAGE_BASE_MIRROR", "").rstrip("/")
    if not registry or not _official(ref):
        return ref, _inspect(ref) if registry else _digest_once(ref)
    first = f"{registry}/{ref}"
    try:
        return first, _inspect(first)
    except _Unreachable:
        if not mirror:
            sys.exit(
                f"ci-image: {first} unreachable, and "
                "CI_IMAGE_BASE_MIRROR is unset"
            )
    alt = f"{mirror}/{ref}"
    print(f"ci-image: {first} unreachable; trying {alt}", file=sys.stderr)
    try:
        return alt, _inspect(alt)
    except _Unreachable:
        sys.exit(f"ci-image: neither {first} nor {alt} answered")


def _digest_once(ref: str) -> str:
    """The pre-registry fetch, kept byte-for-byte for an adopter without
    ``CI_IMAGE_BASE_REGISTRY``: one call, docker's error as the failure."""
    out = subprocess.run(
        [
            "docker",
            "buildx",
            "imagetools",
            "inspect",
            ref,
            "--format",
            "{{json .Manifest}}",
        ],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    digest: str = json.loads(out)["digest"]
    return digest


def _digest(ref: str) -> str:
    return source(ref)[1]


def _latest_jb() -> "tuple[str, str]":
    """The latest just-runit release tag, and its asset's sha256."""
    req = urllib.request.Request(
        f"https://api.github.com/repos/{JB_REPO}/releases/latest",
        headers={"Accept": "application/vnd.github+json"},
    )
    token = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=30) as resp:
        tag = json.load(resp)["tag_name"]
    url = f"https://github.com/{JB_REPO}/releases/download/{tag}/{JB_ASSET}"
    with urllib.request.urlopen(url, timeout=60) as resp:
        return tag, hashlib.sha256(resp.read()).hexdigest()


def _jb_pin_moved(version: str) -> bool:
    """Is this pinned installer a just-bashit release (#346)?

    >>> _jb_pin_moved("v0.9.0"), _jb_pin_moved("v0.19.0")
    (True, True)
    >>> _jb_pin_moved("v0.20.0"), _jb_pin_moved("1.0.0")
    (False, False)
    """
    parts = version[1:] if version.startswith("v") else version
    return tuple(int(n) for n in parts.split(".")) < JB_FIRST


def snapshot_plan(
    pin: "dict[str, str]", refresh: bool, now: str
) -> "dict[str, str]":
    """The apt snapshots the build inputs carry: the global one, and an
    override only where a base's snapshot differs from it.

    - A refresh moves the global key to ``now`` and drops every override, so
      every base converges on one new date. A refresh that breaks any base
      fails the whole refresh, because the pin is written from one run.
    - A base with a pinned digest keeps its pinned snapshot: the pinned
      override if it has one, else the pinned global one.
    - A base with no pinned digest is a first build. With no pinned global
      either, every base shares ``now`` and no override is needed; otherwise
      the base picks ``now`` for itself, as an override, and the others keep
      the pinned global one.

    >>> pin = {
    ...     "CI_APT_SNAPSHOT": "20261019T100052Z",
    ...     "CI_BASE_2404": "ubuntu:24.04@sha256:" + "a" * 64,
    ... }
    >>> import os
    >>> os.environ["CI_IMAGE_BASES"] = "ubuntu:24.04 ubuntu:26.10"
    >>> plan = snapshot_plan(pin, False, "20261212T000000Z")
    >>> plan["CI_APT_SNAPSHOT"], plan["CI_APT_SNAPSHOT_2610"]
    ('20261019T100052Z', '20261212T000000Z')
    >>> snapshot_plan(pin, True, "20261212T000000Z")
    {'CI_APT_SNAPSHOT': '20261212T000000Z'}
    """
    pinned_global = pin.get("CI_APT_SNAPSHOT", "")
    fresh_global = refresh or not pinned_global
    glob = now if fresh_global else pinned_global
    out: "dict[str, str]" = {"CI_APT_SNAPSHOT": glob}
    if refresh:
        return out
    for base in bases():
        if is_dnf(base):
            continue  # no snapshot to pick, so none to override
        k = key(base)
        pinned = pin.get(f"CI_BASE_{k}", "").startswith(
            base.split("@")[0] + "@"
        )
        if pinned:
            ov = pin.get(f"CI_APT_SNAPSHOT_{k}", "")
            if ov and ov != glob:
                out[f"CI_APT_SNAPSHOT_{k}"] = ov
        elif not fresh_global and now != glob:
            out[f"CI_APT_SNAPSHOT_{k}"] = now
    return out


def snapshot_for(base: str, env: "dict[str, str]") -> str:
    """The apt snapshot ``base``'s image is built from: its override if the
    environment carries one, else the global ``CI_APT_SNAPSHOT``.

    The one reader of these keys. The local build and the workflow's build
    step both read the inputs through it, so a base's build cannot disagree
    with the pin about which snapshot it is.

    >>> snapshot_for(
    ...     "ubuntu:26.10",
    ...     {
    ...         "CI_APT_SNAPSHOT": "20261019T100052Z",
    ...         "CI_APT_SNAPSHOT_2610": "20261212T000000Z",
    ...     },
    ... )
    '20261212T000000Z'
    >>> snapshot_for(
    ...     "ubuntu:24.04",
    ...     {
    ...         "CI_APT_SNAPSHOT": "20261019T100052Z",
    ...         "CI_APT_SNAPSHOT_2610": "20261212T000000Z",
    ...     },
    ... )
    '20261019T100052Z'
    """
    ov = env.get(f"CI_APT_SNAPSHOT_{key(base)}", "")
    if ov:
        return ov
    if "CI_APT_SNAPSHOT" not in env:
        sys.exit(
            "ci-image: CI_APT_SNAPSHOT is not in the environment (source the "
            "inputs)"
        )
    return env["CI_APT_SNAPSHOT"]


def inputs(refresh: bool) -> "dict[str, str]":
    """The build inputs: the pinned ones, or today's on a refresh.

    A pin missing any input (a first build) picks it fresh, the same as a
    refresh; nothing ever falls back to a default. The apt snapshot is the
    one exception to "missing means all fresh": a new base picks its own
    snapshot (``snapshot_plan``), so adding a base never moves the others.

    An installer pinned before it moved to just-runit is picked fresh too,
    and nothing else is: its release is not in ``JB_REPO``, so a build from
    that pin would 404 or fail its sha256 (``_jb_pin_moved``).
    """
    pin = read_pin()
    out: "dict[str, str]" = {}
    now = _dt.datetime.now(_dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    out.update(snapshot_plan(pin, refresh, now))
    for base in bases():
        k = f"CI_BASE_{key(base)}"
        ref = pin.get(k, "")
        # A pinned digest for a DIFFERENT tag (the base list moved) is not
        # a pin for this one.
        if refresh or not ref.startswith(base.split("@")[0] + "@"):
            ref = f"{base.split('@')[0]}@{_digest(base)}"
        out[k] = ref
    ver, sha = pin.get("CI_JB_VERSION", ""), pin.get("CI_JB_SHA256", "")
    if refresh or not (ver and sha) or _jb_pin_moved(ver):
        ver, sha = _latest_jb()
    out["CI_JB_VERSION"], out["CI_JB_SHA256"] = ver, sha
    if packager_on():
        for arch, tag in packager_bases().items():
            k = f"CI_PACKAGER_BASE_{arch}"
            ref = pin.get(k, "")
            if refresh or not ref.startswith(tag + "@"):
                ref = f"{tag}@{_digest(tag)}"
            out[k] = ref
    return out


def _pin_keys() -> "list[str]":
    keys = ["CI_APT_SNAPSHOT", "CI_JB_VERSION", "CI_JB_SHA256"]
    for base in bases():
        k = key(base)
        keys += [
            f"CI_BASE_{k}",
            f"CI_IMAGE_{k}",
            f"CI_IMAGE_FINGERPRINT_{k}",
            f"CI_IMAGE_SOURCE_HASH_{k}",
        ]
    if packager_on():
        # Appended after the CI block, never interleaved: an adopter without
        # the packager keeps its pin byte-for-byte.
        keys += [
            "CI_PACKAGER_BASE_AMD64",
            "CI_PACKAGER_BASE_ARM64",
            "CI_PACKAGER_IMAGE",
            "CI_PACKAGER_FINGERPRINT",
            "CI_PACKAGER_SOURCE_HASH",
        ]
    return keys


def _overrides(values: "dict[str, str]") -> "dict[str, str]":
    """The ``CI_APT_SNAPSHOT_<key>`` lines in ``values``, checked.

    Refused, not dropped: a stray key (no listed base has that key), a
    malformed timestamp, or an override equal to the global snapshot (which
    would say a base differs from the global when it does not). An override
    is written only where one is meant, so ``values`` holds only the ones
    ``snapshot_plan`` decided.
    """
    listed = {key(b) for b in bases() if not is_dnf(b)}
    glob = values.get("CI_APT_SNAPSHOT", "")
    found: "dict[str, str]" = {}
    for name, value in values.items():
        if not name.startswith("CI_APT_SNAPSHOT_"):
            continue
        k = name[len("CI_APT_SNAPSHOT_") :]
        if k not in listed:
            sys.exit(
                f"ci-image: refusing to write {name}: no listed base has key "
                f"{k}"
            )
        if re.fullmatch(_SNAPSHOT, value) is None:
            sys.exit(
                f"ci-image: refusing to write {name}={value!r}: not a "
                "snapshot timestamp"
            )
        if value == glob:
            sys.exit(
                f"ci-image: refusing to write {name}: it equals "
                "CI_APT_SNAPSHOT, so it is not an override"
            )
        found[k] = value
    return found


def _shape(name: str, value: str) -> bool:
    """Is ``value`` well formed for ``name``?"""
    if name == "CI_APT_SNAPSHOT":
        return re.fullmatch(_SNAPSHOT, value) is not None
    if name == "CI_JB_VERSION":
        return re.fullmatch(r"v?\d+\.\d+\.\d+", value) is not None
    if name in ("CI_PACKAGER_IMAGE",) or (
        name.startswith(("CI_BASE_", "CI_IMAGE_", "CI_PACKAGER_BASE_"))
        and not name.startswith(("CI_IMAGE_FINGERPRINT_", "CI_IMAGE_SOURCE"))
    ):
        return re.fullmatch(rf"[\w./:-]+@{_DIGEST}", value) is not None
    return re.fullmatch(_HEX64, value) is not None


def parse_lines(text: str) -> "dict[str, str]":
    """``KEY=VALUE`` lines, as the workflow's inputs and fresh lines are."""
    values = {}
    for line in text.splitlines():
        if "=" in line:
            k, _, v = line.strip().partition("=")
            values[k] = v
    return values


def write_pin(values: "dict[str, str]", out: Path) -> None:
    """Write the pin, every key present and well formed, in a fixed order.

    Column 0 throughout: make ``include``s this file, and a line with
    leading whitespace reads to make as a recipe outside a target.
    """
    bad = [k for k in _pin_keys() if not _shape(k, values.get(k, ""))]
    if bad:
        sys.exit(f"ci-image: refusing to write a pin with bad {bad}")
    found = _overrides(values)
    # An override sits at the head of its base's block, so an added base's
    # lines are appended and every existing line keeps its bytes.
    above = {f"CI_BASE_{key(b)}": key(b) for b in bases()}
    lines: "list[str]" = []
    for k in _pin_keys():
        if k in above and above[k] in found:
            lines.append(f"CI_APT_SNAPSHOT_{above[k]}={found[above[k]]}\n")
        lines.append(f"{k}={values[k]}\n")
    out.write_text(HEADER + "".join(lines), encoding="utf-8")


#: Every variable the script reads from make, so ``env`` can print them.
ENV_NAMES = (
    "CI_IMAGE_BASES",
    "CI_IMAGE_GROUPS",
    "CI_IMAGE_BASE_GROUPS",
    "CI_IMAGE_BASE_SMOKE",
    "CI_IMAGE_BASE_REGISTRY",
    "CI_IMAGE_BASE_MIRROR",
    "PACKAGER_IMAGE_ENABLED",
    "PACKAGER_GROUPS",
    "PACKAGER_BASE_AMD64",
    "PACKAGER_BASE_ARM64",
)


def env_exports() -> str:
    """The environment make gives every call, as ``export`` lines for ``eval``.

    The workflow evals this rather than setting its own copy, so a step that
    calls the script sees what a make recipe sees. Values are shell-quoted,
    so a base list with spaces survives the eval.

    >>> import os
    >>> os.environ["CI_IMAGE_BASES"] = "ubuntu:24.04 ubuntu:26.10"
    >>> "export CI_IMAGE_BASES='ubuntu:24.04 ubuntu:26.10'" in env_exports()
    True
    """
    return "".join(
        f"export {n}={shlex.quote(os.environ.get(n, ''))}\n" for n in ENV_NAMES
    )


def matrix(owing_list: "list[str]") -> str:
    """The build matrix JSON for the bases that owe: one entry per base and
    arch, each with the base's own tag. An empty list is ``{"include": []}``;
    the build job's ``if`` never runs it.

    >>> import os
    >>> os.environ["CI_IMAGE_BASES"] = "ubuntu:24.04"
    >>> os.environ["CI_IMAGE_GROUPS"] = "dev"
    >>> json.loads(matrix([]))
    {'include': []}
    """
    entries = []
    for base in owing_list:
        if base not in bases():
            sys.exit(f"ci-image: {base} is not a listed base")
        for arch, runs_on in (
            ("amd64", "ubuntu-latest"),
            ("arm64", "ubuntu-24.04-arm"),
        ):
            entries.append(
                {
                    "base": base,
                    "key": key(base),
                    "dockerfile": str(dockerfile_for(base)),
                    "arch": arch,
                    "runs_on": runs_on,
                    "groups": " ".join(groups_for(base)),
                    "tag": tag_for(base),
                }
            )
    return json.dumps({"include": entries}, separators=(",", ":"))


def tag_for(base: str) -> str:
    """The image tag a base is built and pinned under: its own snapshot, and
    the commit's short sha (``GITHUB_SHA``, as the workflow sets it)."""
    sha = os.environ.get("GITHUB_SHA", "")
    if not sha:
        sys.exit("ci-image: tag needs GITHUB_SHA")
    return f"{snapshot_for(base, dict(os.environ))}-{sha[:7]}"


def changed(new: Path) -> bool:
    """Did the content or the sources move? A new snapshot alone did not."""
    old, fresh = read_pin(), read_pin(new)
    moved = [
        k
        for k in _pin_keys()
        if k.startswith(("CI_IMAGE_FINGERPRINT_", "CI_IMAGE_SOURCE_HASH_"))
        or k in ("CI_PACKAGER_FINGERPRINT", "CI_PACKAGER_SOURCE_HASH")
        if old.get(k) != fresh.get(k)
    ]
    for k in moved:
        print(
            f"{k}: {old.get(k, '<unpinned>')} -> {fresh.get(k)}",
            file=sys.stderr,
        )
    return bool(moved)


_CI_KEYS = (
    "CI_BASE_{k}",
    "CI_IMAGE_{k}",
    "CI_IMAGE_FINGERPRINT_{k}",
    "CI_IMAGE_SOURCE_HASH_{k}",
)
_PACKAGER_KEYS = (
    "CI_PACKAGER_BASE_AMD64",
    "CI_PACKAGER_BASE_ARM64",
    "CI_PACKAGER_IMAGE",
    "CI_PACKAGER_FINGERPRINT",
    "CI_PACKAGER_SOURCE_HASH",
)


def _owes(base: str, pin: "dict[str, str]", refresh: bool) -> bool:
    """Does ``base`` owe a rebuild? Its own keys decide, not the others'.

    It owes when a refresh asks for every base, when one of its four pin
    keys is missing (a new base), when its pinned digest is for another tag,
    or when its source hash, computed over the groups it installs, moved.
    A group only another base installs is not its business, so a bench-only
    edit owes its claimant alone.

    >>> import os
    >>> os.environ["CI_IMAGE_BASES"] = "ubuntu:24.04"
    >>> _owes("ubuntu:24.04", {}, False), _owes("ubuntu:24.04", {}, True)
    (True, True)
    """
    if refresh:
        return True
    k = key(base)
    hash_key = f"CI_IMAGE_SOURCE_HASH_{k}"
    names = [n.format(k=k) for n in _CI_KEYS]
    # A legacy pin this tree still matches was built from these bytes: its
    # images are current, so a base missing only its per-base hash does not
    # owe. `migrate` writes that hash without a rebuild.
    legacy = _legacy_pin(pin) and not pin.get(hash_key)
    if legacy:
        names.remove(hash_key)
    if any(not _shape(n, pin.get(n, "")) for n in names):
        return True
    if not pin[f"CI_BASE_{k}"].startswith(base.split("@")[0] + "@"):
        return True
    if legacy:
        return False
    return not _matches(pin[hash_key], lambda old: source_hash(base, old))


def _legacy_pin(pin: "dict[str, str]") -> bool:
    """Is ``pin`` a legacy pin that this tree still matches?

    Its single ``CI_IMAGE_SOURCE_HASH`` equals ``_legacy_source_hash()``, so
    its pinned images were built from the bytes now in the tree.

    >>> _legacy_pin({}) or _legacy_pin({"CI_IMAGE_SOURCE_HASH": "x"})
    False
    """
    return pin.get("CI_IMAGE_SOURCE_HASH") == _legacy_source_hash()


def owing(pin: "dict[str, str]", refresh: bool) -> "list[str]":
    """The bases, in ``CI_IMAGE_BASES`` order, that owe a rebuild."""
    return [b for b in bases() if _owes(b, pin, refresh)]


def packager_owes(pin: "dict[str, str]", refresh: bool) -> bool:
    """Does the packager owe a rebuild? Its keys and its sources decide;
    a CI base owing does not make it owe. Off means it never owes."""
    if not packager_on():
        return False
    if refresh or any(not pin.get(k) for k in _PACKAGER_KEYS):
        return True
    return not _matches(pin["CI_PACKAGER_SOURCE_HASH"], packager_source_hash)


def assemble(
    fresh: "dict[str, str]",
    pin: "dict[str, str]",
    built: "list[str]",
    packager_built: bool,
) -> "dict[str, str]":
    """The new pin: fresh lines for the bases that were built, the committed
    lines for the rest, refused when either would be wrong.

    ``built`` is what the workflow built this run; ``fresh`` holds its
    inputs and the lines for what it built. A base the pin says owes a
    rebuild but that was not built is refused, because keeping its old
    lines would pin an image the tree no longer matches. A base that was
    built must come with all four of its fresh keys; a base that was not
    keeps its four committed lines byte for byte. The packager follows the
    same rule with its own keys.

    >>> import os
    >>> os.environ["CI_IMAGE_BASES"] = "ubuntu:24.04"
    >>> os.environ["CI_IMAGE_GROUPS"] = "dev"
    >>> try:
    ...     assemble({}, {}, [], False)
    ... except SystemExit as err:
    ...     print("refused" if "owes a rebuild" in str(err) else err)
    refused
    """
    for base in built:
        if base not in bases():
            sys.exit(f"ci-image: {base} is not a listed base")
    for base in owing(pin, False):
        if base not in built:
            sys.exit(
                f"ci-image: refusing to assemble: {base} owes a rebuild but "
                "was not built, so its pinned lines would be kept stale"
            )
    out = dict(fresh)
    for base in bases():
        names = [n.format(k=key(base)) for n in _CI_KEYS]
        if base in built:
            missing = [n for n in names if not fresh.get(n)]
            if missing:
                sys.exit(f"ci-image: {base} was built but lacks {missing}")
        else:
            missing = [n for n in names if not pin.get(n)]
            if missing:
                sys.exit(
                    f"ci-image: {base} was not built and the pin lacks "
                    f"{missing}"
                )
            out.update({n: pin[n] for n in names})
    if packager_on():
        if packager_built:
            missing = [k for k in _PACKAGER_KEYS if not fresh.get(k)]
            if missing:
                sys.exit(
                    f"ci-image: the packager was built but lacks {missing}"
                )
        else:
            if packager_owes(pin, False):
                sys.exit(
                    "ci-image: refusing to assemble: the packager owes a "
                    "rebuild but was not built"
                )
            missing = [k for k in _PACKAGER_KEYS if not pin.get(k)]
            if missing:
                sys.exit(
                    "ci-image: the packager was not built and the pin lacks "
                    f"{missing}"
                )
            out.update({k: pin[k] for k in _PACKAGER_KEYS})
    return out


def check() -> int:
    """0 when the pin is complete, well formed and built from this tree."""
    for base in bases():
        smoke_for(base)  # exits when a dnf base names none
    if not PIN.exists():
        print(
            f"ci-image-check: no {PIN}. Dispatch the CI image workflow "
            "to build and pin the first image."
        )
        return 1
    pin = read_pin()
    bad = [k for k in _pin_keys() if not _shape(k, pin.get(k, ""))]
    if bad:
        hint = (
            " The pin is the legacy one and this tree still matches it: run "
            "`make ci-image-migrate` and commit the pin it writes."
            if _legacy_pin(pin)
            else ""
        )
        print(f"ci-image-check: {PIN} lacks or misforms {bad}.{hint}")
        return 1
    _overrides(pin)  # exits on a stray, malformed or redundant override
    for base in owing(pin, False):
        k = key(base)
        want = source_hash(base)
        missing = [
            n.format(k=k) for n in _CI_KEYS if not pin.get(n.format(k=k))
        ]
        why = (
            f"lacks {missing}"
            if missing
            else f"its sources moved without a repin ({DOCKERFILE}, {EXTRA}, "
            f"{BOOTSTRAP}'s groups {' '.join(groups_for(base))})"
        )
        print(
            f"ci-image-check: the image of {base} {why}.\n"
            "  pinned hash: "
            f"{pin.get(f'CI_IMAGE_SOURCE_HASH_{k}', '<none>')}\n"
            f"  tree hash:   {want}\n"
            "  A push of this branch builds the image and commits its pin; "
            "or dispatch the CI image workflow on it."
        )
        return 1
    if packager_owes(pin, False):
        print(
            f"ci-image-check: the packager's sources ({PACKAGER_DOCKERFILE}, "
            f"{BOOTSTRAP}) moved without a repin.\n"
            f"  pinned: {pin['CI_PACKAGER_SOURCE_HASH']}\n"
            f"  tree:   {packager_source_hash()}"
        )
        return 1
    if _stale_reading(pin):
        print(
            f"ci-image-check: {PIN} pins images built from this tree, under "
            "the hashes an older script wrote. Run `make ci-image-migrate` "
            "and commit the pin it writes; nothing is rebuilt."
        )
        return 1
    print(f"ci-image-check: {PIN} pins images built from this tree")
    return 0


def migrate(out: Path) -> None:
    """Move a pin an older script wrote to this one's source hashes.

    Two older forms: the one global ``CI_IMAGE_SOURCE_HASH``, and the per-base
    and packager hashes under the old reading of ``bootstrap.toml``
    (``_tables_kept``). Refused unless every pinned hash equals this tree's
    under the reading that wrote it: that is the proof the pinned images were
    built from exactly these bytes, and the new hashes read a subset of them.
    So the digests and fingerprints stay, nothing is rebuilt, and each hash is
    rewritten. A pin the tree disagrees with is not migrated: it owes a repin,
    which builds.
    """
    pin = read_pin()
    legacy = _legacy_pin(pin)
    values = {k: v for k, v in pin.items() if k != "CI_IMAGE_SOURCE_HASH"}
    bad = []
    for base in bases():
        k = f"CI_IMAGE_SOURCE_HASH_{key(base)}"
        if not (
            _matches(pin[k], lambda old: source_hash(base, old))
            if k in pin
            else legacy
        ):
            bad.append(k if k in pin else "CI_IMAGE_SOURCE_HASH")
        values[k] = source_hash(base)
    if packager_on():
        k = "CI_PACKAGER_SOURCE_HASH"
        if not _matches(pin.get(k, ""), packager_source_hash):
            bad.append(k)
        values[k] = packager_source_hash()
    if bad:
        sys.exit(
            f"ci-image: refusing to migrate: the pin's {sorted(set(bad))} "
            "is not this tree's sources, so the pinned images were not built "
            "from them. Repin (a rebuild) instead."
        )
    write_pin(values, out)


def main(argv: "list[str]") -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("source-hash")
    p.add_argument("base")
    p = sub.add_parser("groups")
    p.add_argument("base")
    p = sub.add_parser("migrate")
    p.add_argument("--out", type=Path, default=PIN)
    sub.add_parser("packager-source-hash")
    p = sub.add_parser("inputs")
    p.add_argument("--refresh", action="store_true")
    for name in ("key", "dockerfile", "smoke"):
        p = sub.add_parser(name)
        p.add_argument("base")
    p = sub.add_parser("owing")
    p.add_argument("--all", action="store_true")
    p = sub.add_parser("packager-owes")
    p.add_argument("--all", action="store_true")
    p = sub.add_parser("assemble")
    p.add_argument("--owing", default="")
    p.add_argument("--packager-owes", choices=("0", "1"), default="0")
    p.add_argument("--out", type=Path, default=PIN)
    p = sub.add_parser("tag")
    p.add_argument("base")
    sub.add_parser("env")
    p = sub.add_parser("matrix")
    p.add_argument("--owing", default="")
    p = sub.add_parser("snapshot")
    p.add_argument("base")
    p = sub.add_parser("source")
    p.add_argument("ref")
    p = sub.add_parser("join-fingerprint")
    p.add_argument("fp", nargs="+")
    p = sub.add_parser("write-pin")
    p.add_argument("--out", type=Path, default=PIN)
    p = sub.add_parser("changed")
    p.add_argument("--new", type=Path, required=True)
    sub.add_parser("check")
    a = ap.parse_args(argv)

    if a.cmd == "source-hash":
        print(source_hash(a.base))
    elif a.cmd == "groups":
        print(" ".join(groups_for(a.base)))
    elif a.cmd == "migrate":
        migrate(a.out)
    elif a.cmd == "packager-source-hash":
        print(packager_source_hash())
    elif a.cmd == "inputs":
        for k, v in inputs(a.refresh).items():
            print(f"{k}={v}")
    elif a.cmd == "owing":
        print(" ".join(owing(read_pin(), a.all)))
    elif a.cmd == "packager-owes":
        print(int(packager_owes(read_pin(), a.all)))
    elif a.cmd == "tag":
        print(tag_for(a.base))
    elif a.cmd == "env":
        sys.stdout.write(env_exports())
    elif a.cmd == "matrix":
        print(matrix(a.owing.split()))
    elif a.cmd == "snapshot":
        print(snapshot_for(a.base, dict(os.environ)))
    elif a.cmd == "key":
        print(key(a.base))
    elif a.cmd == "dockerfile":
        print(dockerfile_for(a.base))
    elif a.cmd == "smoke":
        print(smoke_for(a.base))
    elif a.cmd == "source":
        # Unset, there is nothing to choose: print REF without asking any
        # registry, so an adopter without the setting makes no new call.
        if os.environ.get("CI_IMAGE_BASE_REGISTRY"):
            print(source(a.ref)[0])
        else:
            print(a.ref)
    elif a.cmd == "join-fingerprint":
        print(join_fingerprint(a.fp))
    elif a.cmd == "write-pin":
        write_pin(parse_lines(sys.stdin.read()), a.out)
    elif a.cmd == "assemble":
        built = a.owing.split()
        new = assemble(
            parse_lines(sys.stdin.read()),
            read_pin(),
            built,
            a.packager_owes == "1",
        )
        write_pin(new, a.out)
    elif a.cmd == "changed":
        print(f"changed={1 if changed(a.new) else 0}")
    elif a.cmd == "check":
        return check()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
