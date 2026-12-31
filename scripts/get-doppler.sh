#!/usr/bin/env bash
# ############################################################################
# EXECUTABLE: get-doppler.sh                                                 #
# ############################################################################
# Downloads and extracts the pre-built doppler C library (headers +
# libdoppler.a/.so, no toolchain needed) to an install prefix. A previous
# install at the same prefix is moved aside first, restored automatically if
# the new one fails a sanity check, and restorable on demand with --restore.
#
# Usage:
#   jrx get-doppler [OPTIONS]
#   scripts/get-doppler.sh [OPTIONS]
#
#   -p, --prefix DIR    Install prefix (default: $HOME/.local/doppler).
#   -v, --version X.Y.Z Pin a release (default: latest).
#   -R, --restore        Restore the previous install from its backup and
#                         exit -- no download.
#   -h, --help           Show this message.
#
#   DOPPLER_PREFIX / DOPPLER_VERSION env vars are equivalent to the flags
#   above; a flag, when given, wins over the matching env var.
#
#   No bare-positional PREFIX form: jrx's own calling convention is
#   `jrx SPEC [FUNCTION [ARGS...]]` -- a token right after `get-doppler`
#   would be consumed by jrx itself as a function name to call, never
#   reaching this script's own argument parsing. Always use --prefix.
# ############################################################################
set -euo pipefail

REPO="doppler-dsp/doppler"
PREFIX="${DOPPLER_PREFIX:-$HOME/.local/doppler}"
VERSION="${DOPPLER_VERSION:-}"
RESTORE=0

read -r -d '' HELP <<-'EOF' || true
	Usage: get-doppler.sh [OPTIONS]

	  Downloads and extracts the pre-built doppler C library (headers +
	  libdoppler.a/.so) to an install prefix -- no toolchain needed.

	  -p, --prefix DIR     Install prefix (default: $HOME/.local/doppler).
	  -v, --version X.Y.Z  Pin a release (default: latest).
	  -R, --restore         Restore the previous install from its backup
	                         and exit -- no download.
	  -h, --help            Show this message.

	  DOPPLER_PREFIX / DOPPLER_VERSION env vars work the same as the flags.
	  No bare-positional PREFIX form (jrx's own SPEC/FUNCTION/ARGS calling
	  convention would consume it before this script ever sees it) --
	  always use --prefix.

	  A previous install at PREFIX is moved aside to PREFIX/.get-doppler-backup
	  before a new one is extracted, restored automatically if the new install
	  fails a sanity check, and restorable any time with --restore.
EOF

# An option that takes a value, given last: say so, rather than let `set -u`
# end the script with "$2: unbound variable".
_need_value() {
	if [ $# -lt 2 ]; then
		echo "get-doppler: $1 needs a value -- see --help" >&2
		exit 1
	fi
}

while [ $# -gt 0 ]; do
	case "$1" in
	-p | --prefix)
		_need_value "$@"
		PREFIX="$2"
		shift 2
		;;
	--prefix=*)
		PREFIX="${1#*=}"
		shift
		;;
	-v | --version)
		_need_value "$@"
		VERSION="$2"
		shift 2
		;;
	--version=*)
		VERSION="${1#*=}"
		shift
		;;
	-R | --restore)
		RESTORE=1
		shift
		;;
	-h | --help)
		printf '%s\n' "$HELP"
		exit 0
		;;
	*)
		echo "get-doppler: unknown option: $1" >&2
		printf '%s\n' "$HELP" >&2
		exit 1
		;;
	esac
done

BACKUP_DIR="$PREFIX/.get-doppler-backup"

# Moves current/, PREFIX's doppler-owned dirs into $1 (a fresh empty dir),
# skipping any that don't exist. Used for both backup and restore.
# `if`, not `[ -e ] && mv`: with no bin/ that would be the function's status,
# and `set -e` would end the script at the call, halfway through a backup.
_move_doppler_dirs() {
	local dest="$1" src="$2"
	for d in include lib bin; do
		if [ -e "$src/$d" ]; then
			mv "$src/$d" "$dest/$d"
		fi
	done
}

_looks_like_install() {
	[ -f "$1/lib/libdoppler.a" ] && [ -d "$1/include" ]
}

# Refuse a prefix that's a git working tree root and not already a doppler
# install -- extracting include/lib/bin into an unrelated repo (e.g. a
# doppler source checkout at the same path the old default used) pollutes
# it with untracked files instead of erroring cleanly.
if [ -d "$PREFIX/.git" ] && ! _looks_like_install "$PREFIX"; then
	echo "get-doppler: refusing to extract into ${PREFIX} -- it looks like a git repository," >&2
	echo "get-doppler: not a doppler install. Pass a different --prefix." >&2
	exit 1
fi

if [ "$RESTORE" -eq 1 ]; then
	if ! _looks_like_install "$BACKUP_DIR"; then
		echo "get-doppler: no backup found at ${BACKUP_DIR} -- nothing to restore" >&2
		exit 1
	fi
	echo ">> restoring previous install from ${BACKUP_DIR}"
	rm -rf "${PREFIX:?}/include" "${PREFIX:?}/lib" "${PREFIX:?}/bin"
	_move_doppler_dirs "$PREFIX" "$BACKUP_DIR"
	echo "Restored to ${PREFIX}"
	exit 0
