"""Version helpers shared by the bench-interpreter tests.

Kept in one place so the two test modules derive the same off-patch value
from the declared interpreter, and cannot drift apart.
"""

from __future__ import annotations


def off_patch(version: str) -> str:
    """The same minor with the next patch: a venv the check must refuse.

    >>> off_patch("3.13.13")
    '3.13.14'
    """
    major, minor, patch = version.split(".")
    return f"{major}.{minor}.{int(patch) + 1}"
