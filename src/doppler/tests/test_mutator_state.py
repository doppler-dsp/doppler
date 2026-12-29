"""A mutator's value is state (#2022): found, probed, and listed exactly.

The rule (docs/design/state-serialization.md, "What goes in the blob"): a
value any post-create mutator can change travels in the object's state blob,
checked on restore by that mutator's own predicate; create-time config no
mutator reaches is create()'s. This gate finds every mutator itself, decides
by BEHAVIOUR whether its value is in the blob, and holds everything that is
not to a shrink-only, verdict-exact list, ``scripts/.mutator-state-exempt``.

Registration-free
-----------------
- **Objects:** every class a manifest marks ``serializable = "true"``, views
  included, resolved to the type Python actually gets.
- **Members, from that type:** every public attribute, wherever it was bound
  -- the manifest, a view's own methods, a jm built-in or accessor, or a
  hand-written fragment. A writable property is a mutator, and so is EVERY
  method but the lifecycle (``reset``, ``close``, ``destroy`` and the state
  triplet). Nothing is judged a reader by its return type or its name: a
  reader is a call the probe sees change nothing while handing back a value.
- **Signatures, from the stub:** the class's ``.pyi`` is its declared Python
  face (jm renders it from the manifests, and it carries the ``# jm:hand``
  members). A member the stub does not declare has nothing to make values
  from, and reads ``UNPROBED``.
- **Two exact rules, from the manifest:**
  - a **handle** -- a method taking a telemetry sink or event log (its
    ``capsule`` is one of ``_HANDLES``), whose other required parameters
    are ``const char *`` labels -- reads ``HANDLE`` and passes: the design
    page's rule is that a handle to the outside world is never in a blob. A
    defaulted parameter configures the attachment (a sink's ``decim``). Its
    C-only form for a composer, ``<fn>_on``, attaches the same handle and is
    one too;
  - a **stream call** -- a method whose own ``arg_type`` is not ``void``, or
    jm's built-in ``step``/``steps`` over the component's ``arg_type`` --
    takes the object's input, not a value to keep, so its arguments are
    varied but never required to differ: its effect is measured against the
    uncalled twin, as a call with no value is.
  - **the caller's data** -- a method whose manifest entry has
    ``caller_data = "<why>"`` takes data that was SENT, for the object to
    compare with. It is the caller's, who gives it again after a restore, so
    it is never in a blob. A setting never qualifies. The key alone passes
    nothing: ``CALLER`` has to be earned by the four checks of
    ``_caller_verdict``, and by a row in ``_CALLER_DATA``.
- **C-only setters:** functions in an object's own header, on a non-const
  ``*_state_t *``, named as a mutator (``set_``, ``configure``, ``retune``,
  ``reconfigure``, ``reseed``, ``enable_``), that the type does not bind.
  Python cannot call them, so each is listed ``C_ONLY``.
- **The recipe:** an instance and a feed come from the serialization matrix,
  ``test_state_serialization.CASES``, the one registry that already exists.
  A class with no row there has nothing to probe with, and each of its
  mutators is listed ``NO_RECIPE``.

The probe
---------
Candidate values come from the stub's annotation (a scalar, a ``Literal``, an
array's dtype), the current value, and the object's own lengths; there is no
per-mutator table. A parameter no probe can make (a handle, a path, a string,
an untyped array) reads ``UNPROBED``: "no value could be made" is not "not
state". A method's required parameters are one dimension; each DEFAULTED
parameter is another, varied alone and passed by keyword with the rest at
their defaults, because a new defaulted keyword is how a setter is usually
extended -- and a value it stores and the blob does not carry must read
``LOST``, not pass at its default. A defaulted dimension can only fail the
member: one the probe cannot see (an ``out=`` buffer) is no evidence.

- **Observable:** what an object does is its readback -- a property
  mutator's own, and then EVERY readable property after the continuation,
  since a method has no readback of its own -- its continuation output and
  its blob. Twins built as make, warm-up feed, M(v) and make, warm-up feed,
  M(v2) must differ in one of those: measured between two VALUES, not
  against "M not called", so a mutator that only resets a counter as a side
  effect cannot read as observable. A call with no value to vary (no
  required parameter, or a stream call) is measured against the uncalled
  twin instead, since that is the only other value it has.
- **Values are deduplicated by what the probe observes,** and a property's
  by its readback starting from a FRESH object's: a setter that refuses
  without raising leaves the readback where it was, and that value is the
  default by another name.
- **Inert:** every value M takes leaves the object exactly as the uncalled
  twin. A call that hands back a value is a reader, ``READS``, if it is
  inert in every row and takes no value of its own to keep: no required
  parameter, a stream call (a pure transform of its input), or jm's
  capacity query ``<m>_max_out`` for a method the manifest declares
  ``variable_output``. Anything else inert -- a setter, or a call taking a
  value it does not visibly keep -- is ``UNPROBED``. A call with no
  parameter at all has no value to keep, so one inert in every row reads
  even when it hands nothing back.
- The blob of the v twin is restored into a default target, a target with
  M(v) applied (the same key), targets at the other values M took, and
  targets at values beside v: a scalar a hair either side, an array of the
  same length with other content, each argument and keyword moved in turn.
  The neighbours are the likeliest to share v's key (a blob size, a ring, a
  plan) while differing from it. **Every target that accepts the blob must
  then match the v twin** in readback, continuation output and blob, or the
  verdict is ``LOST``. A restore that writes M's value only when the target
  still holds the default, or that keeps the target's own value, fails on a
  target at another value.
- A target counts as at ANOTHER value only if its value differs from v's
  (by value, not identity) and it observes differently from a fresh default
  target: a value M silently ignored is no other value.
- ``TRAVELS`` -- the default target accepts the blob and matches, and so
  does a target at another value. The default alone is no evidence: it
  cannot tell a restore that writes v from one that writes it only into a
  target still at the default, so a blob only the default takes reads
  ``UNPROBED``.
- ``KEYED`` -- the default target refuses it and the same-value target
  accepts it and matches: a reject key such as a rate or a mode, or a size,
  as #2041's ``set_acq`` blob restores only into a despreader with the same
  acq-code length. A target beside v that shares the key was held to the
  match like every other.
- ``LOST`` -- an accepting target does not match, or no target accepts.

``NONDETERMINISTIC`` -- two identical builds observe differently: the blob
carries bytes that are not state (uninitialised padding, a buffer's unused
tail), so no restore can be judged until it is a function of the object.

``CRASHES`` -- the probe takes the interpreter down (#2095). A member listed
so is probed in a child process instead of the gate's own. Only a death by a
crash signal (SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT; an error-class
NTSTATUS on Windows) after the child's ``PROBING`` sentinel reads CRASHES;
any other exit is an error that fails with the end of the child's stderr,
and an answer reads as itself, so a fix turns the entry stale.

``TRAVELS``, ``KEYED``, ``READS``, ``HANDLE`` and ``CALLER`` pass. Every other
verdict must be listed, once, with exactly that verdict and a reason, and an
entry that now passes, names no mutator, or carries the wrong verdict fails as
stale. The list may not grow either: ``make tests-ssot`` refuses a key the
merge base did not hold, and a move into LOST, NONDETERMINISTIC or CRASHES
(``check_tests_ssot.mutator_list_added``).
"""

from __future__ import annotations

import ast
import functools
import importlib
import importlib.util
import itertools
import os
import re
import signal
import subprocess
import sys
import warnings
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING, Any

import numpy as np
import pytest

from doppler.tests import test_state_serialization as _matrix
from doppler.tests._repo import repo_root

if TYPE_CHECKING:
    from types import ModuleType

if sys.version_info >= (3, 11):
    import tomllib
else:
    import tomli as tomllib

# Walked up, not counted: the coverage job runs this from a copy two levels
# deeper (build-cov/pkg/doppler), where parents[3] found no objects/ at all.
ROOT = repo_root(__file__)
STUBS = ROOT / "src" / "doppler"

PASSING = ("TRAVELS", "KEYED", "READS", "HANDLE", "CALLER")
# The detail of a row whose mutator refused every value the probe made: the
# row's object does not serve it, and _aggregate leaves such a row out.
_REFUSES_EVERY_VALUE = "no value the mutator accepts"
#: A refusal of every value that was NOT the declared D3 refusal: the row is
#: not left out of the aggregate (only _REFUSES_EVERY_VALUE is).
_REFUSES_OTHERWISE = "no value the mutator accepts, refused by other means"