fi

OS="$(uname -s)"
ARCH="$(uname -m)"

case "${OS}/${ARCH}" in
Linux/x86_64) PLAT="linux-x86_64" ;;
# aarch64 is the conventional Linux uname -m for this architecture, but
# some environments (certain distros, emulation layers) report arm64
# instead -- same physical architecture, so accept both spellings.
Linux/aarch64 | Linux/arm64) PLAT="linux-aarch64" ;;
Darwin/arm64) PLAT="macos-arm64" ;;
*)
	echo "get-doppler: no pre-built tarball for ${OS}/${ARCH} yet -- available: linux-x86_64, linux-aarch64, macos-arm64" >&2
	echo "get-doppler: build from source instead (see quickstart.md#build-from-source), or if you only need" >&2
	echo "get-doppler: the Python bindings, 'pip install doppler-dsp' ships wheels for more platforms" >&2
	exit 1
	;;
esac

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

RELEASES="https://github.com/${REPO}/releases"

# Why the last curl failed, from its stderr in $work/err: its own words
# without the "curl: (22) " in front, or the shell's when curl did not run.
_why() {
	local why
	why="$(sed -n 's/^curl: ([0-9]*) //p' "$work/err")"
	printf '%s' "${why:-$(tail -n 1 "$work/err")}"
}

# The latest version is in the address releases/latest redirects to,
# .../releases/tag/vX.Y.Z. Not GitHub's API: that allows an address 60
# requests an hour, which one shared by many users runs out of (#3548).
if [ -z "$VERSION" ]; then
	if ! LATEST="$(curl -fsSLI -o /dev/null -w '%{url_effective}' \
		"${RELEASES}/latest" 2>"$work/err")"; then
		echo "get-doppler: could not look up the latest release ($(_why)) -- pick one from ${RELEASES} and pass --version X.Y.Z" >&2
		exit 1
	fi
	VERSION="${LATEST##*/releases/tag/v}"
	if ! [[ $VERSION =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
		echo "get-doppler: could not look up the latest release (no version in ${LATEST}) -- pick one from ${RELEASES} and pass --version X.Y.Z" >&2
		exit 1
	fi
fi

TARBALL="doppler-${VERSION}-${PLAT}.tar.gz"
URL="${RELEASES}/download/v${VERSION}/${TARBALL}"

echo ">> doppler v${VERSION} (${PLAT}) -> ${PREFIX}"
if ! curl -fsSL -o "${work}/${TARBALL}" "$URL" 2>"$work/err"; then
	echo "get-doppler: could not download ${URL} ($(_why)) -- try again, or pick a release that has it from ${RELEASES} and pass --version X.Y.Z" >&2
	exit 1
fi

BACKED_UP=0
if _looks_like_install "$PREFIX"; then
	OLD_VERSION=""
	[ -f "$PREFIX/lib/pkgconfig/doppler.pc" ] &&
		OLD_VERSION="$(sed -n 's/^Version: //p' "$PREFIX/lib/pkgconfig/doppler.pc")"
	echo ">> backing up previous install${OLD_VERSION:+ (v${OLD_VERSION})} to ${BACKUP_DIR}"
	rm -rf "${BACKUP_DIR:?}"
	mkdir -p "$BACKUP_DIR"
	_move_doppler_dirs "$BACKUP_DIR" "$PREFIX"
	BACKED_UP=1
fi

mkdir -p "$PREFIX"
BAD=""
if ! tar -xzf "${work}/${TARBALL}" -C "$PREFIX"; then
	BAD="could not extract ${TARBALL} into ${PREFIX}"
elif ! _looks_like_install "$PREFIX"; then
	BAD="extracted tarball doesn't look like a valid install (missing lib/libdoppler.a)"
fi
if [ -n "$BAD" ]; then
	echo "get-doppler: ${BAD} -- try again, or pass another --version X.Y.Z" >&2
	if [ "$BACKED_UP" -eq 1 ]; then
		echo "get-doppler: rolling back to the previous install" >&2
		rm -rf "${PREFIX:?}/include" "${PREFIX:?}/lib" "${PREFIX:?}/bin"
		_move_doppler_dirs "$PREFIX" "$BACKUP_DIR"
	fi
	exit 1
fi

echo ""
echo "Installed to ${PREFIX}"
if [ "$BACKED_UP" -eq 1 ]; then
	echo "Previous install backed up to ${BACKUP_DIR} -- restore it with:"
	echo "  get-doppler.sh --prefix \"${PREFIX}\" --restore"
fi
echo ""
echo "  CMake:      cmake -B build -DCMAKE_PREFIX_PATH=\"${PREFIX}\""
echo "  pkg-config: export PKG_CONFIG_PATH=\"${PREFIX}/lib/pkgconfig\""
echo "  Plain cc:   cc example.c -I\"${PREFIX}/include\" \"${PREFIX}/lib/libdoppler.a\" -lm -lpthread -o example"
echo ""
echo "See https://doppler-dsp.github.io/doppler/install/c/ for the full"
echo "find_package / pkg-config integration guide."
