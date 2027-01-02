#!/usr/bin/env bash
# ############################################################################
# EXECUTABLE: get-doppler.sh                                                 #
# ############################################################################
# Downloads and extracts the pre-built doppler C library (headers +
# libdoppler.a/.so, no toolchain needed) to an install prefix, which other
# programs may share. A previous install there is moved aside, put back if the
# new one does not go in, and restorable on demand with --restore.
#
# What it touches in the prefix (doppler#4290): only files that doppler
# installed. Everything it keeps for itself is in PREFIX/.get-doppler:
#   files     the list of what is installed
#   backup/   the previous install, laid out like the prefix
# and, while an install or a restore is under way:
#   lock      a link to the number of the process that does it
#   new/ old/ the new release, and the files it replaces
#   moving    a link to where the new files come from, new or backup, from
#             the first move to the last; then it is renamed to done
#   landing   there once the old files are out and the new ones go in
# So a run that was killed is undone, or finished, by the next one.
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

	  Only doppler's own files in PREFIX are touched. Those of a previous
	  install move to PREFIX/.get-doppler/backup; they are put back if the
	  new install fails, and any time with --restore.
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

PREFIX="${PREFIX:-$HOME/.local/doppler}"
VERSION="${VERSION#v}"
STATE="$PREFIX/.get-doppler"
unset CDPATH
export LC_ALL=C # one order for sort and comm
umask 022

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

work="$(mktemp -d)"
LOCKED=0
trap _finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

_cannot_write() {
	echo "get-doppler: cannot write to $1 -- run it with sudo, or pass another --prefix" >&2
	exit 1
}

_exists() { [ -e "$1" ] || [ -L "$1" ]; }

# Moves the files listed in $1 from folder $2 to folder $3.
_move() {
	local f
	while IFS= read -r f; do
		mkdir -p "$3/${f%/*}" && mv -f "$2/$f" "$3/$f" || return 1
	done <"$1"
}

# Undoes a _move that stopped anywhere. Of a file in both folders the one in
# $2 is whole: mv renames within a file system, and across two it deletes the
# original only after the copy is complete. So $3 has at most half a copy.
_unmove() {
	local f rc=0
	while IFS= read -r f; do
		if _exists "$2/$f"; then
			rm -f "$3/$f" || rc=1
		elif _exists "$3/$f"; then
			mv -f "$3/$f" "$2/$f" || rc=1
		fi
	done <"$1"
	return "$rc"
}

# Removes the folders of doppler's own that the files in $1 left empty.
_prune() {
	local f d
	while IFS= read -r f; do
		d="${f%/*}"
		while [[ $d =~ ^\./(include|lib/cmake|share/doc)/doppler(/|$) ]]; do
			rmdir "$PREFIX/$d" 2>/dev/null || break
			d="${d%/*}"
		done
	done <"$1"
}

# Puts back the install that a stopped _swap was replacing. Can itself be cut
# off and run again: the old files only come back once every new one is out,
# and landing is gone by then.
_undo() {
	if [ -e "$STATE/landing" ]; then
		_unmove "$STATE/new.files" "$STATE/$(readlink "$STATE/moving")" "$PREFIX" &&
			rm "$STATE/landing" || return 1
	fi
	_unmove "$STATE/old.files" "$PREFIX" "$STATE/old" || return 1
	_prune "$STATE/new.files"
	rm -rf "$STATE/old" && rm "$STATE/moving"
}

# Ends a _swap whose files are all in place. Can be cut off and run again.
_commit() {
	rm -f "$STATE/landing"
	if [ -f "$STATE/new.files" ]; then mv -f "$STATE/new.files" "$STATE/files"; fi
	if [ "$(readlink "$STATE/done")" = backup ]; then
		rm -rf "$STATE/backup" "$STATE/old"
	elif [ -d "$STATE/old" ] && ! rmdir "$STATE/old" 2>/dev/null; then
		rm -rf "$STATE/backup"
		mv "$STATE/old" "$STATE/backup"
	fi
	_prune "$STATE/old.files"
	rm "$STATE/done"
}