def _is_flavor_refusal(mut_name: str, e: BaseException) -> bool:
    """The declared refusal of a member its object does not serve (#2752
    section 18, D3): a property's AttributeError (getter_status, or a
    setter's declared error), or a method's ValueError carrying the
    member's own declared message, which names the member first
    (`execute_all: ...`, `push: ...`). Any other exception is not."""
    # Only the off-flavor sentence counts ("name: only ..."; DP_ERR_UNSUPPORTED
    # in C): a bad value on a served flavor ("name: must ...") is a value
    # refusal, and Python's own AttributeError for a missing attribute is not
    # a declaration at all.
    return isinstance(e, (AttributeError, ValueError)) and str(e).startswith(
        mut_name + ": only "
    )


LISTABLE = ("LOST", "NONDETERMINISTIC", "UNPROBED", "CRASHES", "C_ONLY")
LISTABLE += ("NO_RECIPE",)

_LIFECYCLE = {"reset", "close", "destroy", "get_state", "set_state"}
_LIFECYCLE |= {"state_bytes"}
_C_MUTATOR = re.compile(
    r"_(set_\w+|configure\w*|retune|reconfigure|reseed\w*|enable_\w+)$"
)
# The handles the design page names as never in a blob, by the capsule type
# a manifest parameter declares: telemetry sinks and event logs.
_HANDLES = frozenset(
    {"doppler.telemetry.dp_tlm", "doppler.telemetry.dp_event_log"}
)

WARM = _matrix._stream(1024, seed=11)
CONT = _matrix._stream(1024, seed=12)


@functools.cache
def _ssot() -> ModuleType:
    """scripts/check_tests_ssot.py: the one reader of the list's format,
    and the one declaration of its path."""
    path = ROOT / "scripts" / "check_tests_ssot.py"
    sys.path.insert(0, str(path.parent))
    try:
        spec = importlib.util.spec_from_file_location("check_tests_ssot", path)
        assert spec is not None and spec.loader is not None
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
    finally:
        sys.path.remove(str(path.parent))
    return mod


LIST: Path = _ssot().MUTATOR_LIST


# ── discovery ───────────────────────────────────────────────────────────────


@dataclass(frozen=True)
class Param:
    name: str
    ann: str  # the stub's annotation, as written


@dataclass(frozen=True)
class Mutator:
    cls: str
    comp: str
    name: str
    kind: str  # "property" | "method" | "c"
    # A method's required parameters; None when the stub declares no
    # signature, so there is nothing to make a value from.
    params: tuple[Param, ...] | None = ()
    ann: str = ""  # a property's annotation
    optional: tuple[Param, ...] = ()  # defaulted: each varied by keyword
    stream: bool = False  # its input is the object's stream
    handle: bool = False  # it attaches a handle to the outside world
    caller: bool = False  # it takes the caller's data to compare with
    accessor: bool = False  # jm's capacity query for a variable_output call
    # The C first parameter is const-qualified: the call cannot mutate state,
    # so it is a reader by the prototype, not by observation (see _pure).
    pure: bool = False
    # The parameters the manifest declares `out = true`: a buffer the call
    # fills, not a value it keeps (see _outs).
    outs: tuple[str, ...] = ()

    @property
    def key(self) -> str:
        return f"{self.cls}.{self.name}"


def _camel(comp: str) -> str:
    """jm's class name for a component with no ``class_name``."""
    return "".join(p[:1].upper() + p[1:] for p in comp.split("_"))


@dataclass(frozen=True)
class Declared:
    """A serializable class, and the manifest tables that declare it."""

    cls: str
    comp: str
    cfg: dict[str, Any]
    view: dict[str, Any] | None  # its [[X.views]] entry, if it is a view

    def method(self, name: str) -> dict[str, Any] | None:
        own = (self.view or {}).get("methods", [])
        for m in [*own, *self.cfg.get("methods", [])]:
            if m["name"] == name:
                return dict(m)
        return None


def _serializable() -> Iterator[Declared]:
    """Every serializable class, views included."""
    for path in sorted((ROOT / "objects").glob("*.toml")):
        for comp, cfg in tomllib.loads(path.read_text("utf-8")).items():
            if not isinstance(cfg, dict):
                continue
            if str(cfg.get("serializable", "")).lower() != "true":
                continue
            yield Declared(
                cfg.get("class_name") or _camel(comp), comp, cfg, None
            )
            for view in cfg.get("views", []):
                yield Declared(view["class_name"], comp, cfg, view)


@dataclass(frozen=True)
class Stub:
    """One class as its ``.pyi`` declares it."""

    module: str
    # method -> (required parameters, defaulted parameters)
    methods: dict[str, tuple[tuple[Param, ...], tuple[Param, ...]]]
    getters: dict[str, str]  # property -> its annotation
    setters: frozenset[str]


def _module_of(stub: Path) -> str:
    """The import path a stub types: ``doppler/x/x.pyi`` is the package."""
    parts = list(stub.relative_to(STUBS.parent).with_suffix("").parts)
    return ".".join(parts[:-1] if parts[-1] == parts[-2] else parts)


def _decorated(f: ast.FunctionDef, name: str) -> bool:
    return any(ast.unparse(d) == name for d in f.decorator_list)


def _params(args: Iterable[ast.arg]) -> tuple[Param, ...]:
    return tuple(Param(p.arg, ast.unparse(p.annotation or "")) for p in args)


def _signature(
    a: ast.arguments,
) -> tuple[tuple[Param, ...], tuple[Param, ...]]:
    """A stub method's (required, defaulted) parameters, `self` dropped.

    Positional-only parameters are positional parameters. jm 0.108.0 ends a
    positional-only method's stub with `/` (just-makeit gh-2212), and the AST
    then holds every parameter, `self` included, in `posonlyargs` with
    `args` empty. Reading `args` alone saw no parameters, so the method got
    no probe value and read UNPROBED: a silent skip (doppler#2428).
    `defaults` covers the two positional lists together, so the cut is
    taken over both.
    """
    pos = [*a.posonlyargs, *a.args]
    cut = len(pos) - len(a.defaults)  # self never defaults
    kw = list(zip(a.kwonlyargs, a.kw_defaults))
    return (
        _params([*pos[1:cut], *(k for k, d in kw if d is None)]),
        _params([*pos[cut:], *(k for k, d in kw if d is not None)]),
    )


@functools.cache
def _stubs() -> dict[str, Stub]:
    out: dict[str, Stub] = {}
    for path in sorted(STUBS.rglob("*.pyi")):
        for node in ast.parse(path.read_text("utf-8")).body:
            if not isinstance(node, ast.ClassDef):
                continue
            # A record is a tuple: it has no mutator. Two modules may each
            # have a class for one C record.
            if any(ast.unparse(b).startswith("tuple[") for b in node.bases):
                continue
            methods: dict[str, tuple[tuple[Param, ...], tuple[Param, ...]]]
            methods = {}
            getters: dict[str, str] = {}
            setters: set[str] = set()
            for f in node.body:
                if not isinstance(f, ast.FunctionDef):
                    continue
                if _decorated(f, "property"):
                    getters[f.name] = ast.unparse(f.returns or "")
                elif _decorated(f, f"{f.name}.setter"):
                    setters.add(f.name)
                elif f.name not in methods:
                    methods[f.name] = _signature(f.args)
            assert node.name not in out, f"{node.name} is in two stubs"
            out[node.name] = Stub(
                _module_of(path), methods, getters, frozenset(setters)
            )
    return out


@functools.cache
def python_type(cls: str) -> type:
    """The class Python gets, from the package its stub types."""
    return getattr(importlib.import_module(_stubs()[cls].module), cls)


def _members(t: type) -> tuple[list[str], list[str]]:
    """(properties, methods): every public attribute of the type."""
    props, methods = [], []
    for name in sorted(dir(t)):
        if name.startswith("_"):
            continue
        raw = next(k.__dict__[name] for k in t.__mro__ if name in k.__dict__)
        if hasattr(raw, "__set__"):
            props.append(name)
        elif callable(raw):
            methods.append(name)
    return props, methods


def _takes_a_write(obj: Any, name: str, declared: bool) -> bool:
    """Whether the type binds a setter: asked by writing the property its
    own value. A property that will not even read falls back to what the
    stub declares."""
    try:
        current = getattr(obj, name)
    except Exception:  # unreadable here: the stub is all there is
        return declared
    try:
        setattr(obj, name, current)
    except AttributeError:  # no setter is bound
        return False
    except Exception:  # a setter, refusing the value it was handed
        return True
    return True


def _writable(cls: str, props: list[str]) -> list[str]:
    """The properties that take a write: asked of an instance when the
    matrix can build one, else of the stub's setters. Asked of EVERY row's
    instance: one class can build several flavors (the Correlator's seven),
    and a flavor that does not serve a property refuses its setter with the
    same AttributeError an unbound one raises, so the first row alone would
    call a setter the class binds absent."""
    setters = _stubs()[cls].setters
    recipes = _RECIPES.get(cls)
    if not recipes:
        return [p for p in props if p in setters]
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        return [
            p
            for p in props
            if any(
                _takes_a_write(make(), p, p in setters) for make, _ in recipes
            )
        ]


