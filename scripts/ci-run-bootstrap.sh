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
# `uv --version` prints "uv <version>" and may add a build suffix, so the
# version is compared as a field, never as the whole line.
have() { "$bin/uv" --version 2>/dev/null | awk '{print $2}'; }
if [ "$(have)" != "$UV_VERSION" ]; then
  mkdir -p "$bin"
  # Both fetches are retried, because a single astral.sh or GitHub timeout
  # is not a doppler failure and must not sink a job: the reason
  # .github/actions/setup-uv retries (its point 1, the v0.42.0 release
  # stopped by one), and the curl flags docker/ci.Dockerfile uses. The
  # installer is downloaded to a file with --fail, never piped, so an
  # error page is never run as the installer. Its own binary download
  # takes no curl flags, so the install as a whole is tried twice.
  install_uv() {
    curl -fsSL --retry 5 --retry-all-errors --retry-delay 2 \
      "https://astral.sh/uv/${UV_VERSION}/install.sh" \
      -o "$state/uv-install.sh" \
      && UV_INSTALL_DIR="$bin" UV_NO_MODIFY_PATH=1 \
        sh "$state/uv-install.sh" >/dev/null
  }
  install_uv || {
    echo "ci-run-bootstrap: uv $UV_VERSION install failed; retrying" >&2
    sleep 5
    install_uv
  }
  [ "$(have)" = "$UV_VERSION" ] || {
    echo "ci-run-bootstrap: installed uv is $(have), not $UV_VERSION" >&2
    exit 1
  }
fi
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
