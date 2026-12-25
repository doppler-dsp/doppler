#!/usr/bin/env python3
r"""Give the public C names their ``dp_`` / ``DP_`` prefix (doppler#4099).

One table, ``old new`` a line (``prefix-names.txt`` beside this file),
applied to a tree: this repository's, or a program that calls the library.

    python3 scripts/rename_prefix.py ~/my-program            # dry run
    python3 scripts/rename_prefix.py ~/my-program --write
    python3 scripts/rename_prefix.py --write                 # this repository

What is changed, by kind of file
--------------------------------
Names are matched as whole words.

- **C and C++** (``.c .h .cpp .hpp``, and their ``.in``): names in code and
  in comments. The text of a string literal is never touched: it is data,
  and the library has to build to the same bytes. Nor is the path of an
  ``#include``: no file is renamed.
- **Python**: comments and strings, never code: its own names do not change.
  A docstring that names a C function follows it.
- **Rust**: comments only. A string is data there, as in C.
- **Everything else** (Markdown, TOML, CMake, make, shell, YAML): the whole
  text.

Outside C code a backslash and the letter after it are no part of a name, so
the pattern ``\bCF32_X`` in a Python string is found.

A family's start is changed like a name, wherever text is: ``WFM_STAGE_*``,
``WFM_STAGE_{x}``, ``WFM_STAGE_([A-Z]+)``. That is done where every name with
that start in the tree's C and Python code is in the table, and left to read
where one is not (``det_*`` is also Python's).

Some names are words for something else too, and change only in C code and in
a Markdown block fenced ``c`` or ``cpp``: ``CF32`` and its nine siblings
(``FORMATS``), which name the sample format in prose and on the wire; a name
that is also a file's or a folder's, as the struct tag ``wfm_plan`` is the
module's and its header's; and ``C_ONLY``, which change in C comments as well.

``EDITS`` holds the few places in this repository that no rule reaches.

What it leaves for a person
---------------------------
Printed under "READ THESE", and not changed: a name, or a family's start, in
a C or Rust string; a name in Python or Rust code; a name in a manifest that
is also a word for something else; a start other names share; and a macro that
pastes a name together (``RC_STAGE_##x``), which no search for the whole name
finds.

It refuses to write when a new name is already a word in the tree, or when
two old names meet in one: those need a decision first. ``--except NAME``
leaves a name for later.

A file keeps its own line endings, and its byte order mark if it has one. A
file of a kind above that is not UTF-8 is not changed, and is listed too.

Vendored code and build output are not read. In this repository neither are
generated files (``docs/c-api``, ``cmake/public-symbols.txt``), the changelog
and archived pages; regenerate the generated ones after. A second run changes
nothing.
"""

from __future__ import annotations

import argparse
import io
import pathlib
import re
import subprocess
import sys
import tokenize

ROOT = pathlib.Path(__file__).resolve().parent.parent
TABLE = pathlib.Path(__file__).resolve().with_name("prefix-names.txt")

#: The sample formats, whose names are words of prose too.
FORMATS = frozenset(f"{a}{b}" for a in ("CF", "SF") for b in (32, 64)) | {
    f"{a}{b}" for a in ("CI", "SI") for b in (8, 16, 32)
}

#: Not rewritten: generated, historical, vendored, or about the old names.
SKIP = re.compile(r"(^|/)(vendor|build|\.git|\.venv|node_modules)/")
#: And in this repository: records of what was, what is generated, and the
#: files whose subject is the old names.
SKIP_HERE = re.compile(
    r"(^|/)archive/"
    r"|^docs/c-api/|^cmake/public-symbols\.txt$|^CHANGELOG\.md$"
    r"|^changelog\.d/|^release-waivers/|^benchmarks/"
    r"|^docs/dev/issue(s\.md|-tiers\.toml)$|^docs/benchmarks\.md$"
    r"|^docs/guide/c-names\.md$"
    r"|^scripts/(\.unprefixed-names|\.retired-names"
    r"|check_namespace\.py|check_ccsds_isolation\.py"
    r"|check_symbol_prefix\.py|codemod_.*)$"
    r"|^src/doppler/tests/test_(namespace|rename_prefix)_gate\.py$"
)
_C = (".c", ".h", ".cpp", ".hpp", ".cc", ".hh", ".cxx")
#: With C's, the kinds of file that are text whatever their encoding.
_OTHER = (".py", ".pyi", ".rs", ".md", ".toml", ".cmake", "CMakeLists.txt")
_WORD = re.compile(r"[A-Za-z_]\w*")
#: An escape, a family's start, or a word; what each is worth is `_sub`'s.
_TEXT = re.compile(
    r"\\[A-Za-z]|(?P<start>[A-Za-z_]\w*_)(?=[*{(\[<%]|\.\.\.)"
    r"|(?P<word>[A-Za-z_]\w*)"
)

