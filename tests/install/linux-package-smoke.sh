#!/usr/bin/env bash
# linux-package-smoke.sh — runs INSIDE a distro container (make
# package-linux-smoke): install doppler's .deb or .rpm packages with the
# distro's own package manager, then consume them from /usr.
#
# What it proves, in order, and why each is here:
#   1. the packages INSTALL -- dependencies resolve against the distro's real
#      archive, the -dev/-devel pin on the runtime package is satisfiable;
#   2. the split is right -- after installing ONLY the runtime package there
#      is a versioned libdoppler.so.X.Y and NO dev symlink, header or .a;
#   3. the loader finds it -- `ldconfig -p` lists the soname, which is the
#      trigger / %post doing its job, not the consumer's rpath;
#   4. a consumer builds with no path of ours on its command line --
#      find_package (shared + static) and pkg-config, against /usr;
#   5. /usr/include gained exactly one entry, doppler/ (doppler#1408).
#   6. pkg-config's Cflags are sufficient -- every installed header compiles at
#      a strict -std=c99 from them alone (doppler#1451); meaningful on the
#      glibc 2.28 leg, where the missing feature macro is an error.
#
# Usage: linux-package-smoke.sh <dir holding the built packages>
set -euo pipefail
PKGS="$1"
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
. "$SRC/tests/install/apt-stall.sh"   # the Makefile's apt stall options
say() { echo "   $*"; }
die() { echo "FAIL: $*" >&2; exit 1; }

if command -v apt-get >/dev/null 2>&1; then
    fmt=deb
    export DEBIAN_FRONTEND=noninteractive
    # The manager's own output stays on the log: a stalled mirror must show
    # where it stopped, not sit silent until the job timeout (#2535).
    install() { say "installing: $*"; apt-get install -y -q --no-install-recommends "$@"; }
    have() { dpkg -s "$1" >/dev/null 2>&1; }
    # libc6-dev is the -dev package's one archive dependency; the rest is
    # the consumer's toolchain.
    toolchain=(gcc libc6-dev cmake make pkg-config)
    rt=("$PKGS"/libdoppler-dsp[0-9]*.deb)
    dev=("$PKGS"/libdoppler-dsp-dev_*.deb)
    tools=("$PKGS"/doppler-dsp-tools_*.deb)
else
    fmt=rpm
    # dnf4 (almalinux:8) takes -v, which names the repository and URL it is
    # waiting on, so a stall shows which mirror it is stuck on (#2544). dnf5
    # (fedora:latest) rejects -v in every position, and with a stalled repo it
    # shows only its phase line ("Updating and loading repositories:"): a stall
    # there names the phase, not the repo. The 600s leg deadline is what bounds
    # it on either. So -v is added only where the binary takes it: probed
    # directly, not inferred from a version string, whose format is not one
    # this script owns.
    if dnf -v --version >/dev/null 2>&1; then
        dnf_opts=(-v)
    else
        dnf_opts=()
    fi
    # A mirror that stops answering costs a per-connection timeout, not the
    # leg (#2544). dnf aborts a transfer slower than minrate for `timeout`
    # seconds; a listener that accepts and never answers costs dnf4 four of
    # them (40 s here, 120 s at the default 30). skip_if_unavailable turns
    # "no mirror answered" into a named skip ("Ignoring repositories: x"),
    # and the install that needed it then fails at once, naming the package.
    # Measured on 2026-10-26: these settings do NOT rescue a mirror set that
    # is out of sync with its repomd; they make it fail fast and say why.
    dnf_timeout=10
    dnf_opts+=(--setopt=timeout="$dnf_timeout"
               --setopt=skip_if_unavailable=True)
    install() { say "installing: $*"; dnf "${dnf_opts[@]}" install -y "$@"; }
    have() { rpm -q "$1" >/dev/null 2>&1; }
    # gcc-c++: the rpm legs also build the C++ RPM consumer (step 7).
    toolchain=(gcc gcc-c++ cmake make pkgconf-pkg-config)
    # The runtime rpm is the one whose name has no -devel and no -tools.
    rt=("$PKGS"/libdoppler-dsp-[0-9]*.rpm)
    dev=("$PKGS"/libdoppler-dsp-devel-*.rpm)
    tools=("$PKGS"/doppler-dsp-tools-*.rpm)
