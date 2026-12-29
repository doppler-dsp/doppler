#!/usr/bin/env python3
"""Every name an installed header gives a C program starts with dp_ or DP_.

A program that writes ``#include <doppler/fir/fir_core.h>`` gets every macro,
type, tag, enum value and inline function in it, and C has one space for all
of them: a caller's own ``CF32`` then collides with ours.
``symbol-prefix-check`` holds what the library EXPORTS to the prefix; this
holds what the headers DECLARE (doppler#4099).

How the names are read
----------------------
**Declarations: clang's syntax tree**, not a pattern. One translation unit
that includes every installed header goes through ``-ast-dump=json``, and
what is read is what C puts at file scope: functions, variables, typedefs,
``struct`` / ``union`` / ``enum`` tags and enum values, also those written
inside a struct or made by a macro. A parameter, a field and a local are not
names a caller can collide with and are not read.

**Macros: every ``#define`` in the text**, in every ``#if`` branch. A
compiler reports only the branch it took, and a Windows caller takes another.
A macro a header takes back with ``#undef`` later still counts: it was
visible to the includes between.

**The branches the parse does not take** (another processor's, Windows',
another compiler's) are read as text, there being no Windows SDK here to
parse them against: functions by the lexer ``check_installed_headers.py``
reads declarations with, and types, tags, enum values and variables by
``unparsed``. A name that only a macro spells is not seen in such a branch,
and a tag is seen where it is defined or declared alone, not where it is
used: ``struct timespec *t`` and ``typedef struct timespec t`` name the
system's, and nothing in the text says so. So the answer is the same on every
machine but for those two: clang names them on a host that takes the branch.
A system's tag passes there as well, if its header is included. What only a
C++ compiler takes is not read: no C program gets it.

A ratchet
---------
``scripts/.unprefixed-names`` holds the names that lack the prefix today,
one a line with its kind and header. It can only shrink:

- a name without the prefix that is not on it fails;
- a name on it that is gone, renamed or moved fails, until ``--write`` has
  taken it off (``--write`` never adds a name);
- a name the merge base's list did not have fails (``--list-only``, which
  needs no compiler and runs on ``make lint``).

``KEPT`` is the other set: names that are not ours to spell, each with its
reason. An entry no header uses fails, so it cannot outlive its cause.

No clang is not a pass: the gate exits 1 and says it did not run.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from typing import TYPE_CHECKING, Any

import _gitbase
import check_installed_headers
from _c_source import strip_comments

if TYPE_CHECKING:
    from collections.abc import Iterator

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIST = ROOT / "scripts" / ".unprefixed-names"
GATE = "namespace-check"

#: What a name of ours looks like. Leading underscores are allowed: they
#: mark an internal name, and `_dp_x` collides with nobody.
_OURS = re.compile(r"_*(dp_|DP_)")

#: Names that are not doppler's to spell, and why.
KEPT = {
    **dict.fromkeys(
        [
            "CMPLXF",
            "I",
            "_Complex_I",
            "complex",
            "cabs",
            "cabsf",
            "carg",
            "cargf",
            "cexp",
            "cexpf",
            "cimag",
            "cimagf",
            "conj",
            "conjf",
            "creal",
            "crealf",
        ],
        "the C99 complex library, spelled for a compiler that lacks it",
    ),
    "DOPPLER_H": "just-makeit writes it, and it is the project's own name",
    "DOPPLER_CLIB_COMMON_H": "a guard that starts with the project's name",
    "M_PI": "POSIX's, defined where <math.h> leaves it out",
    "MAP_ANONYMOUS": "the system's, defined where only MAP_ANON exists",
    "SYS_memfd_create": "the kernel's, defined where libc leaves it out",
    "NOMINMAX": "the Windows SDK's switch, read by windows.h",
    "WIN32_LEAN_AND_MEAN": "the Windows SDK's switch, read by windows.h",
    "_WIN32_WINNT": "the Windows SDK's switch, read by windows.h",
}

#: just-makeit's own names, in the files it writes into the tree.
_JM = re.compile(r"_*(jm_|JM_)")

_DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)", re.M)
_KIND = {
    "FunctionDecl": "function",
    "VarDecl": "variable",
    "TypedefDecl": "type",
    "EnumDecl": "enum tag",
    "EnumConstantDecl": "enum value",
}


def macros(text: str) -> set[str]:
    r"""Every macro ``text`` defines, in every branch.

    >>> sorted(macros("/* #define A */\n#define B 1\n# define C(x) \\\n x"))
    ['B', 'C']
    """
    return set(_DEFINE.findall(strip_comments(text)))


def functions(text: str) -> set[str]:
    r"""Every function ``text`` declares or defines, in every branch.

    >>> sorted(
    ...     functions(
    ...         "#ifdef _WIN32\nstatic int a (int x)\n{ b (x); }\n"
    ...         "#else\nint c (void);\n#endif\n"
    ...     )
    ... )
    ['a', 'c']
    """
    lex = check_installed_headers
    code = lex._blank_preproc(strip_comments(text))
    out = set()
    for stmt, _ in [*lex._file_scope(code), *lex._file_scope_heads(code)]:
        m = lex._DECL.match(stmt)
        # A whole word: `DP_FN (x)` alone, a macro's use, is no declaration,
        # and the pattern would split it into a type and a name.
        if m and not re.match(r"\w", stmt[m.start("name") - 1]):
            out.add(m["name"])
    return out - lex._KEYWORDS


_DIRECTIVE = re.compile(r"[ \t]*#[ \t]*(\w+)(.*)")
_NOT_DEFINED = re.compile(r"!defined\(\w+\)")
_CPLUSPLUS = re.compile(r"\(*(?:defined\(__cplusplus\)|__cplusplus\b.*)")


def _condition(word: str, rest: str) -> str:
    """An ``#if`` line's condition, one spelling for each meaning we know."""
    if word in ("ifdef", "elifdef"):
        return f"defined({rest.split()[0]})" if rest.split() else ""
    if word in ("ifndef", "elifndef"):
        return f"!defined({rest.split()[0]})" if rest.split() else ""
    rest = re.sub(r"\bdefined\s*\(?\s*(\w+)\s*\)?", r"defined(\1)", rest)
    return re.sub(r"\s+", "", rest)


