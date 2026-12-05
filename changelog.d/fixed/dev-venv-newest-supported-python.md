- **A fresh checkout or worktree sets up on a box with Python 3.15.**
    `make` now builds the dev venv on the newest supported Python (3.14),
    read from the classifiers, instead of the newest interpreter installed,
    which had no pillow wheel (#3303, #3049). `UV_PYTHON` still overrides it.
