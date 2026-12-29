#!/usr/bin/env python3
"""Check bootstrap.toml's ``cmd`` escape hatches.

A ``cmd = [...]`` section replaces a package list with a command
``install-deps`` runs verbatim. Five things about one can go wrong without
anything else noticing:

1. **The TOML reader cuts it short.** just-runit's reader ends a string at
   the first ``]`` and does not unescape a double quote (measured on v0.7.1,
   the CI image's pin, and the current release). A ``[ ... ]`` test or a
   ``[0-9]`` class in the shell line is therefore truncated before it runs.
   Python's ``tomllib`` reads the same file correctly, so nothing here would
   disagree with it -- the check is on the characters themselves: every
   element of every ``cmd`` must be free of ``]`` and ``"``.

2. **``clang-rt.apt`` swallows a real failure.** That command installs
   ``libclang-rt-<major>-dev`` and tolerates exactly one outcome, the
   package not existing on this release (22.04, whose clang bundles the
   runtime). It is run here against stubbed ``clang``, ``apt-get``,
   ``apt-cache`` and ``sudo`` in a directory that holds nothing else, once
   per case, and must exit 0 for the benign cases and non-zero for every
   failure. A failed ``apt-get update`` only warns, so a package the cached
   lists hold still installs; absence is claimed only after a successful
   update. A command that reports a failed install, missing clang, missing
   sudo, or a package missing from stale lists as "bundled" fails this.

3. **``nats`` installs something other than its pin.** That group downloads
   the nats-server release binary, checked against the release's SHA-256
   for the machine's arch (#2712). One command per Linux manager, so first
   the copies must be IDENTICAL, and the version and each arch's hash must
   appear exactly once in it. Then it is run against a stubbed ``curl`` and
   ``uname`` with ``NATS_BIN_DIR`` in a scratch directory: a tarball that
   is a real nats-server archive but not the pinned bytes, an unpinned
   arch and a failed download must all fail and install nothing; an older
   version already there must still download; the pinned version already
   there must succeed without a download. A curl older than 7.71 does not
   know ``--retry-all-errors``: the download must work with one, without
   the option. Windows installs a winget package instead of running a
   command, so ``[nats.winget]`` must be that one package, at the version
   the command pins.

4. **``bench.apt`` installs the wrong compiler, or none.** That command
   updates the index, installs gcc-16 and g++-16, then sets gcc-16 as the
   default through update-alternatives (#3712). It is run against stubbed
   apt-get and update-alternatives, which log every call. The success case
   must issue exactly the update (with the stall options), the install, and
   the two alternatives calls, in that order; a failed update, a failed
   install or a failed --install must each stop before the step after it.

5. **``epel.dnf`` runs too late, or where it must not.** It adds the
   repository that ``dev``'s ccache and patchelf are in on the RHEL family
   (#4250), so ``[tools.install-deps]`` must list it before ``dev``. It is
   run against stubbed ``rpm`` and ``dnf``: Fedora, and a box that has EPEL,
   must see no dnf call; a distribution without the package gets Fedora's
   rpm for its major version; and when that fails too, so must the command.

Usage
-----
    python3 scripts/check_bootstrap_cmd.py
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

if sys.version_info >= (3, 11):
    import tomllib
else:  # pragma: no cover - the 3.9/3.10 floor
    import tomli as tomllib

ROOT = Path(__file__).resolve().parent.parent
BOOTSTRAP_TOML = ROOT / "bootstrap.toml"

# Characters just-runit's TOML reader mishandles inside a string.
FORBIDDEN = ("]", '"')

STUBS = {
    "sudo": 'exec "$@"\n',
    "clang": "printf '%s\\n' \"$CLANG_OUT\"\n",
    "apt-get": (
        'case "$*" in\n'
        '  *update*) exit "${UPDATE_RC:-0}" ;;\n'
        '  *install*) echo "install $*"; exit "${INSTALL_RC:-0}" ;;\n'
        "esac\n"
    ),
    "apt-cache": 'exit "${CACHE_RC:-0}"\n',
}

# (name, stubs left out, environment, should succeed)
CASES = [
    ("package exists and installs", (), {"CLANG_OUT": "19.1.7"}, True),
    (
        "package absent on this release",
        (),
        {"CLANG_OUT": "14.0.0", "CACHE_RC": "100"},
        True,
    ),
    ("install fails", (), {"CLANG_OUT": "19.1.7", "INSTALL_RC": "100"}, False),
    (
        "update fails, cached lists hold it",
        (),
        {"CLANG_OUT": "19.1.7", "UPDATE_RC": "100"},
        True,
    ),
    (
        "update fails, package not in cached lists",
        (),
        {"CLANG_OUT": "19.1.7", "UPDATE_RC": "100", "CACHE_RC": "100"},
        False,
    ),
    (
        "update fails, install fails",
        (),
        {"CLANG_OUT": "19.1.7", "UPDATE_RC": "100", "INSTALL_RC": "100"},
        False,
    ),
    ("clang reports no version", (), {"CLANG_OUT": ""}, False),
    ("no clang", ("clang",), {}, False),
    ("no sudo when not root", ("sudo",), {"CLANG_OUT": "19.1.7"}, None),
]


def _forbidden_characters(doc: dict) -> list[str]:
    """Every ``cmd`` element holding a character the reader cuts on."""
    bad = []
    for group, managers in doc.items():
        if not isinstance(managers, dict):
            continue
        for manager, section in managers.items():
            if not isinstance(section, dict) or "cmd" not in section:
                continue
            for i, arg in enumerate(section["cmd"]):
                for ch in FORBIDDEN:
                    if ch in arg:
                        bad.append(
                            f"[{group}.{manager}] cmd[{i}] holds {ch!r}"
                        )
    return bad


def _run_case(cmd: list[str], omit: tuple, env: dict) -> int:
    """Run ``cmd`` with only the stubs (minus ``omit``) and sh/id on PATH."""
    with tempfile.TemporaryDirectory() as tmp:
        bin_dir = Path(tmp)
        for tool in ("sh", "id"):
            found = shutil.which(tool)
            assert found, f"{tool} is not on PATH"
            (bin_dir / tool).symlink_to(found)
        for name, body in STUBS.items():
            if name in omit:
                continue
            path = bin_dir / name
            path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
            path.chmod(0o755)
        full_env = {"PATH": str(bin_dir), "HOME": tmp, **env}
        return subprocess.run(
            cmd, env=full_env, capture_output=True, check=False
        ).returncode


# The nats cmd's stubs: `uname -m` reports $UNAME_M; `curl` records that it
# ran, then copies $FIXTURE to its -o path or fails with $CURL_RC.
NATS_STUBS = {
    "uname": "printf '%s\\n' \"$UNAME_M\"\n",
    "curl": (
        'case "$OLD_CURL $*" in 1*--retry-all-errors*) exit 2;; esac\n'
        'case "$*" in *--version*) exit 0;; esac\n'
        'touch "$MARK"\n'
        '[ -n "${CURL_RC:-}" ] && exit "$CURL_RC"\n'
        "while [ $# -gt 0 ]; do\n"
        '  [ "$1" = -o ] && { cp "$FIXTURE" "$2"; exit 0; }\n'
        "  shift\n"
        "done\n"
        "exit 2\n"
    ),
}

# (name, environment, the installed binary's version or None, should
# succeed, should download)
NATS_CASES = [
    (
        "a tarball that is not the pinned bytes",
        {"UNAME_M": "x86_64"},
        None,
        False,
        True,
    ),
    ("an unpinned arch", {"UNAME_M": "riscv64"}, None, False, False),
    (
        "the download fails",
        {"UNAME_M": "x86_64", "CURL_RC": "22"},
        None,
        False,
        True,
    ),
    (
        "a curl without --retry-all-errors",
        {"UNAME_M": "x86_64", "OLD_CURL": "1"},
        None,
        False,
        True,
    ),
    (
        "an older version installed",
        {"UNAME_M": "aarch64", "CURL_RC": "22"},
        "2.9.0",
        False,
        True,
    ),
    (
        "the pinned version installed",
        {"UNAME_M": "x86_64"},
        "PIN",
        True,
        False,
    ),
]


def _nats_copies(doc: dict) -> tuple[list[str] | None, list[str]]:
    """The one nats cmd, and why the copies or the pin are not one."""
    errors = []
    cmds = {
        m: sec.get("cmd")
        for m, sec in doc.get("nats", {}).items()
        if m != "winget"
    }
    if not cmds.get("apt"):
        return None, ["[nats.apt] has no cmd to check"]
    for manager, cmd in sorted(cmds.items()):
        if cmd != cmds["apt"]:
            errors.append(f"[nats.{manager}] cmd differs from [nats.apt]")
    line = " ".join(cmds["apt"])
    for what, pattern in (
        ("version", r"\bv=[0-9][0-9.]*;"),
        ("x86_64 hash", r"x86_64\) a=amd64; h=[0-9a-f]{64};"),
        ("aarch64 hash", r"aarch64\) a=arm64; h=[0-9a-f]{64};"),
    ):
        n = len(re.findall(pattern, line))
        if n != 1:
            errors.append(f"[nats] the {what} appears {n} times, want 1")
    return cmds["apt"], errors


NATS_WINGET_ID = "NATSAuthors.NATSServer"


def _nats_winget(doc: dict, version: str) -> list[str]:
    """Why Windows would not get the nats-server the Linux command pins.

    >>> own = {"version": "2.10.25"}
    >>> good = {"packages": [NATS_WINGET_ID], NATS_WINGET_ID: own}
    >>> _nats_winget({"nats": {"winget": good}}, "2.10.25")
    []
    >>> _nats_winget({"nats": {"winget": good}}, "2.10.26")
    ['[nats.winget] installs version 2.10.25, and [nats] pins 2.10.26']
    >>> no_pin = {"packages": [NATS_WINGET_ID]}
    >>> _nats_winget({"nats": {"winget": no_pin}}, "2.10.25")
    ['[nats.winget] installs version None, and [nats] pins 2.10.25']
    >>> _nats_winget({"nats": {}}, "2.10.25")
    ["[nats.winget] packages is None, want ['NATSAuthors.NATSServer']"]
    """
    table = doc.get("nats", {}).get("winget", {})
    if table.get("packages") != [NATS_WINGET_ID]:
        return [
            f"[nats.winget] packages is {table.get('packages')}, "
            f"want {[NATS_WINGET_ID]}"
        ]
    have = table.get(NATS_WINGET_ID, {}).get("version")
    if have != version:
        return [
            f"[nats.winget] installs version {have}, and [nats] pins {version}"
        ]
    return []


def _run_nats_case(cmd, version, env, installed):
    """Run the nats cmd against stubs; return (rc, downloaded, binary)."""
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        stubs, out = t / "stubs", t / "out"
        stubs.mkdir()
        out.mkdir()
        for name, body in NATS_STUBS.items():
            path = stubs / name
            path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
            path.chmod(0o755)
        if installed:
            v = version if installed == "PIN" else installed
            fake = out / "nats-server"
            fake.write_text(f"#!/bin/sh\necho nats-server: v{v}\n")
            fake.chmod(0o755)
        # A real archive in the release's layout, so a command that skipped
        # the hash check would install it: only the check can refuse it.
        arch = "arm64" if env.get("UNAME_M") == "aarch64" else "amd64"
        pkg = f"nats-server-v{version}-linux-{arch}"
        (t / pkg).mkdir()
        (t / pkg / "nats-server").write_text("#!/bin/sh\necho impostor\n")
        with tarfile.open(t / "fixture.tar.gz", "w:gz") as tar:
            tar.add(t / pkg, arcname=pkg)
        full_env = {
            "PATH": f"{stubs}:/usr/bin:/bin",
            "HOME": tmp,
            "NATS_BIN_DIR": str(out),
            "FIXTURE": str(t / "fixture.tar.gz"),
            "MARK": str(t / "downloaded"),
            **env,
        }
        rc = subprocess.run(
            cmd, env=full_env, capture_output=True, check=False
        ).returncode
        binary = out / "nats-server"
        impostor = binary.exists() and "impostor" in binary.read_text()
        return rc, (t / "downloaded").exists(), impostor


def _check_nats(doc: dict) -> list[str]:
    cmd, errors = _nats_copies(doc)
    if cmd is None:
        return errors
    m = re.search(r"\bv=([0-9][0-9.]*);", " ".join(cmd))
    version = m.group(1) if m else "0"
    errors += _nats_winget(doc, version)
    for name, env, installed, ok, downloads in NATS_CASES:
        rc, downloaded, impostor = _run_nats_case(cmd, version, env, installed)
        if (rc == 0) != ok:
            want = "exit 0" if ok else "fail"
            errors.append(f"[nats] {name}: rc={rc}, want {want}")
        if downloaded != downloads:
            want = "a download" if downloads else "no download"
            errors.append(f"[nats] {name}: want {want}")
        if impostor:
            errors.append(f"[nats] {name}: installed an unpinned binary")
    return errors


# The bench group's command (bootstrap.toml [bench.apt]) updates the index,
# installs gcc-16 and g++-16, and makes gcc-16 the compiler. Run against stubs
# that log every apt-get and update-alternatives call, so each case asserts the
# whole sequence, not an exit code alone: the success case must issue exactly
# the update, the install, and the alternatives it names, in that order, and a
# failure must stop the command before the step that follows it.
BENCH_APT_INSTALL = "install -y --no-install-recommends gcc-16 g++-16"
# The update must carry the stall options: a stale or stalled index fetch
# otherwise hangs the image build. The option names are checked here; their
# values are held to APT_OPTS by `make lint-apt-stall` (rule 6).
BENCH_STALL_OPTIONS = [
    "Acquire::http::Timeout=",
    "Acquire::https::Timeout=",
    "Acquire::Retries=",
    "Acquire::Retries::Delay::Maximum=",
    "APT::Update::Error-Mode=any",
]
BENCH_ALTERNATIVES = [
    "--install /usr/bin/gcc gcc /usr/bin/gcc-16 160"
    " --slave /usr/bin/g++ g++ /usr/bin/g++-16",
    "--set gcc /usr/bin/gcc-16",
]
# (name, stub env, want rc 0, apt-get log, update-alternatives log). The apt
# lines are matched by suffix, after the -o options; `None` means not checked.
BENCH_CASES = [
    (
        "updates, installs and makes gcc-16 the compiler",
        {},
        True,
        ["update", BENCH_APT_INSTALL],
        BENCH_ALTERNATIVES,
    ),
    (
        "a failed update stops before the install",
        {"APT_UPDATE_RC": "1"},
        False,
        ["update"],
        [],
    ),
    (
        "a failed install stops before the alternatives",
        {"APT_INSTALL_RC": "1"},
        False,
        ["update", BENCH_APT_INSTALL],
        [],
    ),
    (
        "a failed --install stops before --set",
        {"ALT_RC": "1"},
        False,
        ["update", BENCH_APT_INSTALL],
        BENCH_ALTERNATIVES[:1],
    ),
    (
        "a failed --set fails the command",
        {"ALT_SET_RC": "1"},
        False,
        ["update", BENCH_APT_INSTALL],
        BENCH_ALTERNATIVES,
    ),
]


def _run_bench_case(
    cmd: list[str], env: dict
) -> tuple[int, list[str], list[str]]:
    """Run ``cmd`` with stub apt-get and update-alternatives first on PATH;
    return its exit code, each apt-get call's argv, and each
    update-alternatives call's argv, one string per call, in order."""
    with tempfile.TemporaryDirectory() as d:
        stubs = Path(d) / "bin"
        stubs.mkdir()
        apt_log = Path(d) / "apt.log"
        alt_log = Path(d) / "alt.log"
        for name, body in {
            "sudo": 'exec "$@"\n',
            # An install fails only on APT_INSTALL_RC; any other call (the
            # update) on APT_UPDATE_RC. Both are logged first.
            "apt-get": (
                'echo "$*" >> "$APT_LOG"\n'
                'case "$*" in *install*) exit "${APT_INSTALL_RC:-0}";; esac\n'
                'exit "${APT_UPDATE_RC:-0}"\n'
            ),
            # ALT_RC fails the --install; ALT_SET_RC fails the --set alone.
            "update-alternatives": (
                'echo "$*" >> "$ALT_LOG"\n'
                'case "$*" in *--set*) exit "${ALT_SET_RC:-0}";; esac\n'
                'exit "${ALT_RC:-0}"\n'
            ),
        }.items():
            (stubs / name).write_text("#!/bin/sh\n" + body)
            (stubs / name).chmod(0o755)
        run_env = {
            "PATH": f"{stubs}{os.pathsep}/usr/bin{os.pathsep}/bin",
            "APT_LOG": str(apt_log),
            "ALT_LOG": str(alt_log),
            **env,
        }
        r = subprocess.run(cmd, env=run_env, cwd=d, capture_output=True)
        return (
            r.returncode,
            apt_log.read_text().splitlines() if apt_log.exists() else [],
            alt_log.read_text().splitlines() if alt_log.exists() else [],
        )