def _only_cplusplus(conds: list[str | None], arm: int) -> bool:
    """Whether only a C++ compiler takes this arm of a conditional.

    ``conds`` is each arm's condition, None for an ``#else``.
    """
    if "!defined(__cplusplus)" in conds[:arm]:
        return True
    cond = conds[arm]
    return cond is not None and all(
        any(_CPLUSPLUS.match(term) for term in way.split("&&"))
        for way in cond.split("||")
    )


def arms(text: str) -> Iterator[str]:
    r"""``text`` once for each ``#if`` arm, as a C compiler reads it.

    The arm's own conditionals are taken with it, and every other one takes
    its first arm, but the same condition is answered the same way all
    through one pass: a brace opened under it is closed under it.
    Preprocessor lines are gone, and so is what only C++ takes. Read
    together, the arms of one conditional are no C: two heads can share one
    body.

    >>> src = "#if A\nint a;\n#else\nint b;\n#endif\nint c;\n"
    >>> [" ".join(t.split()) for t in arms(src)]
    ['int a; int c;', 'int b; int c;']
    >>> src = "#ifdef A\na {\n#endif\nb;\n#ifndef A\nc;\n#else\n}\n#endif\n"
    >>> [" ".join(t.split()) for t in arms(src)]
    ['a { b; }', 'b; c;']
    >>> list(arms("#ifdef __cplusplus\nusing std::x;\n#endif"))
    ['']
    """
    # Each line with the arms it is inside, as (conditional, arm).
    lines: list[tuple[str, tuple[tuple[int, int], ...]]] = []
    conds: list[list[str | None]] = []
    stack: list[tuple[int, int]] = []
    opened: list[tuple[tuple[int, int], ...]] = []
    for ln in text.split("\n"):
        m = _DIRECTIVE.match(ln)
        if m is None:
            lines.append((ln, tuple(stack)))
            continue
        word = m[1]
        if word in ("if", "ifdef", "ifndef"):
            stack.append((len(conds), 0))
            conds.append([_condition(word, m[2])])
        elif word in ("elif", "else", "elifdef", "elifndef") and stack:
            cond, arm = stack[-1]
            stack[-1] = (cond, arm + 1)
            conds[cond].append(
                None if word == "else" else _condition(word, m[2])
            )
        elif word == "endif" and stack:
            stack.pop()
            continue
        else:
            continue
        opened.append(tuple(stack))

    def side(cond: int, arm: int) -> tuple[str, int, bool]:
        """An arm as (condition, answer, whether later answers take it too).

        `#ifndef A` is `#ifdef A` with its arms the other way round.
        """
        all_ = conds[cond]
        first = all_[0] or ""
        if _NOT_DEFINED.fullmatch(first) and all_[1:] in ([], [None]):
            return first[1:], 1 - arm, arm == 0
        return first, arm, all_[arm] is None

    def for_c(inside: tuple[tuple[int, int], ...]) -> bool:
        return not any(_only_cplusplus(conds[c], a) for c, a in inside)

    kept = [
        (ln, [side(*at) for at in inside])
        for ln, inside in lines
        if for_c(inside)
    ]
    paths = [
        [side(*at) for at in inside] for inside in opened if for_c(inside)
    ]
    usual: dict[str, int] = {}
    for path in paths:
        for cond, answer, _ in path:
            usual.setdefault(cond, answer)
    seen = set()
    for path in [[], *paths]:
        take = usual | {cond: answer for cond, answer, _ in path}
        one = "\n".join(
            ln
            for ln, inside in kept
            if all(
                take[cond] == answer or (rest and take[cond] > answer)
                for cond, answer, rest in inside
            )
        )
        if one not in seen:
            seen.add(one)
            yield one


