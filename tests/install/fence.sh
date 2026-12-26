#!/usr/bin/env bash
# fence.sh <file> <heading regex> <line regex> [language, default sh]
# (a fence inside a callout, behind `> `, is read too, the `> ` removed)
#
# Print the first ```sh block after the heading that contains the line,
# without its fences. consumer-walk.sh runs what this prints, and
# src/doppler/tests/test_consumer_walk_extraction.py runs THIS on the PR tree
# (no container, no network): a page that stops yielding its command, or
# yields one bash cannot parse, fails at review time, not at release.
set -euo pipefail
awk -v h="$2" -v l="$3" -v lang="${4:-sh}" '
    $0 ~ h { on = 1 }
    # A fence may sit inside a callout, which is a quote: its `> ` becomes an
    # indent. The indent is stripped from the block, so the lines come out as
    # the reader types them. A `> ` in a fence that is not quoted is its text.
    !infence { quoted = /^>( |$)/ }
    quoted { sub(/^> ?/, "  ") }
    on && !infence && match($0, /^ *```/) && substr($0, RLENGTH + 1) == lang {
        ind = RLENGTH - 3; blk = ""; infence = 1; next
    }
    infence && $0 ~ /^ *```$/ {
        if (blk ~ l) { printf "%s", blk; exit }
        infence = 0; next
    }
    infence { blk = blk substr($0, ind + 1) "\n" }
' "$1"
