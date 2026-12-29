"""Exit 0 when the Python that runs this can run plot.py, else 1.

`make plot` asks this before it runs plot.py, and install-deps before it
leaves a .venv/ alone, so the two cannot disagree. Written for any Python 3:
one that is too old has to get as far as saying so.
"""

import importlib.util
import sys

NEEDS = ("numpy", "matplotlib")

sys.exit(
    sys.version_info < (3, 9)
    or not all(importlib.util.find_spec(name) for name in NEEDS)
)
