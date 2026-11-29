# shellcheck shell=bash
# Sourced, never run: give this container's apt the Makefile's stall options.
#
# A container started with `docker run` never reads the host's apt.conf,
# where `make apt-stall-config` puts the options that make apt fail a
# stalled mirror fast and retry it (APT_STALL_CONFIG: the timeouts and
# Acquire::Retries). So every apt-get in a stock-distro container ran with
# apt's defaults, under one with-deadline attempt: one refused mirror
# connection was the whole leg's failure, as train #3434's Docker job was
# for a docker build. This writes the same drop-in inside the container,
# so the scripts' own apt-get calls and the pages' commands a walk
# replays (build-apt-deps.sh among them) all take it, unedited.
#
# The launch passes the Makefile's value with `-e APT_STALL_CONFIG`
# (scripts/check_apt_stall.py holds every launch to it). A distro without
# apt (dnf) has nothing to configure. With apt and no value, this refuses:
# a forgotten -e must fail here, not run apt with no retry.
if command -v apt-get >/dev/null 2>&1; then
    : "${APT_STALL_CONFIG:?the launch passes -e APT_STALL_CONFIG from the Makefile}"
    printf '%s\n' "$APT_STALL_CONFIG" > /etc/apt/apt.conf.d/99-doppler-stall
fi