def _check_bench(doc: dict) -> list[str]:
    """Errors for [bench.apt]'s cmd: absent, or a case whose exit code or
    command sequence differs from what the case names."""
    cmd = doc.get("bench", {}).get("apt", {}).get("cmd")
    if not cmd:
        return ["[bench.apt] has no cmd to check"]
    errors = []
    for name, env, ok, want_apt, want_alt in BENCH_CASES:
        rc, apt, alt = _run_bench_case(cmd, env)
        if (rc == 0) != ok:
            want = "exit 0" if ok else "fail"
            errors.append(f"[bench.apt] {name}: rc={rc}, want {want}")
        # Each wanted apt line is a suffix of the call the stub logged.
        apt_ok = len(apt) == len(want_apt) and all(
            got.endswith(w) for got, w in zip(apt, want_apt)
        )
        # Every apt-get call, the install included, carries the stall options.
        for call in apt:
            missing = [o for o in BENCH_STALL_OPTIONS if o not in call]
            if missing:
                errors.append(
                    f"[bench.apt] {name}: apt-get call {call!r} lacks the "
                    f"stall options {missing}"
                )
        if not apt_ok:
            errors.append(
                f"[bench.apt] {name}: apt-get calls were {apt or '(none)'}, "
                f"want {want_apt or '(none)'}"
            )
        if alt != want_alt:
            errors.append(
                f"[bench.apt] {name}: update-alternatives calls were "
                f"{alt or '(none)'}, want {want_alt or '(none)'}"
            )
    return errors