# Runs at every exit: after a failure or Ctrl+C halfway, puts the previous
# install back.
_finish() {
	local rc=$?
	trap '' INT TERM HUP
	rm -rf "$work"
	[ "$LOCKED" -eq 1 ] || exit "$rc"
	if [ -L "$STATE/moving" ]; then
		if _undo; then
			echo "get-doppler: stopped halfway -- ${PREFIX} is as it was before" >&2
		else
			echo "get-doppler: stopped halfway and could not put everything back -- the rest is safe in ${STATE}; run this again to finish that" >&2
		fi
	fi
	if ! [ -L "$STATE/moving" ] && ! [ -L "$STATE/done" ]; then
		rm -rf "$STATE/new" "$STATE/new.files" "$STATE/old.files"
	fi
	rm -f "$STATE/lock"
	rmdir "$STATE" 2>/dev/null || true
	exit "$rc"
}

# Makes this the only run on the prefix, and settles what one that was killed
# left behind.
_begin() {
	local pid
	mkdir -p "$STATE" 2>/dev/null || _cannot_write "$PREFIX"
	if ! ln -s "$$" "$STATE/lock" 2>/dev/null; then
		[ -w "$STATE" ] || _cannot_write "$STATE"
		pid="$(readlink "$STATE/lock")" || _busy
		# "Operation not permitted" is another user's process: it runs.
		[[ "$(kill -0 "$pid" 2>&1)" == *"No such process"* ]] || _busy
		# Its run is gone. Of several that see this, one gets the lock away;
		# another may catch the new owner's instead, and gives it back.
		mv "$STATE/lock" "$STATE/lock.$$" 2>/dev/null || _busy
		if [ "$(readlink "$STATE/lock.$$")" != "$pid" ]; then
			mv "$STATE/lock.$$" "$STATE/lock"
			_busy
		fi
		rm "$STATE/lock.$$"
		ln -s "$$" "$STATE/lock" 2>/dev/null || _busy
	fi
	LOCKED=1
	if [ -L "$STATE/done" ]; then
		_commit
	elif [ -L "$STATE/moving" ]; then
		_undo
		echo "get-doppler: an earlier run was cut off halfway -- put back the install from before it" >&2
	fi
}

_busy() {
	echo "get-doppler: another get-doppler${pid:+, process ${pid},} is working on ${PREFIX} -- run this again when it is done; if that process is something else, delete ${STATE}/lock first" >&2
	exit 1
}

# doppler's files in the prefix by name, for an install without a list: names
# that every release gave to doppler alone. Releases before 0.53.0 also used
# folders such as include/fft; those stay, they could be another program's.
_doppler_names() (
	cd "$PREFIX"
	find ./bin/wfmgen ./bin/doppler-console ./include/doppler ./lib/cmake/doppler \
		./share/doc/doppler ./lib/libdoppler.* ./lib/libdoppler_stream.* \
		./lib/libdoppler_console.* ./lib/pkgconfig/doppler_console.pc \
		./lib/pkgconfig/doppler.pc ./lib/pkgconfig/doppler_stream.pc \
		! -type d 2>/dev/null | sort
)

# Is $1, a file in the prefix, there and doppler's? pip installs a wfmgen as
# well: a script, where the C library's is a program.
_is_ours() {
	[ -f "$PREFIX/$1" ] || [ -L "$PREFIX/$1" ] || return 1
	[ "$1" != ./bin/wfmgen ] || [ "$(head -c 2 "$PREFIX/$1")" != '#!' ]
}