def _is_stream(d: Declared, name: str) -> bool:
    """A call whose input is the object's stream, by the manifest exactly:
    its own non-void ``arg_type``, or jm's built-in step/steps over the
    component's."""
    entry = d.method(name)
    if entry is not None:
        return str(entry.get("arg_type", "void")) != "void"
    built_in = str(d.cfg.get("no_step", "false")).lower() != "true"
    return (
        name in ("step", "steps")
        and built_in
        and str(d.cfg.get("arg_type", "void")) != "void"
    )


def _is_handle(d: Declared, name: str) -> bool:
    """A call that attaches a handle, by the manifest exactly: at least one
    parameter whose capsule is in _HANDLES, and every other REQUIRED one a
    ``const char *`` label. A defaulted one configures the attachment (a
    telemetry sink's ``decim``), which set_state keeps on the target with
    the handle itself."""
    entry = d.method(name) or {}
    ps = entry.get("params") or entry.get("args") or []
    handles = [p for p in ps if p.get("capsule") in _HANDLES]
    rest = [
        p
        for p in ps
        if p not in handles
        and "default" not in p
        and str(p.get("type")) != "const char *"
    ]
    return bool(handles) and not rest


def _is_accessor(d: Declared, name: str) -> bool:
    """jm's capacity query, by the manifest exactly: ``<m>_max_out`` for a
    method ``m`` declared ``variable_output``, which reports how much ``m``
    would write and writes nothing itself."""
    base = (
        d.method(name[: -len("_max_out")])
        if name.endswith("_max_out")
        else None
    )
    return bool(base and base.get("variable_output"))


def _outs(d: Declared, name: str) -> tuple[str, ...]:
    """The parameters the manifest declares ``out = true`` for this method.

    Read from the manifest's own ``params``, so a buffer the call fills is
    known by the declaration, never by its name.
    """
    md = d.method(name) or {}
    return tuple(
        str(p["name"]) for p in md.get("params", []) if p.get("out") is True
    )


