- **`make` works where `python3` is older than 3.11, or missing.** On Ubuntu
    22.04 (3.10) every goal began with a `tomli` traceback and left uv to pick
    a Python by itself. The script that names the Python now runs on a newer
    one from uv, and one line says so where there is no uv (#4249).