# Replaces the install in the prefix, if any, by the files in folder $1, and
# makes the replaced ones the backup. Refuses, before anything moves, when
# a file would land on one that is not doppler's.
_swap() {
	local f
	(cd "$1" && find . ! -type d | sort) >"$work/new"
	_doppler_names >"$work/names" || true
	# The list says what is doppler's. Without one the names do, and they
	# also do for a file that is about to be replaced.
	{
		if [ -f "$STATE/files" ]; then
			cat "$STATE/files"
			comm -12 "$work/names" "$work/new"
		else
			cat "$work/names"
		fi
	} | sort -u | while IFS= read -r f; do
		if _is_ours "$f"; then printf '%s\n' "$f"; fi
	done >"$work/old"

	{
		comm -13 "$work/old" "$work/new"
		# The folders below the shared ones: a link there leads elsewhere.
		sed -n 's#/[^/]*$##; /^\.\/include\/./p; /^\.\/lib\/cmake\/./p; /^\.\/share\/doc\/./p' "$work/new" |
			sort -u | while IFS= read -r f; do
			if [ -L "$PREFIX/$f" ]; then printf '%s\n' "$f"; fi
		done
	} | while IFS= read -r f; do
		if _exists "$PREFIX/$f"; then printf '  %s\n' "$PREFIX/${f#./}"; fi
	done >"$work/taken"
	if [ -s "$work/taken" ]; then
		echo "get-doppler: nothing was changed: these are in the way and not from doppler's C library -- move them, or pass another --prefix" >&2
		cat "$work/taken" >&2
		if grep -qxF "  $PREFIX/bin/wfmgen" "$work/taken"; then
			echo "get-doppler: this wfmgen is a script, like the one pip installs with doppler-dsp" >&2
		fi
		exit 1
	fi

	{ cp "$work/new" "$STATE/new.files" && cp "$work/old" "$STATE/old.files"; } 2>/dev/null ||
		_cannot_write "$STATE"
	mkdir -p "$STATE/old"
	ln -s "${1##*/}" "$STATE/moving"
	_move "$STATE/old.files" "$PREFIX" "$STATE/old"
	: >"$STATE/landing"
	_move "$STATE/new.files" "$1" "$PREFIX"
	trap '' INT TERM HUP
	mv "$STATE/moving" "$STATE/done"
	_commit
}

# Before #4290 the backup was all of include/, lib/ and bin/, so it may hold
# the only copy of another program's files. It is never touched.
if [ -e "$PREFIX/.get-doppler-backup" ]; then
	echo "get-doppler: ${PREFIX}/.get-doppler-backup, made by an earlier get-doppler, may hold other programs' files -- copy back what you miss, then delete it" >&2
fi

if [ "$RESTORE" -eq 1 ]; then
	if [ -d "$STATE" ]; then _begin; fi
	if ! _looks_like_install "$STATE/backup"; then
		echo "get-doppler: no backup found at ${STATE}/backup -- nothing to restore" >&2
		exit 1
	fi
	echo ">> restoring previous install from ${STATE}/backup"
	_swap "$STATE/backup"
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

_begin
rm -rf "$STATE/new"
mkdir "$STATE/new"

echo ">> doppler v${VERSION} (${PLAT}) -> ${PREFIX}"
if ! curl -fsSL -o "${work}/${TARBALL}" "$URL" 2>"$work/err"; then
	echo "get-doppler: could not download ${URL} ($(_why)) -- try again, or pick a release that has it from ${RELEASES} and pass --version X.Y.Z" >&2
	exit 1
fi

# Unpacked and checked next to where it goes, so a broken tarball or a full
# disk shows before anything in the prefix is touched. -o: owned by whoever
# runs this, not by the owner the tarball names.
if ! tar -xzof "${work}/${TARBALL}" -C "$STATE/new"; then
	echo "get-doppler: could not extract ${TARBALL} in ${STATE}/new; nothing was changed -- try again" >&2
	exit 1
fi
if ! _looks_like_install "$STATE/new"; then
	echo "get-doppler: ${TARBALL} has no lib/libdoppler.a and include/; nothing was changed -- pass another --version X.Y.Z" >&2
	exit 1
fi

OLD_VERSION=""
if [ -f "$PREFIX/lib/pkgconfig/doppler.pc" ]; then
	OLD_VERSION="$(sed -n 's/^Version: //p' "$PREFIX/lib/pkgconfig/doppler.pc")"
fi
_swap "$STATE/new"
echo ""
echo "Installed to ${PREFIX}"
if [ -s "$work/old" ]; then
	echo "Previous install${OLD_VERSION:+ (v${OLD_VERSION})} backed up to ${STATE}/backup -- restore it with:"
	echo "  get-doppler.sh --prefix \"${PREFIX}\" --restore"
fi
echo ""
echo "  CMake:      cmake -B build -DCMAKE_PREFIX_PATH=\"${PREFIX}\""
echo "  pkg-config: export PKG_CONFIG_PATH=\"${PREFIX}/lib/pkgconfig\""
echo "  Plain cc:   cc example.c -I\"${PREFIX}/include\" \"${PREFIX}/lib/libdoppler.a\" -lm -lpthread -o example"
echo ""
echo "See https://doppler-dsp.github.io/doppler/install/c/ for the full"
echo "find_package / pkg-config integration guide."
