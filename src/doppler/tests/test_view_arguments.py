"""A view asks for no argument that it could fill in itself.

A view is a second constructor over an object, for one use of it: its settings
are what that use leaves open. The 415.1 ones asked for three that their help
told everybody to leave alone (#4267). An argument like that belongs to the
general class, and the view passes its default.
"""

from __future__ import annotations

import re
import sys
from typing import Any

from doppler.tests._repo import repo_root

if sys.version_info >= (3, 11):
    import tomllib
else:
    import tomli as tomllib

OBJECTS = repo_root(__file__) / "objects"
LEAVE = re.compile(r"\bleave\s+(it|this|them|these)\s+alone\b", re.I)


def _told_to_leave(manifest: dict[str, Any]) -> list[str]:
    """`Class.argument` for each argument of a view with such a help."""
    return [
        f"{view['class_name']}.{arg['name']}"
        for obj in manifest.values()
        if isinstance(obj, dict)
        for view in obj.get("views", [])
        for arg in view.get("init_params", [])
        if LEAVE.search(arg.get("doc", ""))
    ]


def test_no_view_asks_for_what_it_says_to_leave_alone():
    views = 0
    found = []
    for path in sorted(OBJECTS.glob("*.toml")):
        manifest = tomllib.loads(path.read_text(encoding="utf-8"))
        views += sum(
            len(obj.get("views", []))
            for obj in manifest.values()
            if isinstance(obj, dict)
        )
        found += _told_to_leave(manifest)
    assert views > 0, "no view was read, so nothing was checked"
    assert not found, (
        f"{', '.join(found)}: a view passes the default itself, and the "
        "general class keeps the argument"
    )


def test_the_help_that_was_there_is_found():
    """The control: the 415.1 receiver's own, as it was."""
    arg = {"name": "conf", "doc": "Leave it alone. Confidence of fer()'s."}
    fine = {"name": "code", "doc": "The mission's spreading code."}
    view = {"class_name": "Ccsds415Receiver", "init_params": [fine, arg]}
    assert _told_to_leave({"x": {"views": [view]}}) == [
        "Ccsds415Receiver.conf"
    ]