#: Also an environment variable's, a build argument's and a Python
#: constant's name: the C macro alone changes.
C_ONLY = frozenset({"DOPPLER_VERSION", "CIC_N"})

#: Also a header's and a folder's name, in a tree that has neither.
PATHS = frozenset({"wfm_plan"})

#: ``{file: [(old, new)]}``, literal, each there exactly as often as stated.
EDITS: dict[str, list[tuple[str, str, int]]] = {
    "scripts/gen_wfm_defaults.py": [
        (" wfm_{kind}_t", " dp_wfm_{kind}_t", 1),
        ("`wfm_{kind}_t", "`dp_wfm_{kind}_t", 1),
        # The family is shared: `WFM_JSON_PATH_MAX` is private to a .c file.
        ("  WFM_JSON_{name}", "  DP_WFM_JSON_{name}", 1),
    ],
    # The family is shared: `ASYNC_DSSS_RX_STATE` is a Python name.
    "docs/design/async-dsss-receiver-measurements/record_415.py": [
        ('r"\\n  ASYNC_DSSS_RX_(', 'r"\\n  DP_ASYNC_DSSS_RX_(', 1),
    ],
    "docs/dev/release.md": [
        ("returns `DOPPLER_VERSION`", "returns `DP_DOPPLER_VERSION`", 1),
    ],
    "native/src/wfmcompose/CMakeLists.txt": [
        ("version.h (DOPPLER_VERSION ", "version.h (DP_DOPPLER_VERSION ", 1),
    ],
}
#: C, cut into comments, string and character literals, and the rest.
_C_PARTS = re.compile(
    r"(?P<comment>/\*.*?\*/|//(?:\\\r?\n|[^\n])*)"
    r"|(?P<path>^[ \t]*\#[ \t]*include[ \t]*[<\"][^>\"\n]*[>\"])"
    r"|(?P<string>\"(?:\\\r\n|\\.|[^\"\\\n])*\""
    r"|'(?:\\\r\n|\\.|[^'\\\n])*')",
    re.S | re.M,
)
_RUST_PARTS = re.compile(
    r"(?P<comment>/\*.*?\*/|//[^\n]*)|(?P<string>\"(?:\\.|[^\"\\])*\")", re.S
)
_FENCE = re.compile(r"^( *)(```+)([^\n`]*)\n(.*?)^\1\2 *\r?$", re.M | re.S)
#: One pasted name, whole: `RC_STAGE_##x`, or `pfx##_step`.
_PASTE = re.compile(r"\w+(?:[ \t]*##[ \t]*\w+)+")