_TOKEN = re.compile(
    r"""(?:L|u8?|U)?"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|\w+|\S""", re.S
)
_WORD = re.compile(r"[A-Za-z_]\w*\Z")
_CLOSE = {"(": ")", "[": "]", "{": "}"}
#: `NAME (...)` that says something about a declaration and names nothing.
_ASIDE = re.compile(
    r"__attribute__|__declspec|__asm__|__asm|asm|_Alignas|_Static_assert"
    r"|static_assert|_Pragma|__pragma|[A-Z_][A-Z0-9_]*"
)
#: What a declaration may hold and none may be called.
_C_WORDS = frozenset(
    re.findall(
        r"\w+",
        """
        auto bool break case char const continue default do double else enum
        extern float for goto if inline int long register restrict return
        short signed sizeof static struct switch typedef union unsigned void
        volatile while _Atomic _Bool _Complex _Noreturn _Thread_local
        __inline __inline__ __restrict __extension__ __volatile__ __const
        """,
    )
)


def _past(toks: list[str], i: int) -> int:
    """The index after the bracket that closes the one at ``i``."""
    shut, depth = _CLOSE[toks[i]], 0
    for j in range(i, len(toks)):
        if toks[j] == toks[i]:
            depth += 1
        elif toks[j] == shut:
            depth -= 1
            if depth == 0:
                return j + 1
    return len(toks)


def _split(toks: list[str]) -> list[list[str]]:
    """``toks`` at its commas, those in brackets left alone."""
    out: list[list[str]] = [[]]
    i = 0
    while i < len(toks):
        j = _past(toks, i) if toks[i] in _CLOSE else i + 1
        if toks[i] == ",":
            out.append([])
        else:
            out[-1] += toks[i:j]
        i = j
    return out


def _pointer(toks: list[str], i: int) -> int:
    """Where the ``*`` is if the ``(`` at ``i`` opens a pointer's name, or 0.

    `(*name) (...)` and `(WINAPI *name) (...)`, a pointer to a function or an
    array. A list of parameters has no bracket after it.
    """
    end = _past(toks, i)
    if "*" in toks[i:end] and toks[end : end + 1] in (["("], ["["]):
        return toks.index("*", i)
    return 0