def _strip_c_comments(text: str) -> str:
    """C source with its block and line comments removed, so a decoy in a
    comment cannot stand for a declaration."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _const_state_query(text: str, cname: str) -> bool:
    """Whether C ``text`` DECLARES ``cname`` with a const state as its first
    parameter.

    The declaration is the prototype ending in ``;``, so a definition body is
    not one. The first parameter must be a ``const <x>_state_t *``: a const
    float pointer to a free function's data is not a state. A const state
    pointer is shallow, so this only says the call takes no write through it;
    the probe still has to observe the call inert (see ``_judge``).
    """
    # The parameter list may wrap; a body ({) or a nested brace is not a
    # prototype, so the match stops at the closing paren and the semicolon.
    params = r"\s*\(\s*const\s+\w+_state_t\s*\*[^;{}]*\)\s*;"
    decl = re.compile(r"\b" + re.escape(cname) + params)
    return bool(decl.search(_strip_c_comments(text)))


def _pure(d: Declared, name: str) -> bool:
    """A value-returning method whose C prototype takes its state const.

    The C name is ``dp_<comp>_<name>`` by convention, which no manifest key
    supplies, so the rule FAILS CLOSED: a missing header, a missing
    declaration, or a name the convention does not produce is not pure. A
    void method is not a query, const or not, because it returns nothing.
    """
    md = d.method(name) or {}
    if md.get("return_type") in (None, "void"):
        return False
    header = ROOT / "native" / "inc" / "doppler" / d.comp / f"{d.comp}_core.h"
    if not header.exists():
        return False
    return _const_state_query(header.read_text("utf-8"), f"dp_{d.comp}_{name}")


def _is_handle_on(fn: str, comp: str, handles: set[str]) -> bool:
    """``<fn>_on``: a handle call's form for an object inside another, whose
    one more argument is the enable its probes go on. By the exact name of a
    call the manifest already says attaches a handle, and by no other."""
    return fn in {f"dp_{comp}_{h}_on" for h in handles}


def _c_only(
    cls: str, comp: str, bound: set[str], handles: set[str]
) -> list[Mutator]:
    header = ROOT / "native" / "inc" / "doppler" / comp / f"{comp}_core.h"
    if not header.exists():
        return []
    text = re.sub(r"/\*.*?\*/", "", header.read_text("utf-8"), flags=re.S)
    prefix = f"dp_{comp}_"
    found = []
    decl = re.compile(
        rf"\b(?:void|int)\s+({re.escape(prefix)}\w+)\s*\(\s*(\w+)\s*\*"
    )
    for fn, stype in decl.findall(text):
        if not stype.endswith("_state_t") or fn.endswith("_set_state"):
            continue
        if fn[len(prefix) :] in bound or not _C_MUTATOR.search(fn):
            continue
        found.append(
            Mutator(
                cls, comp, fn, "c", handle=_is_handle_on(fn, comp, handles)
            )
        )
    return found


def discover() -> list[Mutator]:
    found: list[Mutator] = []
    # What each component's classes bind, its views' included, as the C
    # suffix each would carry: a method's own name, and set_<p> for a
    # writable property. A view shares its parent's core and header, so a
    # C function a view binds has a Python face even when the parent's
    # class does not bind it (the correlator's Acquisition, #2752 3.4b).
    bound_by: dict[str, set[str]] = {}
    for d in _serializable():
        props, methods = _members(python_type(d.cls))
        bound_by.setdefault(d.comp, set()).update(
            set(methods) | {f"set_{p}" for p in _writable(d.cls, props)}
        )
    for d in _serializable():
        stub = _stubs()[d.cls]
        props, methods = _members(python_type(d.cls))
        writable = _writable(d.cls, props)
        for p in writable:
            found.append(
                Mutator(
                    d.cls, d.comp, p, "property", ann=stub.getters.get(p, "")
                )
            )
        for m in methods:
            if m in _LIFECYCLE:
                continue
            sig = stub.methods.get(m)
            found.append(
                Mutator(
                    d.cls,
                    d.comp,
                    m,
                    "method",
                    sig[0] if sig else None,
                    optional=sig[1] if sig else (),
                    # Each rule is the manifest's key AND the stub's shape:
                    # a stream call takes its input as a required argument,
                    # and a capacity query takes only lengths.
                    stream=_is_stream(d, m) and bool(sig and sig[0]),
                    handle=_is_handle(d, m),
                    caller="caller_data" in (d.method(m) or {}),
                    accessor=_is_accessor(d, m)
                    and sig is not None
                    and all(_bare(q.ann) == "int" for q in sig[0]),
                    pure=_pure(d, m),
                    outs=_outs(d, m),
                )
            )
        if d.view is None:  # a view shares its parent's core and its header
            handles = {m for m in methods if _is_handle(d, m)}
            found += _c_only(d.cls, d.comp, bound_by[d.comp], handles)
    return found


# ── the recipe: one row of the serialization matrix per class ────────────────


Recipe = tuple[Callable[[], Any], Callable[..., Any]]


def _recipes() -> dict[str, list[Recipe]]:
    """Every matrix row, by the class its make() builds: a class can have
    several (a segmented Dll is where set_symbol_period exists at all)."""
    out: dict[str, list[Recipe]] = {}
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        for make, feed in _matrix.CASES.values():
            out.setdefault(type(make()).__name__, []).append((make, feed))
    return out


# ── probe values: from the stub, the current value and the object ───────────

_ARRAY = re.compile(r"NDArray\[(?:np\.)?(\w+)\]")


@dataclass(frozen=True, eq=False)
class Call:
    """One call's arguments: the required ones positionally, and at most one
    defaulted one by keyword. Compared by _key, never by ``==`` (arrays)."""

    args: tuple[Any, ...]
    kw: tuple[tuple[str, Any], ...] = ()


def _key(v: Any) -> tuple:
    """A value as something comparable by VALUE: an equal call built twice,
    or an array with the same bytes, is the same value."""
    if isinstance(v, Call):
        return ("call", _key(v.args), tuple((k, _key(x)) for k, x in v.kw))
    if isinstance(v, tuple):
        return ("tuple", *(_key(x) for x in v))
    if isinstance(v, np.ndarray):
        return ("array", v.dtype.str, v.shape, v.tobytes())
    return ("scalar", type(v).__name__, repr(v))


def _bare(ann: str) -> str:
    """An annotation with its ``| None`` and module prefixes dropped."""
    parts = [p.strip() for p in ann.replace("npt.", "").split("|")]
    return " | ".join(p for p in parts if p != "None")


def _literal(ann: str) -> list[Any]:
    if not ann.startswith("Literal["):
        return []
    node = ast.parse(ann, mode="eval").body
    assert isinstance(node, ast.Subscript)
    elts = getattr(node.slice, "elts", [node.slice])
    return [ast.literal_eval(e) for e in elts]


def _scalar_candidates(t: str, current: Any = None) -> list[Any]:
    if _literal(t):
        return _literal(t)
    if t == "bool":
        return (
            [not current, bool(current)]
            if current is not None
            else [
                True,
                False,
            ]
        )
    if t == "complex":
        return [0.5 + 0.25j, -1.0 + 0.5j, 0.1 - 0.9j, 2.0 + 0.0j, -0.3 - 0.3j]
    if t == "float":
        x = float(current) if current is not None else 0.0
        base = [x * 1.5 if x else 0.5, x * 0.5, x + 0.25, 0.1, 0.9, 2.0, 0.01]
        base += [4.0, 8.0, 16.0]  # a period or a count in samples
        return [v for v in base if v != x] or base
    if t == "int":
        x = int(current) if current is not None else 0
        base = [x + 1, 2 * x if x else 2, x + 3, 1, 2, 3, 4, 8]
        base += [16, 32, 64, 128]  # a width in bits, or a window in samples
        return [v for v in dict.fromkeys(base) if v != x and v >= 0]
    return []


def _dtype(ann: str) -> np.dtype | None:
    m = _ARRAY.search(ann)
    if not m or m.group(1) == "Any":
        return None
    return np.dtype(m.group(1))


def _array(dt: np.dtype, n: int, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    if dt.kind == "c":
        z = rng.standard_normal(n) + 1j * rng.standard_normal(n)
        return z.astype(dt)
    if dt.kind == "f":
        return rng.standard_normal(n).astype(dt)
    return rng.integers(0, 2, n).astype(dt)  # a code: chips or bits


def _makeable(ann: str) -> bool:
    a = _bare(ann)
    return _dtype(a) is not None or bool(_scalar_candidates(a))


def _unmakeable(mut: Mutator) -> str:
    """Why no value can be made for M, or "" when one can."""
    if mut.kind == "property":
        return ""  # typed from its current value when the stub is silent
    if mut.params is None:
        return "the stub declares no signature to make a value from"
    for p in mut.params:
        if not _makeable(p.ann):
            return f"a parameter no probe can make: `{p.name}: {p.ann}`"
    return ""


def _int_props(obj: Any) -> list[int]:
    out = []
    for name in dir(type(obj)):
        if name.startswith("_"):
            continue
        try:
            v = getattr(obj, name)
        except Exception:  # a property that refuses to read: not a length
            continue
        if isinstance(v, int) and not isinstance(v, bool) and 0 < v <= 1 << 16:
            out.append(v)
    return out


def _lengths(obj: Any) -> list[int]:
    return list(dict.fromkeys([*_int_props(obj), 4, 8, 16, 31, 64, 127]))


_NEAR_SEED = 7919  # an array beside another: same length, other content
_KW_SEED = 97  # a defaulted array's own content, apart from the required


def _values(ann: str, lengths: list[int], seed: int) -> list[Any]:
    a = _bare(ann)
    dt = _dtype(a)
    if dt is not None:
        return [_array(dt, n, seed=seed + n) for n in lengths]
    return _scalar_candidates(a)


# The sizes an out buffer is offered at, beyond _lengths: a call that fills a
# buffer refuses one too small, so the probe must reach the object's own row
# width. A recipe's nfft is not always one of _lengths, so the default
# (256) and a larger one (1024) are offered as well; a size that is refused is
# skipped like any refused value.
_OUT_LENGTHS = (256, 1024)


def _out_buffers(p: Param, obj: Any) -> list[Any]:
    """Buffers for an out parameter: the call fills them, so their content is
    not a value and is not varied. Offered at every length the probe knows."""
    dt = _dtype(_bare(p.ann))
    if dt is None:
        return _values(p.ann, _lengths(obj), 0)
    sizes = dict.fromkeys([*_lengths(obj), *_OUT_LENGTHS])
    return [_array(dt, n, seed=n) for n in sizes]


def _calls(mut: Mutator, obj: Any) -> Iterator[Call]:
    """Candidate calls over the required parameters."""
    assert mut.params is not None
    per = [
        _out_buffers(p, obj)
        if p.name in mut.outs
        else _values(p.ann, _lengths(obj), i)
        for i, p in enumerate(mut.params)
    ]
    if not per:
        return iter([Call(())])
    # Each param starts at its own offset, so two params of one type are
    # never handed the same value (a pd that must exceed its pfa).
    width = max(len(c) for c in per)
    staggered = (
        tuple(c[(k + i) % len(c)] for i, c in enumerate(per))
        for k in range(width)
    )
    # ...then combinations, for params that constrain each other (pfa < pd).
    # The FIRST parameter varies fastest. _accepted tries only the first 40
    # calls, and itertools.product varies the LAST fastest, so a first
    # parameter that must be one exact length (a frame) sat at its first
    # candidate for every one of them: a call whose other parameters
    # constrain each other (g_min <= g_max) was reachable only if the one
    # staggered call holding the right length happened to satisfy them.
    combos = (
        tuple(reversed(args))
        for args in itertools.product(*(c[:4] for c in reversed(per)))
    )
    return (Call(args) for args in itertools.chain(staggered, combos))


def _kw_calls(base: Call, p: Param, obj: Any) -> list[Call]:
    """One defaulted parameter varied, by keyword, over a base call."""
    xs = _values(p.ann, _lengths(obj), _KW_SEED)
    return [Call(base.args, ((p.name, x),)) for x in xs[:8]]


def _near_scalar(v: Any) -> list[Any]:
    if isinstance(v, (bool, str)) or not isinstance(v, (int, float, complex)):
        return []
    if isinstance(v, int):
        return [v + 1, v - 1] if v > 1 else [v + 1]
    return [v * 1.01, v * 0.99, v + 1e-3]


def _near(v: Any) -> list[Any]:
    """Values beside v: the likeliest to share v's key (a blob size, a ring,
    a plan) while differing from it, which is the target a restore that
    keeps the target's own value fails on. A scalar a hair either side; an
    array of the same length with other content; for a call, each argument
    and its keyword moved in turn with the rest held."""
    if isinstance(v, np.ndarray):
        return [_array(v.dtype, v.size, seed=_NEAR_SEED + v.size)]
    if isinstance(v, Call):
        out = [Call(a, v.kw) for a in _near(v.args)]
        for i, (k, x) in enumerate(v.kw):
            for y in _near(x):
                kw = (*v.kw[:i], (k, y), *v.kw[i + 1 :])
                out.append(Call(v.args, kw))
        return out
    if not isinstance(v, tuple):
        return _near_scalar(v)
    out = []
    for i, x in enumerate(v):
        for y in _near(x):
            out.append((*v[:i], y, *v[i + 1 :]))
    return out


# ── the probe ────────────────────────────────────────────────────────────────


@dataclass
class Verdict:
    name: str
    detail: str = ""


def _apply(obj: Any, mut: Mutator, value: Any) -> Any:
    if mut.kind == "property":
        setattr(obj, mut.name, value)
        return None
    return getattr(obj, mut.name)(*value.args, **dict(value.kw))


def _as_bytes(v: Any) -> bytes | None:
    """A property's value as bytes, or None when it is not a value (an
    object whose only rendering is its address)."""
    if isinstance(v, (bytes, bytearray)):
        return bytes(v)
    if isinstance(v, str):
        return v.encode()
    if v is None or isinstance(v, (bool, int, float, complex, np.generic)):
        return np.asarray(v).tobytes()
    if isinstance(v, (np.ndarray, list, tuple)):
        a = np.asarray(v)
        return a.tobytes() if a.dtype != object else repr(v).encode()
    if isinstance(v, dict):
        return repr(sorted(v.items())).encode()
    return None


@functools.cache
def _readable(t: type) -> tuple[str, ...]:
    return tuple(_members(t)[0])


def _readback(obj: Any) -> tuple[tuple[str, bytes], ...]:
    """Every readable property: a method has no readback of its own, so a
    value it stores is only seen through the properties it lands in
    (RateSync.configure's bn and zeta). Taken after the continuation, so a
    readout of the last call (CorrDetector.last_corr) is the continuation's,
    not one a restore was never meant to carry."""
    out = []
    for name in _readable(type(obj)):
        try:
            b = _as_bytes(getattr(obj, name))
        except Exception as e:  # a read that refuses is itself a reading
            b = f"!{type(e).__name__}".encode()
        if b is not None:
            out.append((name, b))
    return tuple(out)


def _snap(obj: Any) -> tuple:
    """What a built object shows without being run: readback and blob."""
    return _readback(obj), obj.get_state()


def _own(obj: Any, mut: Mutator) -> bytes:
    return _as_bytes(getattr(obj, mut.name)) or b""


def _observe(obj: Any, mut: Mutator, feed: Callable[..., Any]) -> tuple:
    """Everything a resumed object must reproduce: a property mutator's own
    readback, the blob, the continuation's output, the blob after it, and
    then every property's readback. Bytes, so -0.0 and NaN compare as what
    they are."""
    own = _own(obj, mut) if mut.kind == "property" else b""
    before = obj.get_state()
    out = np.asarray(feed(obj, CONT)).tobytes()
    return own, before, out, obj.get_state(), _readback(obj)


def _warm(make: Callable[[], Any], feed: Callable[..., Any]) -> Any:
    obj = make()
    feed(obj, WARM)
    return obj


def _built(
    make: Callable[[], Any], feed: Callable[..., Any], mut: Mutator, value: Any
) -> Any:
    obj = _warm(make, feed)
    _apply(obj, mut, value)
    return obj


def _accepted(
    mut: Mutator, make, feed, cands: Iterable[Any]
) -> tuple[list[Any], list[tuple], bool, bool]:
    """Values M takes without raising, deduplicated by what the probe
    observes, with their observations; and whether every call handed back
    a value. A property's are deduplicated by readback too, starting from a
    FRESH object's: a setter that refuses without raising leaves the
    readback where it was, and that value is no other value."""
    vals: list[Any] = []
    refs: list[tuple] = []
    returned = True
    seen_rb: set[bytes] = set()
    # Every value tried was refused with the declared D3 refusal: true only
    # once at least one was tried, so a row with no candidate is not left
    # out of the aggregate as one its object does not serve.
    refused_any = False
    flavor_only = True
    if mut.kind == "property":
        seen_rb.add(_own(make(), mut))
    for v in itertools.islice(cands, 40):
        o = _warm(make, feed)
        try:
            got = _apply(o, mut, v)
        except Exception as e:  # the mutator refused this value: try the next
            refused_any = True
            flavor_only = flavor_only and _is_flavor_refusal(mut.name, e)
            continue
        if mut.kind == "property":
            rb = _own(o, mut)
            if rb in seen_rb:
                continue
            seen_rb.add(rb)
        ref = _observe(o, mut, feed)
        if mut.kind == "method" and ref in refs:
            continue  # observes as a value already taken
        returned = returned and got is not None
        vals.append(v)
        refs.append(ref)
    return (
        vals,
        refs,
        returned and mut.kind == "method",
        refused_any and flavor_only,
    )


def _restore_into(target: Any, blob: bytes) -> bool:
    try:
        target.set_state(blob)
    except (ValueError, TypeError):
        return False
    return True


def _show(v: Any) -> str:
    """A value as a failure message can carry it: an array by its shape."""
    if isinstance(v, Call):
        parts = [_show(x) for x in v.args]
        parts += [f"{k}={_show(x)}" for k, x in v.kw]
        return "(" + ", ".join(parts) + ")"
    if isinstance(v, tuple):
        return "(" + ", ".join(_show(x) for x in v) + ")"
    if isinstance(v, np.ndarray):
        return f"<{v.dtype}[{v.size}]>"
    return repr(v)


def _restore_check(
    mut: Mutator, make, feed, v: Any, others: list[Any], valued: bool
) -> Verdict:
    """Restore the v twin's blob into every target and judge the result."""
    ref_v = _observe(_built(make, feed, mut, v), mut, feed)
    blob = _built(make, feed, mut, v).get_state()
    fresh = _snap(make())
    # Every target that ACCEPTS the blob must then be the v twin: a default
    # one, one already at v (the same key), one at each other value M
    # takes, and one at each value beside v, which share its key and differ.
    targets: list[tuple[str, Any]] = [("default", make())]
    # Ten other values are plenty to find one that shares v's key; past that
    # an expensive object (an acquirer) only pays for repetition.
    keys = {_key(v)}
    cands: list[tuple[str, Any]] = [("same", v)]
    for c in [*others[:10], *_near(v)]:
        if _key(c) not in keys:  # by value: an equal call is no other
            keys.add(_key(c))
            cands.append((f"M{_show(c)}", c))
    other: list[str] = []
    for label, val in cands:
        t = make()
        try:
            _apply(t, mut, val)
        except Exception:  # a value M refuses is no target
            continue
        # A target M left looking like a fresh default -- a value it
        # silently ignored -- is the default by another name: held to the
        # match below, but no evidence of another value.
        if label != "same" and _snap(t) != fresh:
            other.append(label)
        targets.append((label, t))
    accepted = {label: _restore_into(t, blob) for label, t in targets}
    for label, t in targets:
        if accepted[label] and _observe(t, mut, feed) != ref_v:
            return Verdict(
                "LOST",
                f"blob at M{_show(v)}: the {label} target accepts it, "
                "then differs",
            )
    # A default target that takes the blob shows the value travels only
    # with a target at ANOTHER value beside it: the default alone cannot
    # tell a restore that writes v from one that writes it only into a
    # target still at the default (sabotage d), and a mutator every other
    # target refused to take would pass on it alone. With no value to vary
    # (no required parameter, or a stream call's input), the uncalled
    # default is that other value.
    evidence = [lab for lab in other if accepted[lab]]
    if not valued:
        evidence.append("default")
    if accepted["default"]:
        if evidence:
            return Verdict("TRAVELS")
        return Verdict(
            "UNPROBED",
            f"blob at M{_show(v)}: only the default target accepts it, so "
            "nothing shows the restore writes the value",
        )
    # Refused by the default, taken at the same value: a key. Any target at
    # another value that shared it was held to the match above.
    if accepted.get("same"):
        return Verdict("KEYED")
    return Verdict(
        "LOST",
        f"blob at M{_show(v)}: no target accepts it, not even the same key",
    )


def _judge(
    mut: Mutator,
    make,
    feed,
    cands: Iterable[Any],
    *,
    valued: bool,
    may_read: bool,
    pure: bool = False,
    no_value: bool = False,
) -> tuple[Verdict, list[Any]]:
    """One dimension's verdict, and the values it accepted.

    ``pure`` is the header's word that the call takes its state const. It is
    not a verdict by itself: a const state pointer is shallow (the call can
    still write through a member), so a pure method is READS only where the
    probe also observes it inert, and a visible write stays the write's
    verdict, red.

    ``no_value`` is a call with no parameter at all: nothing it takes can be
    a value that fails to travel, so one observed inert in every row is a
    reader even when it hands nothing back (a validator that raises or
    returns None, such as ``Ofdm.check``, which only seals a layout the next
    call seals again).

    "Inert" here is exactly what `_observe` compares against the uncalled
    twin: the blob before and after the continuation feed, the
    continuation's output bytes, and the readback of every readable
    property. A call that moves any of the four is not inert and is judged
    as any mutator; an effect none of the four can see is not seen by this
    gate at all, which is the limit of every verdict it gives."""
    vals, refs, returned, flavor_only = _accepted(mut, make, feed, cands)
    if not vals:
        return Verdict(
            "UNPROBED",
            _REFUSES_EVERY_VALUE if flavor_only else _REFUSES_OTHERWISE,
        ), vals
    # Two builds of the same object, fed the same, must observe the same: a
    # blob that differs between them carries bytes that are not state
    # (uninitialised padding or buffer tails), and no restore can be judged.
    if _observe(_built(make, feed, mut, vals[0]), mut, feed) != refs[0]:
        return Verdict(
            "NONDETERMINISTIC",
            "two identical builds differ: the blob carries bytes that are "
            "not state",
        ), vals
    uncalled = _observe(_warm(make, feed), mut, feed)
    if all(r == uncalled for r in refs):
        if (returned or no_value) and (may_read or pure):
            return Verdict(
                "READS",
                "const state, and observed inert in every row" if pure else "",
            ), vals
        return Verdict(
            "UNPROBED",
            "no value it accepts changes anything the probe can see",
        ), vals
    if valued and len(set(refs)) < 2:
        return Verdict(
            "UNPROBED",
            "no two accepted values differ in readback, output or blob",
        ), vals
    # Each of the first values takes a turn as v: whether a restore keeps
    # the target's own value can depend on v (a rate whose plan, and so blob
    # size, only some neighbours share), so one v is not enough.
    seen = [_restore_check(mut, make, feed, v, vals, valued) for v in vals[:4]]
    for verdict in seen:
        if verdict.name == "LOST":
            return verdict, vals
    for name in ("KEYED", "TRAVELS"):
        if any(verdict.name == name for verdict in seen):
            return Verdict(name), vals
    return seen[0], vals


def _current(name: str, obj) -> tuple[Any, Verdict | None]:
    """A property's value before the probe writes, or the verdict of a row
    whose object does not serve it: a getter refused off its flavors
    (#2752 section 18) raises the declared refusal on the READ, before any
    value is offered, and that row is left out exactly as one refusing
    every write is (_REFUSES_EVERY_VALUE). Any other exception is raised."""
    try:
        return getattr(obj, name), None
    except AttributeError as e:
        if _is_flavor_refusal(name, e):
            return None, Verdict("UNPROBED", _REFUSES_EVERY_VALUE)
        raise


def probe(mut: Mutator, make, feed) -> Verdict:
    why = _unmakeable(mut)
    if why:
        return Verdict("UNPROBED", why)
    if mut.kind == "property":
        current, refused = _current(mut.name, _warm(make, feed))
        if refused:
            return refused
        cands: list[Any] = _scalar_candidates(_bare(mut.ann), current)
        if not cands:  # the stub is silent or vague: type the value itself
            for kind in (bool, int, float, complex):
                if isinstance(current, kind):
                    cands = _scalar_candidates(kind.__name__, current)
                    break
        return _judge(mut, make, feed, cands, valued=True, may_read=False)[0]
    obj = _warm(make, feed)
    # A declared out buffer is not a value the call keeps, so only the rest
    # of the required parameters count as values (the manifest's out = true).
    values = [p for p in (mut.params or ()) if p.name not in mut.outs]
    verdict, vals = _judge(
        mut,
        make,
        feed,
        _calls(mut, obj),
        valued=bool(values) and not mut.stream,
        # An inert call taking a value it does not visibly keep is no
        # reader: it may be a setter the recipe cannot see. Only a call
        # with no value, a stream call (a pure transform of its input), or
        # jm's declared capacity query reads. An out buffer is not a value,
        # but a call whose only argument is an out buffer is no reader either
        # unless an observation says it is (out-only, non-const, inert stays
        # UNPROBED).
        may_read=(not values and not mut.outs) or mut.stream or mut.accessor,
        pure=mut.pure,
        no_value=not mut.params and not mut.stream and not mut.accessor,
    )
    if not vals:
        return verdict
    # Each defaulted parameter, alone, over the first accepted call. Only a
    # failure counts: a keyword the probe cannot see change anything (an
    # out= buffer) shows nothing either way.
    for p in mut.optional:
        if not _makeable(p.ann):
            continue
        kw, _ = _judge(
            mut,
            make,
            feed,
            _kw_calls(vals[0], p, obj),
            valued=True,
            may_read=False,
        )
        if kw.name in ("LOST", "NONDETERMINISTIC"):
            return Verdict(kw.name, f"{p.name}=: {kw.detail}")
    return verdict


# ── the list ────────────────────────────────────────────────────────────────


def _entries() -> list[Any]:
    """The list's rows, as its one reader returns them (MutatorEntry)."""
    return _ssot().parse_mutator_list(LIST.read_text("utf-8"))


def _listed() -> dict[str, tuple[str, str]]:
    return {e.key: (e.verdict, e.reason) for e in _entries()}


_RECIPES = _recipes()
_MUTATORS = discover()


def _aggregate(seen: list[Verdict]) -> Verdict:
    """One verdict from every row's. A failure in any row is the verdict,
    and a pass needs a row that probed. READS needs EVERY row inert: a call
    one row sees write is no reader for being inert in another.

    A row that refused every value the probe made WITH THE DECLARED D3
    REFUSAL (_is_flavor_refusal) is not one the member is served on (a
    Correlator flavor refuses what it does not honor, #2752 section 18), so
    it is left out while another row took a value: it observed nothing, and
    cannot make a reader a writer or a pass a fail. A row that refused any
    value some other way stays in. When every row refused, that is the
    verdict."""
    took = [v for v in seen if v.detail != _REFUSES_EVERY_VALUE]
    seen = took or seen
    for name in ("NONDETERMINISTIC", "LOST"):
        for verdict in seen:
            if verdict.name == name:
                return verdict
    for name in ("KEYED", "TRAVELS"):
        if any(v.name == name for v in seen):
            return Verdict(name)
    if all(v.name == "READS" for v in seen):
        return Verdict("READS")
    return next(v for v in seen if v.name != "READS")


# ── the caller's data ───────────────────────────────────────────────────────


@dataclass(frozen=True)
class CallerData:
    """What a user does with one method that takes data to compare with."""

    bare: Callable[[], Any]  # an object that was given none
    give: tuple[Call, ...]  # the data, as the method takes it
    ask: Callable[[Any], Any]  # use the object, and read what it says
    none: Any  # what it says when it has nothing to compare with


def _ask_ber(o: Any) -> Any:
    """Score a burst, and say how many symbols counted and why not more."""
    rx = (1.0 - 2.0 * _matrix._BER_TRUTH).astype(np.complex64)
    if not o.align_ok:
        o.align(rx, t0=200)
    before = o.symbols
    o.score(rx)
    return o.symbols - before, o.align_refusal


# The data of four frames, out of one PN9: a list holds the first one's.
_SENT = np.array(_matrix.PN(length=9, seed=1).generate(4 * 24)).reshape(4, 24)


def _bare_reader() -> Any:
    return _matrix.FrameReader(_matrix._framed())


def _ask_reader(o: Any) -> Any:
    """Push the four frames, and read what was compared."""
    for data in _SENT:
        o.push(_matrix._framed(data).bits())
    o.end()
    rate = o.true_fer()
    return rate.symbols, bool(np.isnan(rate.p_hat)), o.truth_counts().good


_CALLER_DATA: dict[str, CallerData] = {
    "BerMeter.set_truth": CallerData(
        lambda: _matrix.BerMeter(m=2),
        (Call((_matrix._BER_TRUTH,)),),
        _ask_ber,
        (0, "wrong_truth"),
    ),
    "FrameReader.add_truth": CallerData(
        _bare_reader, (Call((_SENT[0],)),), _ask_reader, (0, True, 0)
    ),
    "FrameReader.set_truth_pn": CallerData(
        _bare_reader, (Call((9,)),), _ask_reader, (0, True, 0)
    ),
}


def _caller_verdict(mut: Mutator, row: CallerData, make, feed) -> Verdict:
    """Is it the caller's data, and nothing else? For each value of the row:

    1. The blob is what it was before the call: nothing of it travels.
    2. So is every property: a setting would show in its own.
    3. A user gives the data, asks, saves, and restores into an object that
       was given none. That one says it has nothing to compare with.
    4. Given the data again, a restored object is the one that was saved: the
       data was all that it lacked.
    """
    for v in row.give:
        plain, given = _warm(make, feed), _built(make, feed, mut, v)
        if given.get_state() != plain.get_state():
            return Verdict("LOST", f"M{_show(v)} changes the blob")
        if _readback(given) != _readback(plain):
            return Verdict("LOST", f"M{_show(v)} changes a property")
        user = row.bare()
        _apply(user, mut, v)
        if row.ask(user) == row.none:
            return Verdict("LOST", f"M{_show(v)} is given and not used")
        other = row.bare()
        other.set_state(user.get_state())
        said = row.ask(other)
        if said != row.none:
            return Verdict("LOST", f"restored without it, it says {said!r}")
        again = make()
        again.set_state(given.get_state())
        _apply(again, mut, v)
        if _observe(again, mut, feed) != _observe(given, mut, feed):
            return Verdict("LOST", f"M{_show(v)} again does not make it whole")
    return Verdict("CALLER")


def _verdict(mut: Mutator) -> Verdict:
    if mut.handle:
        return Verdict("HANDLE")
    if mut.caller:
        row = _CALLER_DATA.get(mut.key)
        if row is None:
            return Verdict("UNPROBED", "caller_data with no _CALLER_DATA row")
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            return _aggregate(
                [
                    _caller_verdict(mut, row, make, feed)
                    for make, feed in _RECIPES[mut.cls]
                ]
            )
    if mut.kind == "c":
        return Verdict("C_ONLY", "no Python face to probe")
    recipes = _RECIPES.get(mut.cls)
    if not recipes:
        return Verdict("NO_RECIPE", "no row in test_state_serialization.CASES")
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        return _aggregate([probe(mut, make, feed) for make, feed in recipes])


_CHILD = """\
import sys, warnings
warnings.simplefilter("ignore")
from doppler.tests import test_mutator_state as g
m = next(m for m in g._MUTATORS if m.key == sys.argv[1])
print("PROBING", flush=True)
v = g._verdict(m)
print("VERDICT", v.name, flush=True)
print(v.detail, flush=True)
"""

# A death the PROBE caused: a fault in the C it called, or an abort from a
# check inside it. Not SIGKILL or SIGTERM, which come from outside (an OOM
# kill, a timeout), and not an exit status, which is Python failing.
_CRASH_SIGNALS = frozenset(
    getattr(signal, s)
    for s in ("SIGSEGV", "SIGBUS", "SIGILL", "SIGFPE", "SIGABRT")
    if hasattr(signal, s)
)


def _died_of_a_crash(returncode: int) -> bool:
    if os.name == "nt":  # an error-class NTSTATUS: 0xC0000005 and kin
        return returncode >= 0xC0000000
    return returncode < 0 and -returncode in _CRASH_SIGNALS


def _verdict_in_a_child(mut: Mutator) -> Verdict:
    """The verdict of a mutator listed CRASHES, from a process of its own.

    Its probe takes the interpreter down with it (#2095), so it cannot run
    in the gate's process. Asked in a child, a crash-signal death after the
    ``PROBING`` sentinel is CRASHES; any other failure is an error carrying
    the END of the child's stderr; and an answer is whatever the probe now
    reads, which makes a fixed entry stale like any other."""
    import doppler

    env = dict(os.environ)
    # The child imports the same doppler as this process: the coverage job
    # runs from a copied tree that nothing else on the path names.
    pkg = str(Path(doppler.__file__).resolve().parents[1])
    env["PYTHONPATH"] = os.pathsep.join(
        [pkg, *filter(None, [env.get("PYTHONPATH")])]
    )
    run = subprocess.run(
        [sys.executable, "-c", _CHILD, mut.key],
        capture_output=True,
        text=True,
        env=env,
        timeout=600,
    )
    out = run.stdout.splitlines()
    if "PROBING" in out and _died_of_a_crash(run.returncode):
        return Verdict("CRASHES", f"died by exit {run.returncode}")
    if run.returncode != 0 or not any(x.startswith("VERDICT ") for x in out):
        tail = " | ".join(run.stderr.strip().splitlines()[-3:])
        return Verdict(
            "ERROR",
            f"the child exited {run.returncode} without a crash signal: "
            f"{tail}",
        )
    at = next(i for i, x in enumerate(out) if x.startswith("VERDICT "))
    return Verdict(out[at].split(" ", 1)[1], "".join(out[at + 1 : at + 2]))


@pytest.mark.parametrize("mut", _MUTATORS, ids=lambda m: m.key)
def test_a_mutator_value_is_state_or_listed_exactly(mut: Mutator) -> None:
    listed = _listed().get(mut.key)
    if listed is not None and listed[0] == "CRASHES":
        got = _verdict_in_a_child(mut)
    else:
        got = _verdict(mut)
    if got.name in PASSING:
        assert listed is None, (
            f"{mut.key} now {got.name}: delete its stale entry "
            f"'{listed[0]}' from {LIST.name}"
        )
        return
    assert listed is not None, (
        f"{mut.key}: {got.name} ({got.detail}). Its value is not shown to "
        f"travel in the state blob. Make get_state/set_state carry it, or "
        f"list it in {LIST.name} as `{mut.key}  {got.name}  <reason>`."
    )
    assert listed[0] == got.name, (
        f"{mut.key} is listed {listed[0]} but reads {got.name} ({got.detail})"
    )
    assert listed[1], f"{mut.key}: a listed {got.name} needs a reason"


def test_discovery_sees_every_matrix_class() -> None:
    """Fail closed: every class the serialization matrix builds must be one
    discovery found. A root that misses objects/ finds no classes, and the
    parametrized gate above then has nothing to check -- a pass by absence,
    which is what the coverage job's copied tree produced."""
    found = {d.cls for d in _serializable()}
    assert found, f"no serializable class found under {ROOT / 'objects'}"
    missing = sorted(c for c in _RECIPES if c not in found)
    assert not missing, f"matrix classes discovery missed: {missing}"
    assert _MUTATORS, "no mutator discovered"


def test_every_serializable_class_resolves_to_its_type_and_stub() -> None:
    """Discovery reads the type Python gets and the stub that declares it;
    a class missing either would contribute no mutators at all."""
    unresolved = []
    for d in _serializable():
        try:
            assert isinstance(python_type(d.cls), type)
        except (KeyError, AttributeError, ImportError) as e:
            unresolved.append(f"{d.cls}: {e!r}")
    assert not unresolved, unresolved


def test_only_a_handle_calls_own_on_form_is_a_handle() -> None:
    """``dp_dll_set_telemetry_on`` attaches what ``set_telemetry`` does; a
    setter that only ends in ``_on`` is still one Python cannot probe."""
    handles = {"set_telemetry"}
    assert _is_handle_on("dp_dll_set_telemetry_on", "dll", handles)
    assert not _is_handle_on("dp_dll_set_aid_on", "dll", handles)
    assert not _is_handle_on("dp_dll_set_telemetry", "dll", handles)
    assert not _is_handle_on("dp_dll_set_telemetry_on", "dll", set())


def test_caller_data_is_declared_with_a_reason_and_a_row() -> None:
    """The manifest names the method and says why; the row says what a user
    does with it. One without the other is refused."""
    named = {
        f"{d.cls}.{m['name']}": m["caller_data"]
        for d in _serializable()
        for part in (d.view or {}, d.cfg)
        for m in part.get("methods", [])
        if "caller_data" in m
    }
    assert set(named) == set(_CALLER_DATA)
    assert all(isinstance(w, str) and w.strip() for w in named.values())


class _Meter:
    """An object with data to compare with, and one fault at a time."""

    def __init__(self, fault: str = "") -> None:
        self._fault = fault
        self._count, self._sent, self._limit = 0, b"", 3

    @property
    def limit(self) -> int:
        return self._limit

    def set_sent(self, sent: bytes) -> None:
        self._sent = sent
        if self._fault == "setting":
            self._limit = len(sent)

    def push(self) -> None:
        self._count += 1

    def right(self) -> int | None:
        if self._fault == "zero" and not self._sent:
            return 0
        return self._count if self._sent else None

    def get_state(self) -> bytes:
        extra = self._sent if self._fault == "travels" else b""
        return bytes([self._count]) + extra

    def set_state(self, blob: bytes) -> None:
        self._count, sent = blob[0], blob[1:]
        if self._fault == "forgets":
            self._count = 0
        self._sent = sent


@pytest.mark.parametrize(
    ("fault", "says"),
    [
        ("", ""),
        ("travels", "changes the blob"),
        ("setting", "changes a property"),
        ("zero", "restored without it, it says 0"),
        ("forgets", "does not make it whole"),
    ],
)
def test_caller_data_has_to_be_that_and_no_more(fault: str, says: str) -> None:
    """Data that travels, a call that sets something else too, an answer
    that looks like a result, a restore that loses more: each is refused."""
    row = CallerData(
        lambda: _Meter(fault), (Call((b"abcd",)),), lambda o: o.right(), None
    )
    got = _caller_verdict(
        Mutator("_Meter", "_meter", "set_sent", "method"),
        row,
        lambda: _Meter(fault),
        lambda o, _: o.push() or np.zeros(0),
    )
    if fault:
        assert got.name == "LOST"
        assert says in got.detail
    else:
        assert got.name == "CALLER"


def test_every_entry_names_a_mutator() -> None:
    known = {m.key for m in _MUTATORS}
    stale = sorted(k for k in _listed() if k not in known)
    assert not stale, f"{LIST.name} names no such mutator: {stale}"


def test_the_list_names_each_mutator_once() -> None:
    """A key written twice is two claims about one mutator, and only one
    of them can be its verdict: refused, rather than the last one winning."""
    keys = [e.key for e in _entries()]
    twice = sorted({k for k in keys if keys.count(k) > 1})
    assert not twice, f"{LIST.name} lists these more than once: {twice}"


def test_the_list_only_holds_listable_verdicts() -> None:
    bad = {k: v for k, (v, _) in _listed().items() if v not in LISTABLE}
    assert not bad, f"verdicts a list may not hold: {bad}"


@pytest.mark.parametrize(
    ("returncode", "crash"),
    [
        (-int(signal.SIGSEGV), True),
        (-int(signal.SIGABRT), True),
        (-int(signal.SIGKILL) if hasattr(signal, "SIGKILL") else -9, False),
        (1, False),  # an uncaught Python exception
        (0, False),
    ],
)
def test_only_a_crash_signal_reads_crashes(
    returncode: int, crash: bool
) -> None:
    """An OOM kill (SIGKILL) and a Python failure (exit 1) are not the
    probe crashing, so neither may read as the listed CRASHES."""
    if os.name == "nt":
        pytest.skip("POSIX signal numbers")
    assert _died_of_a_crash(returncode) is crash


# ── the rules that classify a method by its header and its manifest ──────────
#
# Unit tests over synthetic text, so each sabotage is a string this file owns:
# the derivation is proved on the decoys it must reject, not only on the real
# headers, which a refactor could break without a test noticing.


@pytest.mark.parametrize(
    "text, expect",
    [
        ("size_t dp_x_q (const dp_x_state_t *s, size_t n);", True),
        ("size_t dp_x_q (dp_x_state_t *s, size_t n);", False),
        ("float dp_x_q (const float *x, size_t n);", False),
        ("// size_t dp_x_q (const dp_x_state_t *s);", False),
        ("/* size_t dp_x_q (const dp_x_state_t *s); */", False),
        ("size_t dp_x_q (const dp_x_state_t *s);\n", True),
        ("size_t dp_x_q (\n    const dp_x_state_t *s,\n    size_t n);", True),
        ("size_t dp_x_q (const dp_x_state_t *s) { return 0; }", False),
        ("size_t dp_x_other (const dp_x_state_t *s);", False),
        ("", False),
    ],
    ids=[
        "const state",
        "non-const state",
        "const float data, not a state",
        "line-comment decoy",
        "block-comment decoy",
        "declaration with a trailing newline",
        "multi-line prototype",
        "a definition, not a declaration",
        "a different name",
        "missing declaration",
    ],
)
def test_const_state_query_takes_only_a_declared_const_state(text, expect):
    """The derivation reads the declaration the header binds, only that."""
    assert _const_state_query(text, "dp_x_q") is expect


def test_an_out_parameter_is_out_only_when_the_manifest_declares_it():
    """`out = true` in the manifest is the declaration; a name is not."""
    declared = {
        "name": "x",
        "methods": [
            {
                "name": "fill",
                "params": [{"name": "row", "type": "float[]", "out": True}],
            },
            {
                "name": "row_only",
                "params": [{"name": "row", "type": "float[]"}],
            },
        ],
    }
    d = Declared("X", "x", declared, None)
    assert _outs(d, "fill") == ("row",)
    # Same parameter name, not declared out: not an out buffer.
    assert _outs(d, "row_only") == ()
    assert _outs(d, "absent") == ()


@pytest.mark.parametrize(
    ("stub", "required", "defaulted"),
    [
        pytest.param(
            "def step(self, x: float, /) -> None: ...",
            ["x"],
            [],
            id="positional-only",
        ),
        pytest.param(
            "def f(self, a: int, /, b: int, c: int = 1, *, d: int)"
            " -> None: ...",
            ["a", "b", "d"],
            ["c"],
            id="mixed",
        ),
        pytest.param(
            "def g(self, a: int, b: int = 2, /) -> None: ...",
            ["a"],
            ["b"],
            id="positional-only-defaulted",
        ),
        pytest.param(
            "def h(self, x: float) -> None: ...", ["x"], [], id="plain"
        ),
    ],
)
def test_a_stub_signature_reads_positional_only_parameters(
    stub: str, required: list[str], defaulted: list[str]
) -> None:
    """jm 0.108.0 stubs end positional-only parameters with `/`; they are
    still the method's parameters, or the method is skipped unprobed."""
    f = ast.parse(stub).body[0]
    assert isinstance(f, ast.FunctionDef)
    req, opt = _signature(f.args)
    assert [p.name for p in req] == required
    assert [p.name for p in opt] == defaulted


def test_a_served_row_that_loses_stays_red_beside_a_refusing_row() -> None:
    # One flavor refuses the member (the declared D3 refusal), another
    # serves it and LOSES the value: the aggregate is LOST, never the
    # refusing row's UNPROBED (#2752 step 4c review: the gate's own test).
    refusing = Verdict("UNPROBED", _REFUSES_EVERY_VALUE)
    assert _aggregate([refusing, Verdict("LOST", "drops it")]).name == "LOST"
    assert _aggregate([Verdict("LOST", "drops it"), refusing]).name == "LOST"
    # A row that refused some other way is not left out: beside a reader it
    # keeps the aggregate from reading as a pass.
    other = Verdict("UNPROBED", _REFUSES_OTHERWISE)
    assert _aggregate([other, Verdict("READS")]).name == "UNPROBED"
    assert _aggregate([refusing, Verdict("READS")]).name == "READS"


def test_a_refused_read_leaves_the_row_out() -> None:
    """A row whose getter refuses the read (keep_surface off the continuous
    search) is the same left-out row as one refusing every write; a read
    that works returns the value and no verdict."""

    class Refuses:
        @property
        def keep(self):
            raise AttributeError("keep: only the continuous search")

    class Serves:
        keep = 0

    _value, verdict = _current("keep", Refuses())
    assert verdict == Verdict("UNPROBED", _REFUSES_EVERY_VALUE)
    assert _aggregate([verdict, Verdict("TRAVELS")]).name == "TRAVELS"
    assert _current("keep", Serves()) == (0, None)


def test_an_undeclared_attribute_error_on_a_read_stays_red() -> None:
    """Python's own AttributeError (a missing attribute, a typo) names no
    member first: the read raises, and the row is not left out."""

    class Broken:
        @property
        def keep(self):
            raise AttributeError("'Broken' object has no attribute '_x'")

    with pytest.raises(AttributeError):
        _current("keep", Broken())
    assert not _is_flavor_refusal("keep", AttributeError("'X' has no 'y'"))


def test_a_row_with_no_candidate_is_not_left_out() -> None:
    """An empty candidate list tried nothing, so it refused nothing: the
    row is UNPROBED by other means and stays in the aggregate. A row that
    tried values and saw only the declared refusal is the one left out."""

    class Obj:
        def go(self, v):
            raise ValueError("go: only a search")

    mut = Mutator(cls="Obj", comp="obj", name="go", kind="method")
    _, _, _, flavor_only = _accepted(mut, Obj, lambda o, n: None, [])
    assert flavor_only is False
    _, _, _, flavor_only = _accepted(
        mut, Obj, lambda o, n: None, [Call(args=(1,)), Call(args=(2,))]
    )
    assert flavor_only is True


def test_a_value_refusal_on_a_served_flavor_keeps_the_row() -> None:
    """Every value refused as out of range ("name: must ..."), on a flavor
    that serves the member: that row observed a refusal of VALUES, so it is
    not left out as one its object does not serve."""

    class Obj:
        def go(self, v):
            raise ValueError("go: must lie in 0..1")

    mut = Mutator(cls="Obj", comp="obj", name="go", kind="method")
    _, _, _, flavor_only = _accepted(
        mut, Obj, lambda o, n: None, [Call(args=(2,)), Call(args=(3,))]
    )
    assert flavor_only is False


def test_a_parameterless_inert_call_reads_even_returning_nothing() -> None:
    """``Ofdm.check``: raises or returns None, changes nothing observable.

    No parameter means no value that could fail to travel, so the probe's
    inertness (blob, readbacks, continuation, all equal to the uncalled twin)
    is the whole question. The same call that CHANGES something is not
    excused: it is judged as any mutator.
    """

    class Quiet:
        def __init__(self):
            self.n = 0

        def validate(self):
            return None

        @property
        def count(self):
            return self.n

        def get_state(self):
            return bytes([self.n])

        def set_state(self, blob):
            self.n = blob[0]

    class Moves(Quiet):
        def validate(self):
            self.n += 1

    mut = Mutator(cls="Obj", comp="obj", name="validate", kind="method")
    calls = [Call(args=())]
    quiet, _ = _judge(
        mut,
        Quiet,
        lambda o, n: None,
        calls,
        valued=False,
        may_read=True,
        no_value=True,
    )
    assert quiet.name == "READS"
    off, _ = _judge(
        mut,
        Quiet,
        lambda o, n: None,
        calls,
        valued=False,
        may_read=True,
    )
    assert off.name == "UNPROBED", "without the rule it is unprobed"
    # The negative control: the same shape, parameterless, but the call MOVES
    # the blob and a readback. The rule must not excuse it.
    moves, _ = _judge(
        mut,
        Moves,
        lambda o, n: None,
        calls,
        valued=False,
        may_read=True,
        no_value=True,
    )
    assert moves.name != "READS", "a parameterless call that moves state"
    assert moves.name == "TRAVELS", "judged as any mutator: its value travels"


def test_an_empty_candidate_list_is_unprobed_by_other_means() -> None:
    """End to end through _judge: no candidate tried is UNPROBED with the
    reason that keeps the row in the aggregate, not the left-out one."""

    class Obj:
        def go(self, v):
            return None

    mut = Mutator(cls="Obj", comp="obj", name="go", kind="method")
    verdict, vals = _judge(
        mut, Obj, lambda o, n: None, [], valued=False, may_read=False
    )
    assert vals == []
    assert verdict == Verdict("UNPROBED", _REFUSES_OTHERWISE)


def test_only_the_declared_refusal_reads_as_a_flavor_refusal() -> None:
    assert _is_flavor_refusal("eta", AttributeError("eta: only a search"))
    # A bad value on a flavor that serves the member is a value refusal.
    assert not _is_flavor_refusal(
        "set_carrier_freq_hz",
        ValueError("set_carrier_freq_hz: must be 0 (no carrier) or finite"),
    )
    assert _is_flavor_refusal(
        "push", ValueError("push: only a detector or a search pushes")
    )
    assert not _is_flavor_refusal("push", ValueError("bad length"))
    assert not _is_flavor_refusal("push", TypeError("push: wrong type"))
    assert not _is_flavor_refusal("push", RuntimeError("push: crashed"))