class Tree:
    """The rename over one tree: what changes, and what is left to read."""

    def __init__(self, table: dict[str, str], texts: dict[str, str]) -> None:
        self.table = table
        folders = {
            part.split(".")[0] for path in texts for part in path.split("/")
        }
        #: The names that are words for something else as well.
        self.also = (FORMATS | C_ONLY | PATHS | folders) & set(table)
        self.plain = {k: v for k, v in table.items() if k not in self.also}
        self.comment = {
            k: v for k, v in table.items() if k in self.plain or k in C_ONLY
        }
        self.starts = self._starts(texts)
        self.used: dict[str, int] = dict.fromkeys(table, 0)
        self.read: list[str] = []
        self.name = ""
        #: A file `make jm-apply` writes again, so nobody has to read it.
        self.generated = False

    def _starts(self, texts: dict[str, str]) -> dict[str, str]:
        """A family's start and its new one; the start itself if unsure.

        Sure is: every name in C or Python code that starts so is in the
        table, and each of them gets the same letters in front.
        """
        words: set[str] = set()
        for name, text in texts.items():
            base = name.removesuffix(".in")
            if base.endswith(_C):
                words.update(_WORD.findall(_C_PARTS.sub(" ", text)))
            elif base.endswith((".py", ".pyi")):
                words.update(
                    t.string
                    for t in tokenize.generate_tokens(
                        io.StringIO(text).readline
                    )
                    if t.type == tokenize.NAME
                )
        out: dict[str, str] = {}
        for name in self.table:
            for i, ch in enumerate(name):
                if ch == "_" and i + 1 < len(name):
                    out.setdefault(name[: i + 1], "")
        for start in out:
            rest = [w for w in words if w.startswith(start) and w != start]
            # A word that is itself a start (`WFM_STAGE_`) proves nothing.
            rest = [w for w in rest if not w.endswith("_") or w in self.table]
            front = {
                new.removesuffix(w) if new.endswith(w) else ""
                for w in rest
                for new in [self.table.get(w, "")]
            }
            sure = len(front) == 1 and "" not in front
            out[start] = (front.pop() if sure else "") + start
        return out

    def _code(self, text: str) -> str:
        """C code: every name of the table, and nothing else."""

        def one(m: re.Match[str]) -> str:
            new = self.table.get(m[0])
            if new is None:
                return m[0]
            self.used[m[0]] += 1
            return new

        return _WORD.sub(one, text)

    def _sub(self, text: str, table: dict[str, str], line: int = 1) -> str:
        """Text: the names of ``table``, and the starts of families."""

        def one(m: re.Match[str]) -> str:
            word = m["word"] or m["start"]
            if word in table:
                self.used[word] += 1
                return table[word]
            if m["start"] in self.starts:
                new = self.starts[m["start"]]
                if new == m["start"]:
                    at = line + text.count("\n", 0, m.start())
                    self.read.append(
                        f"{self.name}:{at}: a family with names of others: "
                        f"{text[m.start() : m.end() + 1]}"
                    )
                return new
            return m[0]

        return _TEXT.sub(one, text)

    def _leave(self, text: str, line: int, why: str) -> None:
        if self.generated:
            return
        for m in _TEXT.finditer(text):
            what = m["word"] or m["start"]
            if what in self.table or m["start"] in self.starts:
                at = line + text.count("\n", 0, m.start())
                if m["start"]:
                    what += text[m.end()]
                self.read.append(f"{self.name}:{at}: {why}: {what}")

    def c(self, text: str) -> str:
        """C: code by the whole table, comments without the formats."""
        out, at = [], 0
        for m in _C_PARTS.finditer(text):
            out.append(self._code(text[at : m.start()]))
            if m["comment"]:
                line = text.count("\n", 0, m.start()) + 1
                out.append(self._sub(m[0], self.comment, line))
            elif m["path"]:
                out.append(m[0])
            else:
                self._leave(
                    m[0], text.count("\n", 0, m.start()) + 1, "C string"
                )
                out.append(m[0])
            at = m.end()
        out.append(self._code(text[at:]))
        for m in _PASTE.finditer(text):
            first, *_, last = re.split(r"[ \t]*##[ \t]*", m[0])
            # A first part ending in `_` is the name's own start; any other
            # is taken for a parameter, and then the end is what is known.
            if first.endswith("_"):
                hit = [n for n in self.table if n.startswith(first)]
            else:
                hit = [n for n in self.table if n.endswith(last)]
                hit = hit if last.startswith("_") and last != "_t" else []
            if hit:
                at = text.count("\n", 0, m.start()) + 1
                self.read.append(
                    f"{self.name}:{at}: pasted name: {m[0]} may build {hit[0]}"
                )
        return "".join(out)

    def rust(self, text: str) -> str:
        """Rust: comments change; code and strings are left to read."""
        out, at = [], 0
        for m in [*_RUST_PARTS.finditer(text), None]:
            end = m.start() if m else len(text)
            self._leave(text[at:end], text.count("\n", 0, at) + 1, "Rust code")
            out.append(text[at:end])
            if m:
                line = text.count("\n", 0, m.start()) + 1
                if m["comment"]:
                    out.append(self._sub(m[0], self.plain, line))
                else:
                    self._leave(m[0], line, "Rust string")
                    out.append(m[0])
                at = m.end()
        return "".join(out)

    def python(self, text: str) -> str:
        """Python: comments and strings change, code is left to read."""
        # As the tokenizer counts them: splitlines() also cuts at a form feed.
        lines = re.findall(r"[^\n]*\n|[^\n]+", text)
        start = [0]
        for ln in lines:
            start.append(start[-1] + len(ln))
        kinds = {tokenize.COMMENT, tokenize.STRING}
        # Python 3.12 cuts an f-string in parts; before it is one STRING.
        part = getattr(tokenize, "FSTRING_MIDDLE", None)
        if part is not None:
            kinds.add(part)
        out, at = [], 0
        for tok in tokenize.generate_tokens(io.StringIO(text).readline):
            if tok.type not in kinds:
                if tok.type == tokenize.NAME and tok.string in self.table:
                    self.read.append(
                        f"{self.name}:{tok.start[0]}: Python code: "
                        f"{tok.string}"
                    )
                continue
            a = start[tok.start[0] - 1] + tok.start[1]
            b = start[tok.end[0] - 1] + tok.end[1]
            # A part ends before its `{`, which is what tells a family's
            # start: the part is read with it and written without it.
            more = 1 if tok.type == part else 0
            got = self._sub(text[a : b + more], self.plain, tok.start[0])
            out += [text[at:a], got[: len(got) - more]]
            at = b
        return "".join([*out, text[at:]])

    def markdown(self, text: str) -> str:
        """Prose without the names of other things; a C fence as C."""
        out, at = [], 0

        def prose(a: int, b: int) -> str:
            return self._sub(text[a:b], self.plain, text.count("\n", 0, a) + 1)

        for m in _FENCE.finditer(text):
            out.append(prose(at, m.start(4)))
            lang = re.match(r"\w*", m[3].strip())
            code = lang and lang[0] in ("c", "cpp", "C")
            out.append(self.c(m[4]) if code else prose(m.start(4), m.end(4)))
            at = m.end(4)
        return "".join([*out, prose(at, len(text))])

    def file(self, name: str, text: str) -> str:
        """``text`` of the file ``name``, renamed."""
        self.name = name
        self.generated = "jm:generated" in text[:2000]
        base = name.removesuffix(".in")
        if base.endswith(_C):
            return self.c(text)
        if base.endswith((".py", ".pyi")):
            return self.python(text)
        if base.endswith(".rs"):
            return self.rust(text)
        if base.endswith(".md"):
            return self.markdown(text)
        if base.endswith(".toml"):
            for n, ln in enumerate(text.splitlines(), 1):
                self.read += [
                    f"{name}:{n}: may be the C name: {w}"
                    for w in _WORD.findall(ln)
                    if w in self.also and w in self.table
                ]
        return self._sub(text, self.plain)