def _declared(part: list[str]) -> str | None:
    """The name one declarator declares; None for a function, or for none."""
    if "=" in part:
        part = part[: part.index("=")]
    name = None
    i = 0
    while i < len(part):
        if part[i] == "(":
            if star := _pointer(part, i):
                return _declared(part[star : _past(part, i) - 1])
            break
        if part[i] == "[" or part[i] == ":":
            break
        if _WORD.match(part[i]) and part[i] not in _C_WORDS:
            name = part[i]
        i += 1
    return name


def _statement(toks: list[str], tag: bool) -> set[tuple[str, str]]:
    """What one file-scope declaration without its bodies declares.

    ``tag`` says it opens with a ``struct``, ``union`` or ``enum``, whose own
    name is then no declarator.
    """
    typedef = "typedef" in toks
    kind = "type" if typedef else "variable"
    out = set()
    for k, part in enumerate(_split(toks)):
        name = _declared(part)
        if name is None:
            continue
        call = part.index(name) + 1
        if not typedef and part[call : call + 1] == ["("]:
            continue  # a function: functions() has it
        # The first has the type before it, `T name`; a lone word is a type
        # or a macro's use.
        words = [t for t in part[: part.index(name)] if _WORD.match(t)]
        if k or tag or set(words) - {"typedef", "extern", "static", "const"}:
            out.add((name, kind))
    return out


def _read(toks: list[str], scope: bool) -> set[tuple[str, str]]:
    """The names ``toks`` puts at file scope.

    ``scope`` is False inside a ``struct``, where tags and enum values still
    are file scope and members are not.
    """
    out: set[tuple[str, str]] = set()
    stmt: list[str] = []
    tag = False
    i = 0
    while i < len(toks):
        t = toks[i]
        if t in ("struct", "union", "enum"):
            i += 1
            while i < len(toks) and _ASIDE.fullmatch(toks[i]):
                if toks[i + 1 : i + 2] != ["("]:
                    break
                i = _past(toks, i + 1)
            name = None
            if i < len(toks) and _WORD.match(toks[i]):
                name = toks[i]
                i += 1
            here = toks[i : i + 1]
            # Defined, or declared alone. `typedef struct X t;` is a use: the
            # text does not say whether X is the system's.
            if name and (here == ["{"] or (not stmt and here == [";"])):
                out.add((name, f"{t} tag"))
            if here == ["{"]:
                end = _past(toks, i)
                body = toks[i + 1 : end - 1]
                if t == "enum":
                    out |= {
                        (part[0], "enum value")
                        for part in _split(body)
                        if part and _WORD.match(part[0])
                    }
                else:
                    out |= _read(body, False)
                i = end
            tag = True
        elif t == ";":
            if scope:
                out |= _statement(stmt, tag)
            stmt, tag = [], False
            i += 1
        elif t == "{":
            end = _past(toks, i)
            if "=" not in stmt:  # a function's body, not an initializer
                stmt, tag = [], False
            i = end
        elif (
            _ASIDE.fullmatch(t)
            and toks[i + 1 : i + 2] == ["("]
            and not _pointer(toks, i + 1)
        ):
            i = _past(toks, i + 1)
        elif t == "}":
            stmt, tag = [], False
            i += 1
        else:
            stmt.append(t)
            i += 1
    return out


def unparsed(text: str) -> set[tuple[str, str]]:
    r"""Every type, tag, enum value and variable ``text`` declares.

    In every ``#if`` branch, from the text alone.

    >>> src = "#ifdef _WIN32\ntypedef struct a { struct b *x; } c;\n#endif\n"
    >>> sorted(unparsed(src))
    [('a', 'struct tag'), ('c', 'type')]
    >>> sorted(unparsed("enum { D = 1, E }; extern int f[2], g (int h);"))
    [('D', 'enum value'), ('E', 'enum value'), ('f', 'variable')]
    """
    out = set()
    # Joined before the comments go: one inside a macro spans its lines, and
    # takes the backslashes that make them one with it.
    for arm in arms(strip_comments(text.replace("\\\n", " "))):
        out |= _read(_TOKEN.findall(arm), True)
    return out


