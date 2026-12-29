#!/usr/bin/env bash
# rpm-walk.sh -- runs INSIDE a clean Fedora or EL8 container (make rpm-walk):
# do what the C++ RPM consumer's README tells a new user to do: its first
# block, as written, from an empty folder. It fetches the project, runs
# ./install-deps.sh, then `make run` and `make plot`. The commands are
# docs-walk.sh's (`plan rpm`), its one declaration of what to extract. No sudo
# is stubbed in: as root, the project must not need it. And the machine must
# have no make, as a stock one has not: a block that needs one before
# install-deps.sh has installed it fails here.
#
# Usage: rpm-walk.sh <repo dir, read-only> <published|candidate> [rpm dir]
#   published  the release the page names, as pasted (needs network)
#   candidate  before a release: the RPMs `make package-linux` built and the
#              project as it is in the repo, by docs-walk.sh's substitutions
set -euo pipefail
SRC="${1:?usage: rpm-walk.sh <repo dir> <published|candidate> [rpm dir]}"
MODE="${2:?published or candidate}"
die() { echo "FAIL: $*" >&2; exit 1; }
! rpm -q libdoppler-dsp >/dev/null 2>&1 || die "doppler is already installed"
# The machine a reader starts from: curl and tar. The page installs the rest.
for t in curl tar; do
    command -v "$t" >/dev/null || dnf install -y "$t" >/dev/null
done
! command -v make >/dev/null \
    || die "this image has make, so it cannot show a block that needs one"
work="$(mktemp -d)"; cd "$work"
export WALK_REPO="$SRC" WALK_MODE="$MODE"
if [ "$MODE" = candidate ]; then
    export WALK_ART="$work/art"
    mkdir "$WALK_ART"
    cp "${3:?candidate needs the rpm dir}"/libdoppler-dsp-*.rpm "$WALK_ART"/
    v="$(sed -n 's/^version *= *"\(.*\)"/\1/p' "$SRC/pyproject.toml" | sed -n 1p)"
    # A tarball shaped as the release's: everything under doppler-<version>/.
    tar -czf "$WALK_ART/src.tar.gz" --transform "s#^#doppler-$v/#" \
        -C "$SRC" --exclude=build --exclude=.venv \
        example-projects/rpm-consumer/ccsds-415
fi
bash "$SRC/tests/install/docs-walk.sh" plan rpm | grep -v '^#####' > steps.sh
[ -s steps.sh ] || die "the page gave no commands"
cat steps.sh
bash -euo pipefail steps.sh > run.log 2>&1 \
    || { tail -n 25 run.log; die "the page's commands failed"; }
rpm -q libdoppler-dsp libdoppler-dsp-devel
grep '^install-deps: ' run.log
sed -n '/^CCSDS 415/,$p' run.log
grep -q 'all checks passed' run.log || die "the project did not say so"
n="$(find ccsds-415/build/out -name '*.png' | wc -l)"
[ "$n" -eq 2 ] || die "make plot wrote $n plots, want 2"
# Again: all of it is there, so nothing is installed.
(cd ccsds-415 && ./install-deps.sh) > again.log 2>&1 \
    && grep '^install-deps: nothing to install' again.log \
    || { tail -n 25 again.log; die "a second install-deps.sh did something"; }
# The TUI, which EL8 builds against another FTXUI than Fedora.
command -v script >/dev/null || dnf install -y util-linux-script >/dev/null
(cd ccsds-415 && ./install-deps.sh --tui && make build) > tui.log 2>&1 \
    || { tail -n 25 tui.log; die "the TUI did not build"; }
bash "$SRC/tests/install/tui-terminal-check.sh" \
    ccsds-415/build/ccsds415-tui "$work"
echo "rpm-walk: PASS ($MODE, $(. /etc/os-release && echo "$PRETTY_NAME"), $(uname -m))"