_EPEL = "install -y epel-release"
_EPEL_URL = (
    "install -y https://dl.fedoraproject.org/pub/epel/"
    "epel-release-latest-9.noarch.rpm"
)
# (name, what `rpm -E %rhel` prints, EPEL is there, how many dnf calls fail,
# should succeed, the dnf calls)
EPEL_CASES = [
    ("Fedora", "%rhel", False, 0, True, []),
    ("EPEL is there", "9", True, 0, True, []),
    ("AlmaLinux", "9", False, 0, True, [_EPEL]),
    ("RHEL, without the package", "9", False, 1, True, [_EPEL, _EPEL_URL]),
    ("no network", "9", False, 2, False, [_EPEL, _EPEL_URL]),
]


def _check_epel(doc: dict) -> list[str]:
    """Errors for [epel.dnf]: its place in the order, and every case."""
    cmd = doc.get("epel", {}).get("dnf", {}).get("cmd")
    if not cmd:
        return ["[epel.dnf] has no cmd to check"]
    errors = []
    groups = doc["tools"]["install-deps"]["groups"]
    if "epel" not in groups[: groups.index("dev")]:
        errors.append("[tools.install-deps] does not list epel before dev")
    stubs = {
        "sudo": 'exec "$@"\n',
        "rpm": 'case $1 in -E) echo "$RHEL";; *) exit "$HAS_EPEL";; esac\n',
        "dnf": (
            'echo "$*" >> "$LOG"\n'
            'n=$(wc -l < "$LOG"); test "$n" -gt "$FAILS"\n'
        ),
    }
    for name, rhel, there, fails, ok, want in EPEL_CASES:
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / "dnf.log"
            for stub, body in stubs.items():
                (Path(d) / stub).write_text("#!/bin/sh\n" + body)
                (Path(d) / stub).chmod(0o755)
            env = {
                "PATH": f"{d}{os.pathsep}/usr/bin{os.pathsep}/bin",
                "LOG": str(log),
                "RHEL": rhel,
                "HAS_EPEL": str(int(not there)),
                "FAILS": str(fails),
            }
            rc = subprocess.run(cmd, env=env, capture_output=True).returncode
            calls = log.read_text().splitlines() if log.exists() else []
        if (rc == 0) != ok or calls != want:
            errors.append(
                f"[epel.dnf] {name}: rc={rc}, dnf calls {calls or '(none)'}, "
                f"want {'exit 0' if ok else 'fail'} and {want or '(none)'}"
            )
    return errors


