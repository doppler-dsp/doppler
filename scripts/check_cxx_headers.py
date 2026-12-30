#!/usr/bin/env python3
"""Every installed header must parse as C++, bar a list that only shrinks.

`native/inc/doppler/` is installed wholesale, and a C++ program is a
consumer like any other: it writes `#include "doppler/fir/fir_core.h"` and
expects a declaration it can call. For a third of the tree that include was
a compile error (doppler#3108), and nothing said so, because no C++
compiler ever read a doppler header: the build declares `LANGUAGES C` and
is meant to.

What crosses and what does not is written down once, in `dp_complex.h`
("From C++"). In short: the complex TYPES cross, because g++ and clang++
accept `float _Complex` as the C compiler's own type; the C99 complex
LIBRARY (`crealf`, `CMPLXF`, `I`) does not, so a function a header defines
with it is hidden from C++ or declared there as a prototype. This gate is
what holds a header to that after it has been converted, and what stops a
new one arriving broken.

What it runs
------------
One translation unit a header, containing only `#include "<header>"`,
through `-fsyntax-only` at `--std` (C++11 unless told otherwise: the oldest
standard a consumer has reported using, and the one that rejects a C99
hexadecimal float literal). The include is NOT wrapped in `extern "C"`: a
header that needs its caller to supply the linkage is itself the defect.

Every compiler named with `--cxx` must accept the header. g++ and clang++
disagree about real things (`__builtin_complex` exists in clang++ and not
in g++), so one of them passing proves nothing about the other.

A ratchet, and why this one is not absolute
-------------------------------------------
`scripts/.cxx-headers-exempt` lists the headers that do not parse yet, one
a line, each with its reason. It can only shrink:

- a header that fails and is not listed fails the gate;
- a listed header that now parses fails the gate too, until its line is
  deleted, so the list never claims more breakage than there is;
- a line with no reason, or naming a file that is not installed, fails.

The correct length is zero. It is a list rather than zero today because
the conversion is one PR a family of headers, not one PR.

A second list: headers that are not C++ headers at all
------------------------------------------------------
`scripts/.cxx-headers-not-cxx` names the installed headers no C or C++
consumer includes, so the parse is not asked of them. It is not a ratchet
and need not shrink, so what may go on it is decided mechanically, not by
judgment. An entry must be

- **Python-only**: it includes `Python.h`; and
- **not reached from a consumer's include**: no installed header that is
  off this list includes it.

A `*_private.h` is not installed (doppler#4099), so it is not asked at all.

An entry that fails either test, has no reason, names a header that is not
installed, or is on both lists fails the gate.

What a parse cannot see: linkage
--------------------------------
A header that parses can still fail to LINK from C++: a function it
declares outside `extern "C"` gets C++ linkage there, so the caller asks
for a mangled symbol the C library never defined. `dp_tlm_core.h` shipped
that way, and `-fsyntax-only` passed it. So every header that parses is
read a second time by clang++'s AST dump, and any function declared at
file scope -- outside every `extern "C"` block -- that is neither `static`
nor `inline` is a fault, named with the header that declares it (the one
showing it whose own includes do not). Each read also has to find one such
function the gate declares itself, so a clang++ whose dump it cannot read
fails instead of passing everything (doppler#4261). No list: the correct
count is zero and it is zero. A `static` or `inline` body is compiled into
the caller, so its linkage cannot fail a link.

What a parse cannot see: whether an owner fits
----------------------------------------------
`dp_own.hpp` builds an owner from an object's own `dp_<obj>_destroy()` and
its `dp_<obj>_create*()` or `_open*()`, by their types. An object whose
functions it does not fit is found by the first program that owns one
(doppler#4253: the first version refused a destroy function that returns a
status, which nine have). So every such pair the installed headers declare
is put through `DP_OWNED` and `DP_OWN`, all in one translation unit, with
every compiler. No list here either.

A missing compiler is not a pass: the gate exits 1 and says it did not run,
and the linkage read needs a clang++ among `--cxx`.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import pathlib
import re
import shutil
import subprocess
import sys

import check_installed_headers

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXEMPT = ROOT / "scripts" / ".cxx-headers-exempt"
NOT_CXX = ROOT / "scripts" / ".cxx-headers-not-cxx"

#: A preprocessor include, capturing the name between the delimiters.
_INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def read_exempt(path: pathlib.Path) -> tuple[dict[str, str], list[str]]:
    """Parse the exempt list into ``{header: reason}`` and its own faults.

    A line is ``<path under the include root>  # <reason>``. Blank lines
    and lines starting with ``#`` are skipped. A line with no reason is a
    fault rather than an entry: an unexplained exemption is how a ratchet
    turns into an allowlist.
    """
    entries: dict[str, str] = {}
    faults: list[str] = []
    if not path.is_file():
        return entries, faults
    for n, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        name, _, reason = line.partition("#")
        name, reason = name.strip(), reason.strip()
        if not reason:
            faults.append(f"{path.name}:{n}: `{name}` has no reason")
        elif name in entries:
            faults.append(f"{path.name}:{n}: `{name}` is listed twice")
        else:
            entries[name] = reason
    return entries, faults


def includes(inc: pathlib.Path, names: list[str]) -> dict[str, set[str]]:
    """``{header: the installed headers it includes}``, for every header.

    An include resolves against the include root (`"doppler/x/y.h"`, the
    tree's own spelling) and then against the including header's directory;
    a system header resolves to neither and is dropped.
    """
    known = set(names)
    out: dict[str, set[str]] = {}
    for name in names:
        here = (inc / name).parent
        text = (inc / name).read_text(encoding="utf-8", errors="replace")
        got: set[str] = set()
        for inc_name in _INCLUDE.findall(text):
            if inc_name in known:
                got.add(inc_name)
                continue
            rel = (here / inc_name).resolve()
            if rel.is_file() and rel.is_relative_to(inc):
                cand = rel.relative_to(inc).as_posix()
                if cand in known:
                    got.add(cand)
        out[name] = got
    return out


def not_cxx_faults(
    inc: pathlib.Path,
    entries: dict[str, str],
    names: list[str],
    listing: str,
) -> list[str]:
    """Every way the not-C++ list claims a header it may not.

    See "A second list" in the module docstring: an entry must be
    Python-only (includes `Python.h`), and no installed header off the list
    may include it.
    """
    faults: list[str] = []
    graph = includes(inc, names)
    for name in sorted(entries):
        if name not in graph:
            continue  # reported as "not an installed header" by the caller
        text = (inc / name).read_text(encoding="utf-8", errors="replace")
        if "Python.h" not in _INCLUDE.findall(text):
            faults.append(
                f"{listing}: `{name}` is not Python-only (includes "
                "Python.h), so it is a header for C users and must parse "
                "as C++"
            )
        users = sorted(
            h for h, got in graph.items() if name in got and h not in entries
        )
        if users:
            faults.append(
                f"{listing}: `{name}` is included by {', '.join(users)}, "
                "so it is installed for C users and must parse as C++"
            )
    return faults


def first_error(cxx: str, std: str, inc: pathlib.Path, header: str) -> str:
    """The compiler's first error for one header, or ``""`` when it parses.

    The exit code decides; the text is only what gets reported. A compiler
    that fails without the word ``error`` (it crashed, it was killed) is
    still a failure, reported by its exit code.
    """
    proc = subprocess.run(
        [cxx, f"-std={std}", "-x", "c++", "-fsyntax-only", f"-I{inc}", "-"],
        input=f'#include "{header}"\n',
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode == 0:
        return ""
    for line in proc.stderr.splitlines():
        if "error" in line:
            return line.strip()
    return f"{cxx} exited {proc.returncode} with no diagnostic"


#: A file-scope function in clang's text AST dump: the line starts at the
#: translation unit's own depth (a declaration inside `extern "C"` is one
#: level deeper, under its LinkageSpecDecl), and ends with the name, the
#: type (and its desugared form), then any storage class / inline flags.
#: Not an operator: `<memory>` declares `operator new`, and no C library has
#: one to define.
_TOP_FN = re.compile(
    r"^[|`]-FunctionDecl .* (?<!operator )(\w+) "
    r"'[^']*'(?::'[^']*')?((?: [a-z_-]+)*)$"
)

#: A function of the gate's own, declared the wrong way after every include.
#: The dump is meant for people and changes between clang versions: clang 23
#: added a word the pattern above did not take, and the read found nothing in
#: any header (doppler#4261). Where this one is not found, nothing is proven.
_CANARY = "dp_cxx_headers_canary"


def cxx_linkage(
    cxx: str, std: str, inc: pathlib.Path, header: str
) -> set[str]:
    """The functions *header* (and what it includes) gives C++ linkage.

    ``_CANARY`` is among them, or this clang++'s output cannot be read.

    Read off clang++'s AST dump of a translation unit holding only the
    include: a function declared at file scope that is neither ``static``
    nor ``inline``. Empty when everything a caller links against is inside
    ``extern "C"``.
    """
    proc = subprocess.run(
        [
            cxx,
            f"-std={std}",
            "-x",
            "c++",
            "-fsyntax-only",
            "-fno-color-diagnostics",
            "-Xclang",
            "-ast-dump",
            f"-I{inc}",
            "-",
        ],
        input=f'#include "{header}"\nint {_CANARY} (void);\n',
        capture_output=True,
        text=True,
        check=False,
    )
    out: set[str] = set()
    for line in proc.stdout.splitlines():
        m = _TOP_FN.match(line)
        if m and not {"static", "inline"} & set(m.group(2).split()):
            out.add(m.group(1))
    return out


def declared_in(
    shown: dict[str, set[str]], graph: dict[str, set[str]]
) -> dict[str, str]:
    """``{function: the header that declares it}``.

    A function shows in every header that includes its declaration; the
    declaring one is the header showing it none of whose (transitive)
    includes does.
    """

    def closure(h: str, seen: set[str]) -> set[str]:
        for g in graph.get(h, ()):
            if g not in seen:
                seen.add(g)
                closure(g, seen)
        return seen

    out: dict[str, str] = {}
    for fn, hs in shown.items():
        roots = sorted(h for h in hs if not (closure(h, set()) & hs))
        out[fn] = roots[0] if roots else sorted(hs)[0]
    return out


#: The header that owns, and a C comment, which may name a function too.
OWN = "doppler/dp_own.hpp"
_COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
_DESTROY = re.compile(r"\bdp_(\w+)_destroy\s*\(")
_CREATE = re.compile(r"\bdp_(\w+?)_((?:create|open)\w*)\s*\(")


def visible(
    cxx: str, std: str, inc: pathlib.Path, names: list[str]
) -> set[str]:
    """Every ``dp_`` function a C++ program sees, off clang++'s AST dump."""
    proc = subprocess.run(
        [
            cxx,
            f"-std={std}",
            "-x",
            "c++",
            "-fsyntax-only",
            f"-I{inc}",
            "-fno-color-diagnostics",
            "-Xclang",
            "-ast-dump",
            "-",
        ],
        input="".join(f'#include "{n}"\n' for n in names),
        capture_output=True,
        text=True,
        check=False,
    )
    return set(re.findall(r"FunctionDecl .*? (dp_\w+) '", proc.stdout))


def owned(
    inc: pathlib.Path, names: list[str], seen: set[str]
) -> dict[str, list[str]]:
    """``{object: its create functions}``, for every object with a destroy.

    Read by name off the headers' text, comments taken out, so an object is
    asked for the moment its header declares ``dp_<obj>_destroy()``. One that
    is not in ``seen`` is hidden from C++ and not asked for.
    """
    found: dict[str, set[str]] = {}
    creates: list[tuple[str, str]] = []
    for name in names:
        text = (inc / name).read_text(encoding="utf-8", errors="replace")
        text = _COMMENT.sub(" ", text)
        for obj in _DESTROY.findall(text):
            found.setdefault(obj, set())
        creates += _CREATE.findall(text)
    for obj, create in creates:
        if obj in found and f"dp_{obj}_{create}" in seen:
            found[obj].add(create)
    return {
        obj: sorted(found[obj])
        for obj in sorted(found)
        if f"dp_{obj}_destroy" in seen
    }


def owner_faults(
    compilers: list[str],
    std: str,
    inc: pathlib.Path,
    names: list[str],
    seen: set[str],
) -> tuple[list[str], int]:
    """The objects `dp_own.hpp` does not fit, and how many were asked.

    One line an object or a create function, so the line a compiler reports
    says which one it refused.
    """
    source = [f'#include "{n}"' for n in names]
    asked: dict[int, str] = {}
    objects = owned(inc, names, seen)
    if not objects:
        return [f"no object found to try {OWN} on"], 0
    for obj, creates in objects.items():
        source.append(f'static_assert (sizeof (DP_OWNED ({obj})), "");')
        asked[len(source)] = f"DP_OWNED ({obj})"
        for create in creates:
            source.append(
                f'static_assert (sizeof (DP_OWN ({obj}, {create})), "");'
            )
            asked[len(source)] = f"DP_OWN ({obj}, {create})"
    faults: list[str] = []
    for cxx in compilers:
        proc = subprocess.run(
            [
                cxx,
                f"-std={std}",
                "-x",
                "c++",
                "-fsyntax-only",
                f"-I{inc}",
                "-fno-color-diagnostics" if "clang" in cxx else "-w",
                "-",
            ],
            input="\n".join(source) + "\n",
            capture_output=True,
            text=True,
            check=False,
        )
        if proc.returncode == 0:
            continue
        lines = {
            int(n) for n in re.findall(r"<stdin>:(\d+):\d+:", proc.stderr)
        }
        refused = [asked[n] for n in sorted(lines) if n in asked]
        faults += [f"{cxx}: {OWN} does not fit {what}" for what in refused]
        if not refused:
            first = next(
                (x for x in proc.stderr.splitlines() if "error" in x),
                f"exited {proc.returncode} with no diagnostic",
            )
            faults.append(f"{cxx}: the owners do not compile: {first}")
    return faults, len(objects)


def main(argv: list[str] | None = None) -> int:
    """Run the sweep; 0 only when the tree and the exempt list agree."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--inc", type=pathlib.Path, default=ROOT / "native/inc")
    ap.add_argument("--exempt", type=pathlib.Path, default=EXEMPT)
    ap.add_argument("--not-cxx", type=pathlib.Path, default=NOT_CXX)
    ap.add_argument("--std", default="c++11")
    ap.add_argument(
        "--cxx",
        action="append",
        help="a C++ compiler every header must pass; repeat for several "
        "(default: g++ and clang++)",
    )
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv)
    compilers = args.cxx or ["g++", "clang++"]

    missing = [c for c in compilers if shutil.which(c) is None]
    if missing:
        print(
            "cxx-headers-check: no "
            + ", ".join(missing)
            + " on PATH -- this gate has not run, so it has not passed."
        )
        return 1

    inc = args.inc.resolve()
    # A `.hpp` is installed too, and is for C++ alone: no other gate reads it.
    names = [
        h.relative_to(inc).as_posix()
        for h in [
            *check_installed_headers.headers(inc),
            *sorted(inc.rglob("*.hpp")),
        ]
        if h.suffix in (".h", ".hpp")
    ]
    if not names:
        print(f"cxx-headers-check: no headers under {inc} -- nothing ran.")
        return 1

    exempt, problems = read_exempt(args.exempt)
    not_cxx, faults = read_exempt(args.not_cxx)
    problems += faults
    for listing, entries in ((args.exempt, exempt), (args.not_cxx, not_cxx)):
        problems += [
            f"{listing.name}: `{name}` is not an installed header"
            for name in entries
            if name not in names
        ]
    problems += [
        f"`{name}` is on both {args.exempt.name} and {args.not_cxx.name}"
        for name in sorted(set(exempt) & set(not_cxx))
    ]
    problems += not_cxx_faults(inc, not_cxx, names, args.not_cxx.name)
    names_cxx = [n for n in names if n not in not_cxx]

    def check(name: str) -> tuple[str, str]:
        for cxx in compilers:
            err = first_error(cxx, args.std, inc, name)
            if err:
                return name, f"{cxx}: {err}"
        return name, ""

    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = dict(pool.map(check, names_cxx))

    broken = {n: e for n, e in results.items() if e}

    clang = next((c for c in compilers if "clang" in pathlib.Path(c).name), "")
    if not clang:
        problems.append(
            "no clang++ among --cxx: the linkage read did not run, so it "
            "has not passed"
        )
    else:
        parsing = [n for n in names_cxx if n not in broken]

        def linkage(name: str) -> tuple[str, set[str]]:
            return name, cxx_linkage(clang, args.std, inc, name)

        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            got = dict(pool.map(linkage, parsing))
        blind = sorted(n for n, fns in got.items() if _CANARY not in fns)
        if blind:
            problems.append(
                f"the linkage read cannot read {clang}'s output: it does not "
                f"find the function the gate declares itself, with {blind[0]} "
                f"and {len(blind) - 1} more. It has not run, so it has not "
                "passed"
            )
        shown: dict[str, set[str]] = {}
        for name, fns in got.items():
            fns.discard(_CANARY)
            for fn in fns:
                shown.setdefault(fn, set()).add(name)
        for fn, hdr in sorted(
            declared_in(shown, includes(inc, names)).items()
        ):
            problems.append(
                f'{hdr}: `{fn}` is declared outside extern "C", so a C++ '
                "caller links a mangled name the library does not define"
            )
    for name in sorted(broken):
        if name not in exempt:
            problems.append(
                f"{name} does not parse as C++\n    {broken[name]}"
            )
    for name in sorted(exempt):
        if name in results and name not in broken:
            problems.append(
                f"{name} parses as C++ now: delete its line from "
                f"{args.exempt.name}"
            )

    owners = ""
    if OWN in names_cxx and clang:
        fit = [n for n in names_cxx if n not in broken]
        seen = visible(clang, args.std, inc, fit)
        unfit, objects = owner_faults(compilers, args.std, inc, fit, seen)
        problems += unfit
        owners = f"; dp_own.hpp owns all {objects} objects with a destroy"

    passing = len(names_cxx) - len(broken)
    if problems:
        print(f"cxx-headers-check: FAIL ({len(problems)})")
        for p in problems:
            print(f"  {p}")
        return 1
    print(
        f"cxx-headers-check: OK -- {passing} of {len(names_cxx)} installed "
        f"headers parse as {args.std} under {' and '.join(compilers)}; "
        f"{len(broken)} exempt (the list only shrinks); {len(not_cxx)} "
        "not C++ headers (Python-only); every function a caller "
        f"links against has C linkage{owners}."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