fi
# Only what is MISSING comes from the archive (doppler#1524). On the pinned
# CI image the whole toolchain is baked, so this leg touches no mirror at
# all -- and it must not: `apt-get install cmake` on an installed cmake
# UPGRADES it to the index's candidate, a pool fetch, which is exactly the
# request a desynced security mirror 404s. A stock distro still installs
# its missing toolchain here, and the index is fetched only then.
missing=(); for p in "${toolchain[@]}"; do have "$p" || missing+=("$p"); done
if [ "$fmt" = deb ] && [ ${#missing[@]} -gt 0 ]; then
    say "apt-get update"; apt-get update -q
fi
for f in "${rt[0]}" "${dev[0]}" "${tools[0]}"; do
    [ -f "$f" ] || die "no package matching $f — run 'make package-linux'"
done

# ── 0: a dead mirror is dropped within its timeout (rpm, #2544) ──────────────
# The settings above are only words until a stalled mirror meets them, so
# meet one: a local listener that accepts and never answers, as the only
# mirror of a throwaway repo. With both settings dnf skips it, rc 0, in
# 4 x timeout; without `timeout` it takes 120 s, and without
# skip_if_unavailable it exits 1. The listener needs Python: almalinux:8
# carries platform-python, fedora's image has none, so the probe runs on the
# dnf4 leg (dnf5 still refuses a misspelled --setopt name, rc 2; #2631).
if [ "$fmt" = rpm ]; then
    py="$(command -v python3 \
          || command -v /usr/libexec/platform-python || true)"
    if [ -n "$py" ]; then
        portf="$(mktemp)"
        "$py" -c '
import socket
s = socket.socket(); s.bind(("127.0.0.1", 0)); s.listen(64)
print(s.getsockname()[1], flush=True)
held = []
while True:
    held.append(s.accept()[0])  # hold it open; never answer
' >"$portf" &
        lpid=$!
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            [ -s "$portf" ] && break; sleep 0.2
        done
        port="$(cat "$portf")"
        [ -n "$port" ] || die "dead-mirror probe: the listener did not start"
        bound=$((6 * dnf_timeout))
        t0=$SECONDS
        rc=0
        dnf "${dnf_opts[@]}" --disablerepo='*' \
            --repofrompath="deadprobe,http://127.0.0.1:$port/" makecache \
            >"$portf.log" 2>&1 || rc=$?
        took=$((SECONDS - t0))
        kill "$lpid"
        [ "$rc" -eq 0 ] || { tail -5 "$portf.log" >&2
            die "dead-mirror probe: dnf exited $rc" \
                "(skip_if_unavailable not in effect)"; }
        grep -q 'Ignoring repositories: deadprobe' "$portf.log" \
            || { cat "$portf.log" >&2
                 die "dead-mirror probe: no named skip"; }
        [ "$took" -lt "$bound" ] \
            || die "dead-mirror probe: ${took}s to drop a dead mirror" \
                   "(bound ${bound}s; timeout not in effect)"
        say "dead mirror dropped in ${took}s (< ${bound}s) and skipped by name"
    else
        say "dead-mirror probe: no Python in this image, not run (dnf5 leg)"
    fi
fi

# ── 1+2: runtime alone ───────────────────────────────────────────────────────
# The runtime package must ship the two license texts it is distributed under
# (#3753, CPack's runtime component). Its own file list is read before install,
# so a package without them is named as that package, not as an installed-tree
# miss later.
if [ "$fmt" = deb ]; then rt_list="$(dpkg-deb -c "${rt[0]}")"
else rt_list="$(rpm -qlp "${rt[0]}")"; fi
printf '%s\n' "$rt_list" | sh "$SRC/tests/install/notices-in-listing.sh" \
    || die "runtime package ${rt[0]##*/} does not ship share/doc/doppler/{LICENSE,THIRD_PARTY_NOTICES}"
install "${rt[0]}"
# Only the lib roots that EXIST: arm64 Debian has no /usr/lib64 (x86_64 has
# one, for the loader), `find` exits 1 on a missing start point, and under
# pipefail that ended this script in silence -- on a package that had
# installed correctly. Found by the first arm64 run (doppler#1413).
roots=(); for r in /usr/lib /usr/lib64; do [ -d "$r" ] && roots+=("$r"); done
so="$(find "${roots[@]}" -name 'libdoppler.so.*' | sed -n 1p)"
[ -n "$so" ] || die "runtime package installed no versioned libdoppler.so.*"
libdir="$(dirname "$so")"
[ ! -e "$libdir/libdoppler.so" ] || die "runtime package ships the dev symlink"
[ ! -e "$libdir/libdoppler.a" ]  || die "runtime package ships the static lib"
[ ! -e /usr/include/doppler ]    || die "runtime package ships headers"
say "runtime only: $(basename "$so"), no dev files ($fmt, $libdir)"

# ── 3: the loader cache ──────────────────────────────────────────────────────
ldconfig -p | grep 'libdoppler\.so\.[0-9]' >/dev/null \
    || die "ldconfig -p does not list libdoppler — the trigger/%post did not run"
say "ldconfig lists $(ldconfig -p | grep -o 'libdoppler\.so\.[0-9.]*' | sed -n 1p)"

# ── dev + tools ──────────────────────────────────────────────────────────────
install "${dev[0]}" "${tools[0]}"
[ -L "$libdir/libdoppler.so" ] || die "-dev did not install the dev symlink"
[ -f /usr/include/doppler/lo/lo_core.h ] || die "-dev did not install headers"
wfmgen --help >/dev/null || die "wfmgen does not run"
say "dev + tools installed; wfmgen runs"

# ── 5: the namespace ─────────────────────────────────────────────────────────
# What OUR package owns directly under /usr/include, asked of the package
# manager: -dev pulls in libc6-dev, so a before/after listing of the
# directory measures the distro's headers, not doppler's.
if [ "$fmt" = deb ]; then owned() { dpkg -L libdoppler-dsp-dev; }
else owned() { rpm -ql libdoppler-dsp-devel; }; fi
tops="$(owned | sed -n 's#^/usr/include/\([^/]*\).*#\1#p' | sort -u | tr '\n' ' ')"
[ "$tops" = "doppler " ] || die "-dev owns in /usr/include: $tops(want: doppler)"
say "-dev owns only doppler/ under /usr/include"

# ── 4: consume from /usr ─────────────────────────────────────────────────────
[ ${#missing[@]} -eq 0 ] || install "${missing[@]}"
work="$(mktemp -d)"
cmake -S "$SRC/example-projects/consumer" -B "$work/b" \
    -DCMAKE_BUILD_TYPE=Release >"$work/log" 2>&1 \
    && cmake --build "$work/b" >>"$work/log" 2>&1 \
    || { cat "$work/log" >&2; die "find_package consumer did not build"; }
"$work/b/consumer_shared" >/dev/null || die "consumer_shared did not run"
"$work/b/consumer_static" >/dev/null || die "consumer_static did not run"
# shellcheck disable=SC2046
cc "$SRC/example-projects/consumer/main.c" -o "$work/pc" \
    $(pkg-config --cflags --libs doppler) || die "pkg-config consumer"
"$work/pc" >/dev/null || die "pkg-config consumer did not run"
say "find_package (shared + static) and pkg-config consumers build and run"

# The packaged .pc is the CONVENTIONAL one, not the relocatable tarball's
# (cmake/install_pc.cmake chooses by prefix): the literal /usr, so pkg-config
# drops the system -I/-L instead of leaking them (doppler#1547), and no rpath,
# because ldconfig -- step 3 -- is what tells the loader where the library is.
[ "$(pkg-config --variable=prefix doppler)" = "/usr" ] \
    || die "packaged doppler.pc prefix is not the literal /usr: $(pkg-config --variable=prefix doppler)"
case " $(pkg-config --cflags doppler) " in
    *" -I/usr/include "*) die "packaged doppler.pc leaks the system -I/usr/include" ;;
esac
case "$(pkg-config --libs doppler)" in
    *rpath*) die "packaged doppler.pc carries an rpath: $(pkg-config --libs doppler)" ;;
esac
say "the packaged doppler.pc is the system flavour: prefix /usr, no system -I, no rpath"

# ── 6. the .pc's Cflags are SUFFICIENT: every installed header compiles at a
#       strict -std=c99 with nothing but what pkg-config reports (doppler#1451).
# That is the contract a .pc file IS, and it went unasserted: doppler.pc
# lacked the feature-test macro the exported CMake target carried, so 33 of
# 159 headers -- the umbrella doppler.h among them -- did not compile for a
# pkg-config consumer. Asked of the WHOLE installed set, so a new header is
# covered the day it ships, and asked HERE because the answer depends on the
# C library: on glibc >= 2.34 the same compile only warns and this passes
# with the bug live. almalinux:8 (2.28) is the distro in the list that makes
# it a real check.
#
# Two kinds of header are not standalone by design, recognised by what they
# say rather than by name: one whose #error is an INCLUDE-ORDER guard
# ("Include x before y"), and one that needs Python.h, which no C consumer
# has. The pattern is that narrow on purpose: buffer.h and dp_complex.h carry
# a compiler-capability #error, and buffer.h is the header this check exists
# for -- "any #error" skipped it.
inc="$(pkg-config --variable=includedir doppler)/doppler"
n=0; bad=""
while IFS= read -r h; do
    grep -qE '^[[:space:]]*#[[:space:]]*(error[[:space:]]+"Include |include[[:space:]]*<Python\.h>)' \
        "$inc/$h" && continue
    n=$((n + 1))
    printf '#include "doppler/%s"\nint main (void) { return 0; }\n' "$h" >"$work/h.c"
    # shellcheck disable=SC2046
    cc -std=c99 -fsyntax-only $(pkg-config --cflags doppler) "$work/h.c" \
        >/dev/null 2>&1 || bad="$bad $h"
done < <(cd "$inc" && find . -name '*.h' | sed 's|^\./||' | sort)
[ "$n" -gt 100 ] || die "only $n installed headers found under $inc -- the walk is broken"
[ -z "$bad" ] || die "not compilable at -std=c99 with pkg-config's own Cflags:$bad"
say "all $n standalone installed headers compile at strict -std=c99 from pkg-config --cflags"

# ── 7. the RPM consumer (rpm legs): example-projects/rpm-consumer/ccsds-415,
#       C++ linked statically against /usr/lib64/libdoppler.a through the
#       -devel package's CMake config. Its own install-deps.sh installs these
#       packages, taken off again first, and its own Makefile builds and runs
#       it. It checks itself (lock, BER, no dropped symbol, a complete
#       capture), so a run that exits 0 is the test. In a copy: install-deps.sh
#       writes .venv/ beside it. Fedora also plots; the EL8 leg has no
#       network, and numpy and matplotlib come from PyPI (make rpm-walk plots
#       on both).
if [ "$fmt" = rpm ]; then
    rc_dir="$work/ccsds-415"
    mkdir "$rc_dir"
    (cd "$SRC/example-projects/rpm-consumer/ccsds-415" \
        && tar -cf - --exclude=./build --exclude=./.venv .) \
        | tar -xf - -C "$rc_dir"
    # install-deps.sh runs a user's plain dnf: give it this script's settings.
    sed -i '/^skip_if_unavailable/d; /^timeout/d' /etc/dnf/dnf.conf
    printf 'timeout=%s\nskip_if_unavailable=True\n' "$dnf_timeout" \
        >>/etc/dnf/dnf.conf
    deps() { # deps <options>: install-deps.sh with the packages under test
        "$rc_dir/install-deps.sh" --rpms "$PKGS" "$@" >"$work/deps.log" 2>&1 \
            || { cat "$work/deps.log" >&2; die "install-deps.sh $*"; }
        say "$(sed -n 's/^install-deps: \(done\|nothing\)/&/p' "$work/deps.log")"
    }
    if [ -f /etc/fedora-release ]; then plot=(); else plot=(--no-plot); fi
    rpm -e doppler-dsp-tools libdoppler-dsp-devel libdoppler-dsp
    # Not root, and no sudo to become it: one sentence, not the shell's
    # "command not found".
    if ! command -v sudo >/dev/null; then
        chmod 755 "$work"
        if runuser -u nobody -- "$rc_dir/install-deps.sh" --rpms "$PKGS" \
            --no-plot >"$work/nosudo.log" 2>&1; then
            die "install-deps.sh installed packages as nobody"
        fi
        grep '^install-deps: .*needs root, and there is no sudo here' \
            "$work/nosudo.log" >/dev/null \
            || { cat "$work/nosudo.log" >&2
                 die "install-deps.sh did not say that it needs root"; }
        say "install-deps.sh without root or sudo says so"
    fi
    # A .venv/ made with an older Python, which has the packages: what
    # `make plot` refuses, install-deps.sh must make anew. Faked by a
    # .venv/bin/python that says it is 3.6 and finds every package.
    if [ -f /etc/fedora-release ]; then
        mkdir -p "$rc_dir/.venv/bin"
        cat >"$rc_dir/.venv/bin/python" <<'OLD'
#!/bin/sh
[ "$1" != -c ] || exit 0
exec python3 -c 'import importlib.util, runpy, sys
sys.version_info = (3, 6, 8)
importlib.util.find_spec = lambda name: True
runpy.run_path(sys.argv[1])' "$1"
OLD
        chmod +x "$rc_dir/.venv/bin/python"
        ! make -C "$rc_dir" plot >"$work/old.log" 2>&1 \
            && grep '^make plot needs Python 3.9' "$work/old.log" >/dev/null \
            || { cat "$work/old.log" >&2
                 die "make plot took a Python 3.6 .venv/"; }
    fi
    deps "${plot[@]}"
    if [ -f /etc/fedora-release ]; then
        (cd "$rc_dir" && .venv/bin/python plot_needs.py) \
            || die "install-deps.sh left a Python 3.6 .venv/ alone"
        say "a .venv/ of Python 3.6 is refused by make plot and made anew"
    fi
    deps "${plot[@]}"
    grep '^install-deps: nothing to install' "$work/deps.log" >/dev/null \
        || die "a second install-deps.sh did something"
    make -C "$rc_dir" BUILD_DIR="$work/rc" OUT="$work/rc-out" run \
        >"$work/rc.log" 2>&1 \
        || { cat "$work/rc.log" >&2; die "the C++ RPM consumer did not build or run"; }
    grep -q 'all checks passed' "$work/rc.log" \
        || die "the C++ RPM consumer did not say that its checks passed"
    say "the C++ RPM consumer (rpm-consumer/ccsds-415) builds statically and checks itself"
    if [ -f /etc/fedora-release ]; then
        make -C "$rc_dir" OUT="$work/rc-out" PLOT_ARGS=--save plot \
            >"$work/plot.log" 2>&1 \
            || { cat "$work/plot.log" >&2; die "make plot"; }
        n="$(find "$work/rc-out" -name '*.png' | wc -l)"
        [ "$n" -eq 2 ] || die "make plot wrote $n plots, want 2"
        say "make plot draws both carriers with install-deps.sh's Python"
    fi
    # Its TUI, on Fedora, which packages FTXUI (EL8 needs EPEL: documented
    # in the project's README, not run here). --snapshot draws the last
    # frame as text with no terminal; every panel row must carry its value.
    if [ -f /etc/fedora-release ]; then
        deps --tui
        grep 'Next: make tui$' "$work/deps.log" >/dev/null \
            || die "install-deps.sh --tui did not name make tui"
        make -C "$rc_dir" BUILD_DIR="$work/rc" OUT="$work/rc-out" build \
            >"$work/rc-tui.log" 2>&1 \
            || { cat "$work/rc-tui.log" >&2; die "the TUI did not build"; }
        [ -x "$work/rc/ccsds415-tui" ] \
            || die "ftxui-devel is installed but ccsds415-tui was not built"
        # 10 s, the batch default: the frames panel and its checks need
        # whole frames in the locked stream (four a carrier at 10 s), and
        # the snapshot runs unpaced, so it costs about 9 s, not 10.
        "$work/rc/ccsds415-tui" --snapshot --out "$work/rc-out" \
            --seconds 10 >"$work/rc-snap.txt" \
            || { cat "$work/rc-snap.txt" >&2; die "the TUI's checks failed"; }
        bash "$SRC/tests/install/tui-snapshot-check.sh" "$work/rc-snap.txt" 2 \
            || die "a TUI panel is missing a value"
        say "its TUI builds against Fedora's FTXUI and every panel carries a value"
        # q, in a terminal: script(1) gives the TUI a pty, q arrives at 2 s
        # of a paced 30 s scene. An early quit is the user's choice, so it
        # exits 0 on the checks a partial run can answer, and says which
        # full-scene checks it did not evaluate.
        install util-linux-script
        rc=0
        (sleep 2; printf q; sleep 3) | TERM=xterm-256color script -qec \
            "$work/rc/ccsds415-tui --carrier lo --out $work/rc-out" \
            /dev/null >"$work/rc-quit.log" 2>&1 || rc=$?
        [ "$rc" -eq 0 ] \
            || { tail -c 600 "$work/rc-quit.log" >&2
                 die "the TUI quit early with exit $rc, not 0"; }
        { grep -aq 'stopped by the user at ' "$work/rc-quit.log" \
            && grep -aq 'the capture is complete' "$work/rc-quit.log" \
            && grep -aq 'Not checked in a stopped run: ' "$work/rc-quit.log"; } \
            || { tail -c 600 "$work/rc-quit.log" >&2
                 die "the TUI's early quit did not say what it checked"; }
        say "q quits the TUI early: exit 0, partial checks held, the rest named"
    fi
    # Without the RPM, or with another series than the project's, configuring
    # stops with one message that says which, not find_package's list of paths
    # nor, later, a compile error.
    refuses() { # refuses <version the project asks for> <what it must say>
        rm -rf "$work/no"
        sed -i "s/^set(DOPPLER_NEEDED .*/set(DOPPLER_NEEDED $1)/" \
            "$rc_dir/CMakeLists.txt"
        ! cmake -S "$rc_dir" -B "$work/no" >"$work/no.log" 2>&1 \
            || die "the C++ RPM consumer configured, and should not have"
        tr -s ' \n' ' ' <"$work/no.log" >"$work/no.txt"
        grep -qF "$2" "$work/no.txt" \
            && grep -qF 'make install-deps' "$work/no.txt" \
            && ! grep -q 'doppler-config.cmake' "$work/no.txt" \
            || { cat "$work/no.log" >&2; die "it did not say: $2"; }
        say "refused: $2"
    }
    have_v="$(rpm -q --qf '%{VERSION}' libdoppler-dsp-devel)"
    refuses 0.9999.0 \
        "The installed doppler is $have_v, and this project needs 0.9999.0."
    refuses 0.1.0 \
        "The installed doppler is $have_v, and this project needs 0.1.0."
    ! "$rc_dir/install-deps.sh" --no-plot >"$work/newer.log" 2>&1 \
        && grep "is $have_v, newer than the 0.1.0" "$work/newer.log" >/dev/null \
        || { cat "$work/newer.log" >&2
             die "install-deps.sh took a newer doppler for the project's"; }
    rpm -e libdoppler-dsp-devel
    refuses "$have_v" "doppler's RPM, libdoppler-dsp-devel, is not installed."
fi
echo "   PASS ($fmt)"