def _elements(text: str) -> Iterator[dict[str, Any]]:
    """The translation unit's declarations, decoded one at a time.

    The dump is some 200 MB, nearly all of it compiler intrinsics. Decoded
    whole it is gigabytes of objects.
    """
    dec = json.JSONDecoder()
    i = text.index('"inner": [') + len('"inner": [')
    while True:
        while text[i] in " \n\r\t,":
            i += 1
        if text[i] == "]":
            return
        node, i = dec.raw_decode(text, i)
        yield node


class _Reader:
    """Walks declarations in dump order, tracking the file each is in.

    clang writes ``file`` only where it differs from the last location it
    wrote, so every location has to be passed, in order, to know one.
    """

    def __init__(self) -> None:
        self.file = ""
        self.found: list[tuple[str, str, str]] = []

    def _place(self, loc: dict[str, Any]) -> str:
        """The file of ``loc``: where a macro was used, not where defined."""
        if "spellingLoc" in loc or "expansionLoc" in loc:
            where = self.file
            for key, sub in loc.items():
                if isinstance(sub, dict):
                    got = self._place(sub)
                    if key == "expansionLoc":
                        where = got
            return where
        if "file" in loc:
            self.file = loc["file"]
        # `includedFrom` names a file too, and is not a location.
        return self.file

    def walk(self, node: dict[str, Any], scope: bool) -> None:
        """Record ``node`` if it is at file scope, then what is inside it."""
        where = ""
        kind = node.get("kind", "")
        for key, val in node.items():
            if key == "loc":
                where = self._place(val)
            elif key == "range":
                self._place(val.get("begin", {}))
                self._place(val.get("end", {}))
            elif key == "inner":
                # Tags and enum values in a struct or an enum are file
                # scope in C; nothing in a function is.
                inside = scope and kind in (
                    "RecordDecl",
                    "EnumDecl",
                    "LinkageSpecDecl",
                )
                for child in val:
                    if child:
                        self.walk(child, inside)
        name = node.get("name")
        if not (scope and name) or node.get("isImplicit"):
            return
        what = _KIND.get(kind)
        if kind == "RecordDecl":
            what = f"{node.get('tagUsed', 'struct')} tag"
        if what:
            self.found.append((name, what, where))


def under(path: str, root: str) -> str | None:
    r"""``path`` below ``root``, with ``/``; None if it is not there.

    On Windows clang writes the ``-I`` folder as it was given and joins the
    include's own path with ``/``, so one path has both separators.

    >>> under("/t/inc/doppler/a/a.h", "/t/inc")
    'doppler/a/a.h'
    >>> under(r"C:\t\inc/doppler/a\a.h", r"C:\t\inc")
    'doppler/a/a.h'
    >>> under("/t/include/a.h", "/t/inc")
    """
    top = root.replace("\\", "/").rstrip("/") + "/"
    path = path.replace("\\", "/")
    return path[len(top) :] if path.startswith(top) else None


def has_code(text: str) -> bool:
    r"""Does a header hold anything but comments and preprocessor lines?

    >>> has_code("/* int a; */\n#define B 1\n"), has_code("int a;\n")
    (False, True)
    """
    blank = check_installed_headers._blank_preproc
    return bool(blank(strip_comments(text)).strip())


def placed(
    found: list[tuple[str, str, str]], root: str, texts: list[str]
) -> set[tuple[str, str, str]]:
    """What of ``found`` is in the headers under ``root``, by header.

    Raises ``RuntimeError`` when that is nothing though the headers have
    code: then the paths did not match, and no name was looked at.
    """
    out = {
        (n, k, rel) for n, k, f in found if (rel := under(f, root)) is not None
    }
    if not out and any(map(has_code, texts)):
        raise RuntimeError(
            "clang declared no name in the installed headers, and they have "
            f"code\n    looked under {root}, saw "
            f"{sorted({f for _, _, f in found})[:3]}"
        )
    return out


