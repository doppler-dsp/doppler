#!/usr/bin/env python3
"""Run one ``make ci-bench-*`` target and leave its exit code on disk (#3709).

This is the host side of a container bench run, and its order is the point:

1. remove the previous run's ``.rc`` and its ``.tmp``, so a watcher can never
   read a stale ``0``; and remove the bench venv that a previous container left
   (``container_venv``), because its interpreter lives in that container's
   ``/tmp`` and is gone, so the next run would read it as broken;
2. fetch ``origin`` on the host, because the container has no git
   credentials, then create the ccache directory the container mounts;
3. run the command (``make ci-run ...``), and write its exit code to the
   ``.rc`` last, through a temporary file and an atomic rename.

A failure in step 2, or in the container's own image pull or bootstrap, still
leaves a nonzero code. The inner recipe in the container writes the same
``.rc`` path (``$(BENCH_RUN_DIR)/$(VERSION).rc``); its code is overwritten
here with the same meaning.

Usage, from the ``make ci-bench-*`` recipes only::

    python3 scripts/ci_bench_run.py RC_PATH -- COMMAND [ARG ...]

Examples
--------
A command that fails leaves its code, and the previous run's ``0`` is gone:

>>> import os, sys, tempfile
>>> rc = os.path.join(tempfile.mkdtemp(), "run.rc")
>>> with open(rc, "w", encoding="utf-8") as fh:
...     _ = fh.write("0\\n")
>>> nop = [sys.executable, "-c", "pass"]
>>> run_command(rc, [sys.executable, "-c", "raise SystemExit(3)"], fetch=nop)
3
>>> open(rc, encoding="utf-8").read()
'3\\n'

A failed fetch refuses before the command runs, and leaves a nonzero code:

>>> fetch_fails = [sys.executable, "-c", "raise SystemExit(1)"]
>>> run_command(rc, nop, fetch=fetch_fails)  # doctest: +ELLIPSIS
ci-bench: REFUSED: git fetch origin failed on the host, ...
1
>>> open(rc, encoding="utf-8").read() != "0\\n"
True
"""

import os
import shutil
import subprocess
import sys

GIT_FETCH = ("git", "fetch", "--quiet", "origin")
CCACHE_DIR = os.path.expanduser("~/.cache/doppler-bench-ccache")


def _call(argv):
    """Run ``argv`` and return its exit code; a missing program is 127.

    Examples
    --------
    >>> _call([sys.executable, "-c", "raise SystemExit(4)"])
    4
    >>> _call(["no-such-program-3709"])  # doctest: +ELLIPSIS
    ci-bench: cannot run no-such-program-3709: ...
    127
    """
    try:
        return subprocess.run(argv, check=False).returncode
    except OSError as err:
        print(f"ci-bench: cannot run {argv[0]}: {err}", flush=True)
        return 127


def container_venv(rc_path):
    """The bench venv a container run builds, from where its ``.rc`` sits.

    The ``.rc`` is ``$(CI_BUILD_DIR)/bench-runs/<version>.rc``, and the
    container's ``UV_PROJECT_ENVIRONMENT`` is ``/w/$(CI_BUILD_DIR)/.venv``, so
    the venv is the ``.venv`` beside ``bench-runs``. Its ``bin/python`` links
    into the container's ``/tmp`` (the uv Python install, kept out of the bind
    mount for #3589), which is gone when that container exits. A venv left by
    one container is therefore never a working one for the next, and it is
    removed before each run rather than trusted.

    Examples
    --------
    >>> rc = os.path.join("build-ci", "bench-runs", "9.9.9.rc")
    >>> venv = container_venv(rc)
    >>> os.path.basename(os.path.dirname(venv)), os.path.basename(venv)
    ('build-ci', '.venv')
    """
    build_dir = os.path.dirname(os.path.dirname(os.path.abspath(rc_path)))
    return os.path.join(build_dir, ".venv")


def run_command(rc_path, command, fetch=GIT_FETCH):
    """Fetch, run ``command``, and write its exit code to ``rc_path``.

    Parameters
    ----------
    rc_path : str
        Where the exit code goes, as one line of decimal digits. Any
        existing file there, and its ``.tmp``, is removed before anything
        else runs, and so is the bench venv beside ``bench-runs``
        (``container_venv``).
    command : list of str
        The container run, e.g. ``["make", "ci-run", ...]``.
    fetch : list of str, optional
        The host fetch. A nonzero exit refuses: the run is not started.

    Returns
    -------
    int
        The code written to ``rc_path``: the fetch's when it refuses, else the
        command's.
    """
    for stale in (rc_path, rc_path + ".tmp"):
        if os.path.exists(stale):
            os.remove(stale)
    # ignore_errors: a venv that cannot be removed is left for the gate, which
    # refuses it by name; it is not a reason to skip the outer code.
    shutil.rmtree(container_venv(rc_path), ignore_errors=True)
    os.makedirs(os.path.dirname(os.path.abspath(rc_path)), exist_ok=True)
    code = _call(list(fetch))
    if code:
        print(
            "ci-bench: REFUSED: git fetch origin failed on the host, and the "
            "container has no git credentials (#3709)",
            flush=True,
        )
    else:
        os.makedirs(CCACHE_DIR, exist_ok=True)
        code = _call(list(command))
    tmp = rc_path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write(f"{code}\n")
    os.replace(tmp, rc_path)
    return code


def main(argv):
    """Parse ``RC_PATH -- COMMAND...`` and run it; returns the exit code."""
    if len(argv) < 3 or argv[1] != "--":
        print("usage: ci_bench_run.py RC_PATH -- COMMAND [ARG ...]")
        return 2
    return run_command(argv[0], argv[2:])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
