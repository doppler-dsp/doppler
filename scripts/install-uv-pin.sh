#!/bin/sh
# Provide the pinned uv in <bin-dir>, unless a uv at the pin is already
# there or first on PATH (doppler#3658, doppler#3433).
#
# Usage (from the Makefile and scripts/ci-run-bootstrap.sh only):
#   UV_VERSION=<pin> install-uv-pin.sh <bin-dir>
#
# UV_VERSION is pyproject.toml's [tool.uv] required-version (`make -s
# print-uv-version`), so this installs exactly the uv CI's setup-uv
# installs, never "latest". It has no default: one would be a second copy
# of the pin.
#
# The callers:
#   make install-uv-pin   a dev box, <bin-dir> = ~/.local/bin, astral's own
#                         default; run by `make install-deps`
#   make bench-ready      a bench box, <bin-dir> = BENCH_UV_BIN, a directory
#                         of its own holding only uv and uvx (UV_BIN_ONLY=1)
#   ci-run-bootstrap.sh   the ci-run container, <bin-dir> = its build tree
#
# A uv already at the pin is left alone, whichever it is: the one in
# <bin-dir>, or the first `uv` on PATH (setup-uv's in CI, or a package
# manager's that happens to match). UV_BIN_ONLY=1 drops the PATH case: the
# pin is then written into <bin-dir> whatever PATH holds, for a caller that
# runs uv by its absolute path (make bench-ready's BENCH_UV_BIN), where a PATH
# uv at the pin would be left alone and <bin-dir> never written.
#
# Otherwise astral's versioned installer writes the standalone build into
# <bin-dir>, replacing a uv of another
# version there; a uv elsewhere on PATH (pacman, brew, pipx) is not
# touched, and cannot `self update` anyway. Whether <bin-dir> wins on PATH
# is the caller's to check: this script only answers for <bin-dir>.
#
# Exit 0 when <bin-dir>/uv (or the PATH uv it left alone) is the pin;
# non-zero when the fetch fails twice or the installed uv reads back as
# another version.
set -eu
: "${UV_VERSION:?pass UV_VERSION, the pin (make -s print-uv-version)}"
bin=${1:?bin dir}
# `uv --version` prints "uv <version>" and may add a build suffix, so the
# version is compared as a field, never as the whole line.
version_of() { "$1" --version 2>/dev/null | awk '{print $2}'; }

if [ "$(version_of "$bin/uv")" = "$UV_VERSION" ]; then
  echo "install-uv-pin: $bin/uv is uv $UV_VERSION, the pin; left alone" >&2
  exit 0
fi
if [ -z "${UV_BIN_ONLY:-}" ]; then
  on_path=$(command -v uv 2>/dev/null || true)
  if [ -n "$on_path" ] && [ "$(version_of "$on_path")" = "$UV_VERSION" ]; then
    echo "install-uv-pin: $on_path is uv $UV_VERSION, the pin; left alone" >&2
    exit 0
  fi
fi

was=$(version_of "$bin/uv")
mkdir -p "$bin"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Both fetches are retried, because a single astral.sh or GitHub timeout
# is not a doppler failure and must not sink a job: the reason
# .github/actions/setup-uv retries (its point 1, the v0.42.0 release
# stopped by one), and the curl flags docker/ci.Dockerfile uses. The
# installer is downloaded to a file with --fail, never piped, so an error
# page is never run as the installer. Its own binary download takes no curl
# flags, so the install as a whole is tried twice. UV_NO_MODIFY_PATH keeps
# it out of the shell profiles: PATH is the caller's business.
#
# UV_DISABLE_UPDATE, for a caller's own directory (UV_BIN_ONLY), skips the
# installer's receipt. There is one per user, and it names the uv that `uv
# self update` may move: written for a private copy, the user's own uv would
# refuse to update itself.
#
# --retry-all-errors is given only to a curl that has it (7.71): EL8's does
# not, and refuses the whole command (doppler#4250).
retry_all=--retry-all-errors
curl "$retry_all" --version >/dev/null 2>&1 || retry_all=
install_uv() {
  curl -fsSL --retry 5 ${retry_all:+"$retry_all"} --retry-delay 2 \
    "https://astral.sh/uv/${UV_VERSION}/install.sh" \
    -o "$tmp/uv-install.sh" \
    && UV_INSTALL_DIR="$bin" UV_NO_MODIFY_PATH=1 \
      UV_DISABLE_UPDATE="${UV_BIN_ONLY:+1}" \
      sh "$tmp/uv-install.sh" >/dev/null
}
install_uv || {
  echo "install-uv-pin: uv $UV_VERSION install failed; retrying" >&2
  sleep 5
  install_uv
} || {
  echo "install-uv-pin: uv $UV_VERSION could not be installed into $bin" >&2
  exit 1
}
got=$(version_of "$bin/uv")
[ "$got" = "$UV_VERSION" ] || {
  echo "install-uv-pin: installed uv is '$got', not $UV_VERSION" >&2
  exit 1
}
echo "install-uv-pin: $bin/uv is now uv $UV_VERSION (was ${was:-absent})" >&2