def declarations(
    clang: str, names: list[str], root: pathlib.Path
) -> set[tuple[str, str, str]]:
    """``{(name, kind, header)}`` at file scope of the headers ``names``.

    Raises ``RuntimeError`` with the compiler's first errors when the
    headers do not parse: a tree with an error in it is missing names. And
    when no declaration is found in them: see ``placed``.
    """
    cmd = [clang, "-x", "c", "-std=gnu11", "-D_GNU_SOURCE"]
    cmd += ["-fsyntax-only", f"-I{root}"]
    cmd += ["-Xclang", "-ast-dump=json"]
    proc = subprocess.run(
        [*cmd, "-"],
        input="".join(f'#include "{n}"\n' for n in names),
        capture_output=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if proc.returncode != 0:
        errs = [ln for ln in proc.stderr.splitlines() if "error" in ln]
        said = "\n    ".join(errs[:5] or [proc.stderr[:500]])
        raise RuntimeError(f"the installed headers do not parse\n    {said}")
    reader = _Reader()
    for node in _elements(proc.stdout):
        reader.walk(node, True)
    texts = [(root / n).read_text(encoding="utf-8") for n in names]
    return placed(reader.found, str(root), texts)


def staged(inc: pathlib.Path, dest: pathlib.Path) -> list[str]:
    """Copy the installed headers of ``inc`` into ``dest``; their names.

    A copy, so the parse sees what a caller has and nothing else: a private
    header a public one includes is then a missing file. ``version.h.in``
    becomes the ``version.h`` CMake writes. Python-only headers need
    Python.h, so they are read for macros and functions, not parsed.
    """
    names = []
    for src in check_installed_headers.headers(inc):
        name = src.relative_to(inc).as_posix()
        text = src.read_text(encoding="utf-8", errors="replace")
        if name.endswith(".in"):
            name = name[: -len(".in")]
        out = dest / name
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, encoding="utf-8")
        names.append(name)
    return names


def collect(
    clang: str, inc: pathlib.Path
) -> tuple[dict[str, tuple[str, str]], int]:
    """``{name: (kind, header)}`` over every installed header, and how many."""
    out: dict[str, tuple[str, str]] = {}
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp).resolve()
        names = staged(inc, root)
        plain = []
        for name in names:
            text = (root / name).read_text(encoding="utf-8")
            if "<Python.h>" not in strip_comments(text):
                plain.append(name)
            for m in sorted(macros(text)):
                out.setdefault(m, ("macro", name))
        for name, kind, header in sorted(declarations(clang, plain, root)):
            out.setdefault(name, (kind, header))
        for name in names:
            text = (root / name).read_text(encoding="utf-8")
            for fn in sorted(functions(text)):
                out.setdefault(fn, ("function", name))
            for other, kind in sorted(unparsed(text)):
                out.setdefault(other, (kind, name))
    return out, len(names)


def parse_list(text: str) -> dict[str, tuple[str, str]]:
    """The list's ``{name: (kind, header)}``.

    >>> parse_list("# why\\n\\nCF32  # enum value, wfm/a.h\\n")
    {'CF32': ('enum value', 'wfm/a.h')}
    """
    out = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        name, _, rest = line.partition("#")
        kind, _, header = rest.strip().rpartition(", ")
        out[name.strip()] = (kind, header)
    return out


HEAD = """\
# Names an installed header gives a C program without the dp_ / DP_ prefix.
#
# Read by scripts/check_namespace.py (`make namespace-check`), and the rule
# is there. This list only shrinks: `make namespace-shrink` takes off what
# has been renamed, and nothing adds a line. Its correct length is zero
# (doppler#4099).
"""


def render(entries: dict[str, tuple[str, str]]) -> str:
    """The list file for ``entries``, by header and then name."""
    rows = sorted(entries.items(), key=lambda e: (e[1][1], e[0]))
    return HEAD + "".join(f"{n}  # {k}, {h}\n" for n, (k, h) in rows)


