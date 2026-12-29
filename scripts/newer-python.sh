#!/bin/sh
# newer-python.sh -- run a script that reads TOML, on a Python that can.
#
#   sh scripts/newer-python.sh <script> [<argument>...]
#
# The Makefile asks scripts/python_versions.py for UV_PYTHON while it is being
# read, before any venv. The python3 on PATH answers when it can: it needs
# 3.9, the floor of doppler's scripts, and tomllib (3.11) or tomli. Ubuntu
# 22.04's 3.10 has neither, AlmaLinux 8's is 3.6, and a clean one has none
# (doppler#4249). Then uv runs the script on 3.11 or later, which it finds or
# fetches.
#
# python3 is started once: it looks for a parser and goes on to the script,
# so a machine whose python3 will do pays for no trial run. It cannot loop,
# because uv is asked for a version and its Python runs the script itself.
# --no-project makes no .venv, and --no-config lets a uv answer that is not at
# the pin. UV names the uv, as it does for make.
set -eu

# An exit code of its own, told apart from the script's.
too_old=86
run='import sys
try:
    if sys.version_info < (3, 9):
        raise ImportError
    try:
        import tomllib
    except ImportError:
        import tomli
except ImportError:
    sys.exit(86)
import os, runpy
del sys.argv[0]
sys.path[0] = os.path.dirname(os.path.abspath(sys.argv[0]))
runpy.run_path(sys.argv[0], run_name="__main__")'

have=none
if command -v python3 >/dev/null 2>&1; then
    rc=0
    python3 -c "$run" "$@" || rc=$?
    [ "$rc" -eq "$too_old" ] || exit "$rc"
    have=$(python3 -c 'import sys; print("%d.%d" % sys.version_info[:2])')
fi
uv=$(command -v "${UV:-uv}" 2>/dev/null) || {
    echo "make: doppler's scripts need Python 3.11 or later (python3 here:" \
        "$have), and there is no uv to bring one. make install-deps" \
        "installs uv" >&2
    exit 1
}
exec "$uv" run --no-config --no-project --python '>=3.11' python "$@"