def read_table(text: str) -> dict[str, str]:
    """``{old: new}`` from ``old new`` lines; ``#`` starts a comment."""
    out = {}
    for raw in text.splitlines():
        parts = raw.partition("#")[0].split()
        if not parts:
            continue
        if len(parts) != 2:
            raise SystemExit(f"rename_prefix: not `old new`: {raw!r}")
        out[parts[0]] = parts[1]
    return out


def is_doppler(root: pathlib.Path) -> bool:
    """Is ``root`` this repository, and not a program that has the script?"""
    return root == ROOT and (root / "native/inc/doppler").is_dir()


def files(root: pathlib.Path) -> list[str]:
    """The tracked files of ``root``, or all of them where git has none."""
    git = subprocess.run(
        ["git", "ls-files", "-z", "--", "."],
        cwd=root,
        capture_output=True,
        encoding="utf-8",
        errors="surrogateescape",
    )
    if git.returncode == 0 and git.stdout:
        names = git.stdout.split("\0")
    else:
        names = [
            p.relative_to(root).as_posix()
            for p in sorted(root.rglob("*"))
            if p.is_file()
        ]
    own = {TABLE, TABLE.with_name("rename_prefix.py")}
    names = [n for n in names if n and not SKIP.search(n)]
    names = [n for n in names if root / n not in own]
    if is_doppler(root):
        names = [n for n in names if not SKIP_HERE.search(n)]
    return names