def main() -> int:
    doc = tomllib.loads(BOOTSTRAP_TOML.read_text(encoding="utf-8"))
    errors = _forbidden_characters(doc)

    cmd = doc.get("clang-rt", {}).get("apt", {}).get("cmd")
    if not cmd:
        errors.append("[clang-rt.apt] has no cmd to check")
    else:
        root = os.getuid() == 0
        for name, omit, env, ok in CASES:
            if ok is None:  # no sudo matters only to a non-root caller
                if root:
                    continue
                ok = False
            rc = _run_case(cmd, omit, env)
            if (rc == 0) != ok:
                want = "exit 0" if ok else "fail"
                errors.append(f"[clang-rt.apt] {name}: rc={rc}, want {want}")

    errors += _check_nats(doc)
    errors += _check_bench(doc)
    errors += _check_epel(doc)

    if errors:
        print("bootstrap-cmd-check: FAIL")
        for e in errors:
            print(f"  {e}")
        return 1
    print(
        f"bootstrap-cmd-check: every cmd is reader-safe; [clang-rt.apt] "
        f"passes {len(CASES)} stubbed case(s); the [nats.*] copies are one "
        f"pin and pass {len(NATS_CASES)}; [bench.apt] passes "
        f"{len(BENCH_CASES)}; [epel.dnf] passes {len(EPEL_CASES)}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
