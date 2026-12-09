#!/bin/sh
# ci-run's in-container bootstrap: provide the pinned uv the way CI's
# setup-uv action does, then run the command it was given (doppler#3433).
#
# The pinned CI image carries the toolchain but not uv: every CI job gets uv
# from .github/actions/setup-uv, a step that runs before make. `make ci-run`
# runs make straight in the image, so any target whose recipe calls uv --
# warnings-check, lint, gates -- died on `uv: not found` before compiling,
# and "reproduce CI locally" reproduced nothing. This is that step, for the
# container.
#
# Usage (from the Makefile only):
#   UV_VERSION=<pin> ci-run-bootstrap.sh <state-dir> <command...>
#
# UV_VERSION is pyproject.toml's [tool.uv] required-version (`make -s
# print-uv-version`), so this installs exactly the uv CI's setup-uv
# installs, never "latest". It has no default: one would be a second
# copy of the pin.
# <state-dir> is the container's own build tree (CI_BUILD_DIR): uv and its
# cache live there, once, and are reused by the next run. Python downloads
# do not (see UV_PYTHON_INSTALL_DIR below). The container runs as the host
# user with no writable HOME, so nothing may default to ~.
set -eu
: "${UV_VERSION:?ci-run passes UV_VERSION, the pin}"
state=${1:?state dir}
shift
bin="$state/uv-bin"
# The fetch, its retries and the read-back live in install-uv-pin.sh, which
# `make install-deps` runs on a dev box too (doppler#3658): one
# implementation of "install the pinned uv", not two.
sh "$(dirname "$0")/install-uv-pin.sh" "$bin"
export PATH="$bin:$PATH"
export UV_CACHE_DIR="$state/uv-cache"
# Not under $state: uv writes ABSOLUTE links into this dir (the minor-version
# alias, cpython-3.14-linux-x86_64-gnu -> /w/build-ci/uv-python/...). Inside
# the bind mount they name a path the host does not have, so the host's jm
# status snapshot dies on the dangling link and reports it as drift (#3589).
# The price is one Python download per ci-run, since the container is --rm.
export UV_PYTHON_INSTALL_DIR="/tmp/doppler-uv-python"
export HOME="$state/home"
mkdir -p "$HOME"
exec "$@"