def main(argv: list[str] | None = None) -> int:
    """Rename, or say what a rename would do. 1 when it must not."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("root", nargs="?", type=pathlib.Path, default=ROOT)
    ap.add_argument("--table", type=pathlib.Path, default=TABLE)
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--except", dest="skip", action="append", default=[])
    args = ap.parse_args(argv)
    table = read_table(args.table.read_text(encoding="utf-8"))
    for name in args.skip:
        table.pop(name, None)

    # A shell expands `~`; cmd and PowerShell pass it on.
    root = args.root.expanduser().resolve()
    if not root.is_dir():
        print(f"rename_prefix: no such folder: {root}")
        return 1
    texts: dict[str, str] = {}
    marked: set[str] = set()
    unread: list[str] = []
    for name in files(root):
        path = root / name
        if path.is_symlink() or not path.is_file():
            continue
        try:
            with path.open(encoding="utf-8", newline="") as f:
                text = f.read()
        except UnicodeDecodeError:
            # Else an image or a capture.
            if name.removesuffix(".in").endswith((*_C, *_OTHER)):
                unread.append(f"{name}: not UTF-8, so nothing in it changed")
            continue
        # Windows' byte order mark would hide what the first line starts with.
        if text.startswith("\ufeff"):
            marked.add(name)
        texts[name] = text.removeprefix("\ufeff")

    if len(set(table.values())) != len(table):
        print("rename_prefix: two old names meet in one new name")
        return 1
    if not table:
        print("rename_prefix: the table is empty")
        return 1
    tree = Tree(table, texts)
    tree.read += unread
    done = {name: tree.file(name, text) for name, text in texts.items()}
    if is_doppler(root):
        for name, edits in EDITS.items():
            for old, new, n in edits:
                if new in done[name]:
                    continue
                if done[name].count(old) != n:
                    print(f"rename_prefix: {name}: not {n} time(s): {old!r}")
                    return 1
                done[name] = done[name].replace(old, new)
    # A new name is taken when it is in the tree while its old one still has
    # places to change. Where the rename is done, the old one has none.
    clash = {}
    old_of = {new: old for old, new in table.items()}
    for name, text in texts.items():
        for w in _WORD.findall(text):
            if w in old_of and tree.used[old_of[w]]:
                clash.setdefault(w, name)
    if clash:
        for w, at in sorted(clash.items()):
            print(f"rename_prefix: `{w}` is in use already: {at}")
        print("  Decide those first, or pass --except OLD. Nothing written.")
        return 1

    changed = [name for name, text in texts.items() if done[name] != text]
    if args.write:
        for name in changed:
            with (root / name).open("w", encoding="utf-8", newline="") as f:
                f.write("\ufeff" * (name in marked) + done[name])
    if tree.read:
        print("READ THESE (not changed):")
        for ln in tree.read:
            print(f"  {ln}")
    unused = sorted(n for n, k in tree.used.items() if not k)
    if unused and is_doppler(root):  # a caller uses few of them
        print(f"not found anywhere: {' '.join(unused)}")
    print(
        f"rename_prefix: {'wrote' if args.write else 'would change'} "
        f"{sum(tree.used.values())} place(s) in {len(changed)} file(s)"
    )
    return 0


if __name__ == "__main__":
    # A file's name may hold what a Windows console's code page has not.
    if isinstance(sys.stdout, io.TextIOWrapper):
        sys.stdout.reconfigure(errors="backslashreplace")
    sys.exit(main())