def grown(path: pathlib.Path, base: str) -> list[str]:
    """The names the list has gained since the merge base with ``base``."""
    root = path.resolve().parent.parent
    if not _gitbase.in_git_repo(root):
        return []
    return _gitbase.added_since_base(
        root,
        base,
        path.resolve().relative_to(root).as_posix(),
        parse_list(path.read_text(encoding="utf-8")),
        parse_list,
        since="scripts/check_namespace.py",
    )


def main(argv: list[str] | None = None) -> int:
    """Judge the tree; 0 only when it and the list agree."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--inc", type=pathlib.Path, default=ROOT / "native/inc")
    ap.add_argument("--list", type=pathlib.Path, default=LIST)
    ap.add_argument("--clang", default="clang")
    ap.add_argument("--base", default=_gitbase.DEFAULT_REF)
    ap.add_argument(
        "--list-only",
        action="store_true",
        help="only ask whether the list grew; needs no compiler",
    )
    ap.add_argument(
        "--write",
        action="store_true",
        help="take names that are gone off the list; adds none",
    )
    ap.add_argument(
        "--print", action="store_true", help="print every name found, as CSV"
    )
    args = ap.parse_args(argv)

    if args.list_only:
        try:
            added = grown(args.list, args.base)
        except _gitbase.BaseUnreadableError:
            print(
                f"{GATE}: base ref {args.base!r} does not resolve, so the "
                "list has not been checked. Fetch it."
            )
            return 1
        for name in added:
            print(
                f"{GATE}: `{name}` was ADDED to {args.list.name}, which only "
                "shrinks: give the name its dp_ / DP_ prefix"
            )
        if not added:
            print(f"{GATE}: OK -- {args.list.name} has not grown")
        return 1 if added else 0

    if shutil.which(args.clang) is None:
        print(
            f"{GATE}: no {args.clang} on PATH -- this gate has not run, so "
            "it has not passed."
        )
        return 1
    try:
        found, n_headers = collect(args.clang, args.inc.resolve())
    except RuntimeError as e:
        print(f"{GATE}: FAIL -- {e}")
        return 1
    if not n_headers or not found:
        print(f"{GATE}: no names under {args.inc} -- nothing ran.")
        return 1
    if args.print:
        print("name,kind,header")
        for name, (kind, header) in sorted(found.items()):
            print(f"{name},{kind},{header}")
        return 0

    bare = {
        n: w
        for n, w in found.items()
        if not (_OURS.match(n) or _JM.match(n) or n in KEPT)
    }
    listed = parse_list(args.list.read_text(encoding="utf-8"))
    if args.write:
        listed = {n: bare[n] for n in listed if n in bare}
        args.list.write_text(render(listed), encoding="utf-8")

    problems = [
        f"{header}: {kind} `{name}` has no dp_ / DP_ prefix"
        for name, (kind, header) in sorted(bare.items())
        if name not in listed
    ]
    for name, (kind, header) in sorted(listed.items()):
        if name not in bare:
            problems.append(
                f"{args.list.name}: `{name}` is no longer an unprefixed "
                "name: run `make namespace-shrink`"
            )
        elif bare[name] != (kind, header):
            problems.append(
                f"{args.list.name}: `{name}` is a {bare[name][0]} in "
                f"{bare[name][1]} now: run `make namespace-shrink`"
            )
    problems += [
        f"KEPT in {pathlib.Path(__file__).name} names `{n}`, which no "
        "installed header defines: take it out"
        for n in sorted(set(KEPT) - set(found))
    ]
    if problems:
        print(f"{GATE}: FAIL ({len(problems)})")
        for p in problems:
            print(f"  {p}")
        return 1
    ours = sum(1 for n in found if _OURS.match(n))
    print(
        f"{GATE}: OK -- {n_headers} installed headers, {ours} names with the "
        f"prefix; {len(bare)} without it, all listed (the list only "
        "shrinks)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
