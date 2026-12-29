#!/usr/bin/env bash
# install-deps.sh -- install what this project needs, on Fedora or EL8.
# The first thing to run: it installs make too. `make install-deps` runs it.
set -euo pipefail

usage() {
    cat <<'EOF'
Usage: ./install-deps.sh [--tui] [--no-plot] [--rpms <dir>]

Installs, with dnf, what `make run` and `make plot` need:
  - gcc-c++, cmake and make;
  - doppler: the RPMs libdoppler-dsp and libdoppler-dsp-devel, from its
    GitHub release, in the version CMakeLists.txt names;
  - Python 3.9 or newer, if there is none (python39 on EL8), and numpy and
    matplotlib from PyPI in .venv/ in this folder, not in the system's Python.
What is there already is left alone.

  --tui         also what `make tui` needs: ftxui-devel (on EL8 from EPEL)
  --no-plot     without Python, numpy and matplotlib
  --rpms <dir>  doppler's RPMs from this folder, not from the release
EOF
}
die() { echo "install-deps: $*" >&2; exit 1; }

tui=no plot=yes rpms=
while [ $# -gt 0 ]; do
    case "$1" in
        --tui) tui=yes ;;
        --no-plot) plot=no ;;
        --rpms)
            [ -d "${2:-}" ] || die "--rpms needs the folder the RPMs are in"
            rpms="$(cd "$2" && pwd)"; shift ;;
        -h | --help) usage; exit 0 ;;
        *) usage >&2; die "unknown option: $1" ;;
    esac
    shift
done
cd "$(dirname "$0")"

command -v dnf >/dev/null || die "there is no dnf here. This project is" \
    "doppler's RPM example, for Fedora and EL8; README.md says how to build" \
    "it against another install."
# A stock container is root and has no sudo.
sudo=; [ "$(id -u)" -eq 0 ] || sudo="sudo "
as_root() {
    [ -z "$sudo" ] || command -v sudo >/dev/null \
        || die "installing packages needs root, and there is no sudo here." \
               "Run this as root."
    $sudo "$@"
}
changed=no
dnf_install() {
    echo "install-deps: installing $*"
    as_root dnf install -y "$@"
    changed=yes
}
have() { rpm -q "$1" >/dev/null 2>&1; }

# ── doppler: the version is the one CMakeLists.txt asks for ─────────────────
need="$(sed -n 's/^set(DOPPLER_NEEDED \([0-9.]*\))$/\1/p' CMakeLists.txt)"
[ -n "$need" ] || die "CMakeLists.txt names no doppler version"
arch="$(uname -m)"
version() { rpm -q --qf '%{VERSION}' libdoppler-dsp-devel; }
# The same release series, and no older within it: what CMakeLists.txt takes.
fits() {
    [ "${1%.*}" = "${need%.*}" ] \
        && [ "$(printf '%s\n' "$1" "$need" | sort -V | sed -n 1p)" = "$need" ]
}
newer() {
    [ "$1" != "$need" ] \
        && [ "$(printf '%s\n' "$1" "$need" | sort -V | sed -n 1p)" = "$need" ]
}
if have libdoppler-dsp-devel && ! fits "$(version)" && newer "$(version)"; then
    die "the installed doppler is $(version), newer than the $need this" \
        "project needs. Get the project of your version, or run" \
        "\`${sudo}dnf remove libdoppler-dsp\` and then this again."
fi

packages=()
for p in gcc-c++ cmake make; do have "$p" || packages+=("$p"); done
if [ -n "$rpms" ]; then
    # A build of your own can have the installed one's version and not its
    # contents, so the packages' own checksums are compared.
    same=yes files=()
    for p in libdoppler-dsp libdoppler-dsp-devel; do
        f="$rpms/$p-$need-1.$arch.rpm"
        [ -f "$f" ] || die "no $f"
        files+=("$f")
        [ "$(rpm -qp --qf '%{SHA256HEADER}' "$f" 2>/dev/null)" \
          = "$(rpm -q --qf '%{SHA256HEADER}' "$p" 2>/dev/null)" ] || same=no
    done
    if [ "$same" = no ]; then
        if have libdoppler-dsp-devel && [ "$(version)" = "$need" ]; then
            echo "install-deps: replacing doppler $need with $rpms's"
            as_root dnf reinstall -y "${files[@]}"
            changed=yes
        else
            packages+=("${files[@]}")
        fi
    fi
elif ! have libdoppler-dsp-devel || ! fits "$(version)"; then
    base="https://github.com/doppler-dsp/doppler/releases/download/v$need"
    packages+=("$base/libdoppler-dsp-$need-1.$arch.rpm"
               "$base/libdoppler-dsp-devel-$need-1.$arch.rpm")
fi

# ── Python 3.9 or newer, for plot.py ────────────────────────────────────────
# By the version, not the name: once python39 is installed, EL8's python3 may
# be 3.6 or 3.9.
find_python() {
    local p
    for p in python3 python3.{9..30}; do
        if command -v "$p" >/dev/null && "$p" -c \
            'import sys; sys.exit(sys.version_info < (3, 9))'; then
            echo "$p"; return
        fi
    done
}
if [ "$plot" = yes ]; then
    # tkinter is the window `make plot` opens, a package beside its Python's.
    py="$(find_python)"
    if [ -n "$py" ]; then
        if ! "$py" -c 'import tkinter' 2>/dev/null; then
            owner="$(rpm -qf --qf '%{NAME}\n' \
                "$(readlink -f "$(command -v "$py")")" 2>/dev/null)" \
                && packages+=("$owner-tkinter")
        fi
    elif [ "$(rpm -E '%{?rhel}')" = 8 ]; then
        packages+=(python39 python39-tkinter)
    else
        packages+=(python3 python3-tkinter)
    fi
fi
[ ${#packages[@]} -eq 0 ] || dnf_install "${packages[@]}"

if [ "$tui" = yes ] && ! have ftxui-devel; then
    # Fedora has it; the EL family has it in EPEL.
    [ -z "$(rpm -E '%{?rhel}')" ] || have epel-release \
        || dnf_install epel-release
    dnf_install ftxui-devel
fi

if [ "$plot" = yes ]; then
    # The test `make plot` makes: a .venv/ of an older Python is made anew.
    if ! .venv/bin/python plot_needs.py 2>/dev/null; then
        py="$(find_python)"
        [ -n "$py" ] || die "no Python 3.9 or newer after installing one"
        echo "install-deps: installing numpy and matplotlib in .venv/"
        "$py" -m venv --clear .venv
        .venv/bin/python -m pip install --quiet --disable-pip-version-check \
            --only-binary :all: numpy matplotlib
        changed=yes
    fi
fi

have libdoppler-dsp-devel && fits "$(version)" \
    || die "the installed doppler is $(version), and this project needs $need"
if [ "$changed" = yes ]; then
    if [ "$tui" = yes ]; then next=tui; else next=run; fi
    echo "install-deps: done, with doppler $(version). Next: make $next"
else
    echo "install-deps: nothing to install, all of it is here" \
         "(doppler $(version))"
fi
