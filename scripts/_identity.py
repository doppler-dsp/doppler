"""The one shape check for a placeholder git identity.

A commit that carries a placeholder identity (``t <t@t>``) is published with
it, and no mailbox or bot noreply address has a single-label domain, so the
shape alone tells a placeholder from a real owner. Two gates use the rule:
``make train`` refuses to land a commit that carries one, and the commit-range
leg (``make lint-commit-hostnames``) refuses it on a branch before it is
pushed. The range leg imports this function; ``train.py`` keeps an inline copy
(see below).

A shape check, not validation: ``t@t.`` passes, and that is accepted.

``scripts/train.py`` is vendored verbatim from the canonical copy upstream, so
it cannot import this module here, and it keeps its own inline copy of the same
one-line rule. That duplicate is a carve-out: the canonical copy should import
this module once the change lands upstream, and only then is the rule in one
place.

>>> placeholder_email("t@t")
True
>>> placeholder_email("t.t")
True
>>> placeholder_email("owner@example.com")
False
>>> placeholder_email("noreply@users.noreply.example")
False
"""

from __future__ import annotations


def placeholder_email(email: str) -> bool:
    """Whether *email* is a placeholder by shape.

    A placeholder has no ``@`` at all, or its domain (the part after the last
    ``@``) contains no dot: ``t@t`` and ``me@localhost`` are placeholders. A
    real mailbox and a bot noreply address both have a dotted domain.

    >>> placeholder_email("me@localhost")
    True
    >>> placeholder_email("bot@bots.example.org")
    False
    """
    return "@" not in email or "." not in email.rpartition("@")[2]
