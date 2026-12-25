"""The installed-headers gate, exercised over seeded install manifests.

`cmake/check_installed_headers.cmake` is what `make package-c` runs after
`cmake --install`: every header THIS install wrote must sit under
`<prefix>/include/doppler/` (doppler#1408). It used to list
`<prefix>/include` instead, which refused every shared prefix -- `~/.local`,
the Makefile's own default `/usr/local` -- the moment another package, or an
older flat doppler install, had put a header there (doppler#1543).

The cases seed a manifest rather than install, because the real install
only regresses when CMakeLists does: a gate that can only be tested against
the real tree cannot be sabotaged.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from pathlib import Path

REPO = repo_root(__file__)
SCRIPT = REPO / "cmake" / "check_installed_headers.cmake"


def _check(
    tmp_path: Path, prefix: Path, installed: list[str]
) -> subprocess.CompletedProcess[str]:
    """Run the gate over a manifest listing ``installed`` under ``prefix``.

    CMake writes its manifest with no trailing newline, so this does too.
    """
    cmake = shutil.which("cmake")
    assert cmake, "cmake is not on PATH; the gate cannot run without it"
    manifest = tmp_path / "install_manifest.txt"
    manifest.write_text(
        "\n".join(str(prefix / p) for p in installed), encoding="utf-8"
    )
    return subprocess.run(
        [
            cmake,
            f"-DMANIFEST={manifest}",
            f"-DPREFIX={prefix}",
            "-P",
            str(SCRIPT),
        ],
        capture_output=True,
        text=True,
        check=False,
    )


_GOOD = [
    "include/doppler/doppler.h",
    "include/doppler/fft/fft_core.h",
    "lib/libdoppler.a",
    "lib/pkgconfig/doppler.pc",
    "lib/cmake/doppler/doppler-config.cmake",
]


def test_passes_a_shared_prefix(tmp_path: Path) -> None:
    """Other packages' headers in the prefix are not doppler's to judge."""
    prefix = tmp_path / "local"
    (prefix / "include" / "otherlib").mkdir(parents=True)
    (prefix / "include" / "zlib.h").touch()
    (prefix / "include" / "fft").mkdir()  # a stale pre-#1408 install
    r = _check(tmp_path, prefix, _GOOD)
    assert r.returncode == 0, r.stderr


def test_refuses_a_flat_header(tmp_path: Path) -> None:
    """The #1408 regression: a header installed at the prefix root."""
    prefix = tmp_path / "pfx"
    r = _check(
        tmp_path,
        prefix,
        [*_GOOD, "include/fft/fft_core.h", "include/doppler.h"],
    )
    assert r.returncode != 0
    assert "2 header(s) installed outside include/doppler/" in r.stderr
    assert "include/fft/fft_core.h" in r.stderr
    assert "include/doppler.h" in r.stderr


def test_refuses_a_private_header(tmp_path: Path) -> None:
    """A `*_private.h` is the library's own (doppler#4099)."""
    r = _check(
        tmp_path, tmp_path / "p", [*_GOOD, "include/doppler/fft/fft_private.h"]
    )
    assert r.returncode != 0
    assert "private header(s) installed" in r.stderr
    assert "fft_private.h" in r.stderr


def test_refuses_a_missing_manifest(tmp_path: Path) -> None:
    """No manifest is no evidence, never a pass."""
    cmake = shutil.which("cmake")
    assert cmake
    r = subprocess.run(
        [
            cmake,
            f"-DMANIFEST={tmp_path / 'absent.txt'}",
            f"-DPREFIX={tmp_path}",
            "-P",
            str(SCRIPT),
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    assert r.returncode != 0
    assert "no install manifest" in r.stderr


def test_a_private_header_exports_nothing(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    """A `*_private.h` declares internals; the shared library exports none.

    The same extern declaration in a public header is a published symbol,
    and in a `*_private.h` beside it, none (#2752 3.4b's `dp__search_*`).
    """
    import importlib.util

    scripts = repo_root(__file__) / "scripts"
    monkeypatch.syspath_prepend(str(scripts))
    spec = importlib.util.spec_from_file_location(
        "check_installed_headers", scripts / "check_installed_headers.py"
    )
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    sys.modules["check_installed_headers"] = mod
    spec.loader.exec_module(mod)
    pub = tmp_path / "foo_core.h"
    priv = tmp_path / "foo_private.h"
    pub.write_text("int dp_foo_push (void *s);\n")
    priv.write_text("int dp__foo_push (void *s);\n")
    monkeypatch.setattr(mod, "INC", tmp_path)
    assert mod.public_symbols() == {"dp_foo_push": "function"}
    assert mod.private_symbols() == {"dp__foo_push": "function"}
    assert mod.headers() == [pub]


@pytest.mark.parametrize(
    "spelling", ['"doppler/foo/foo_private.h"', '"foo_private.h"']
)
def test_an_installed_header_may_not_include_a_private_one(
    tmp_path: Path, spelling: str
) -> None:
    """The caller has no such file (doppler#4099).

    The whole gate, in a copy of the tree it reads. The refusal comes before
    the archives are looked for, so nothing has to be built; the same tree
    with the include in a comment gets as far as the missing archive.
    """
    scripts = tmp_path / "scripts"
    scripts.mkdir()
    shutil.copy(REPO / "scripts" / "check_installed_headers.py", scripts)
    foo = tmp_path / "native" / "inc" / "doppler" / "foo"
    foo.mkdir(parents=True)
    (foo / "foo_private.h").write_text("int dp__x (void);\n")

    def run(text: str) -> str:
        (foo / "foo_core.h").write_text(text)
        r = subprocess.run(
            [sys.executable, str(scripts / "check_installed_headers.py")],
            # Its own, still empty: the coverage job sets the variable to a
            # real build, whose archives the gate would then find.
            env={**os.environ, "DOPPLER_BUILD_DIR": str(tmp_path / "build")},
            capture_output=True,
            text=True,
            check=False,
        )
        assert r.returncode == 1, r.stdout
        return r.stdout

    assert "foo_core.h:2: " in run(f"int dp_y;\n#include {spelling}\n")
    said = run(f"int dp_y;\n/* #include {spelling} */\n")
    assert "not installed" not in said
    assert "no libdoppler.a" in said
