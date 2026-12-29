#!/bin/sh
# uv-pin.sh -- print the uv version doppler pins.
#
#   sh scripts/uv-pin.sh [<pyproject.toml>]
#
# The pin is pyproject.toml's [tool.uv] required-version, and this is its one
# reader: make's UV_VERSION, uv-at-pin.sh, and the gate (check_uv_pin.py) all
# ask here. It is shell because the first to ask is a machine that has neither
# uv nor a Python new enough for doppler's scripts, and needs the pin to get
# the uv that brings one (doppler#4250).
#
# Only an exact ==X.Y.Z will do: two uv versions inside a range can write
# different lock bytes. Anything else exits 1 with the reason.
set -eu

value=$(awk '
    { sub(/\r$/, "") }
    /^[ \t]*\[/ { table = ($0 ~ /^[ \t]*\[tool\.uv\][ \t]*$/); next }
    table && /^[ \t]*required-version[ \t]*=[ \t]*"/ {
        sub(/^[^"]*"/, ""); sub(/".*/, ""); value = $0
    }
    END { print value }' "${1:-pyproject.toml}")
if [ -z "$value" ]; then
    echo "pyproject.toml has no [tool.uv] required-version" >&2
    exit 1
fi
if ! printf '%s\n' "$value" | grep -Eqx '==[0-9]+\.[0-9]+\.[0-9]+'; then
    echo "pyproject.toml: required-version = \"$value\" is not an exact" \
        '"==X.Y.Z" pin; two uv versions inside a range can write' \
        "different lock bytes" >&2
    exit 1
fi
printf '%s\n' "${value#==}"
