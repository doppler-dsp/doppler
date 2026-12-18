#!/bin/sh
# Reads a package's file list on stdin and fails unless it ships both license
# texts under share/doc/doppler: LICENSE and THIRD_PARTY_NOTICES (#3753).
#
# Feed it `dpkg-deb -c <deb>` (paths end ./usr/share/...) or `rpm -qlp <rpm>`
# (paths start /usr/share/...). The path is anchored at both ends, so a
# THIRD_PARTY_NOTICES.bak or another package's doc directory does not count.
#
# Usage: dpkg-deb -c libdoppler-dsp.deb | sh tests/install/notices-in-listing.sh
set -eu
# Read once: each grep below would otherwise consume the stdin the next needs.
listing="$(cat)"
miss=0
for f in LICENSE THIRD_PARTY_NOTICES; do
    if ! printf '%s\n' "$listing" | grep -Eq "(^|[ /])usr/share/doc/doppler/$f\$"; then
        echo "notices-in-listing: no usr/share/doc/doppler/$f in the file list" >&2
        miss=1
    fi
done
exit $miss
