# A CI image on a dnf base (almalinux:8 in CI_IMAGE_BASES). VENDORED from
# canonical: change it there, not here -- standard-check fails on any
# difference. Built by .github/workflows/ci-image.yml beside the Ubuntu
# images and pinned the same way in .github/ci-images.env; why each pin
# exists is scripts/ci-image.py's docstring.
#
# The image is the STOCK distro plus one thing: the packages of the
# bootstrap.toml groups its base names (CI_IMAGE_BASE_GROUPS). No git, no
# user, no docker/ci-extra.sh: it stands in for a user's machine, and every
# tool added here is one that machine may lack, so a package that forgot to
# require it would pass. ci.Dockerfile is the image CI itself runs in, and
# has all three.
#
# The packages come from the distro's LIVE mirrors, at the refresh that builds
# the image: dnf has no snapshot to pin, as ci.Dockerfile has with
# CI_APT_SNAPSHOT. What holds them still is the digest, and the fingerprint
# below (rpm -qa) is what the workflow compares: a package that moved owes a
# repin, and a repin pins what was built.
#
# Every input is a build ARG with NO default, refused when empty, for the
# same reason as ci.Dockerfile: a default would be a second copy of the pin.

ARG BASE
FROM ${BASE}

# The installer, PINNED: the same just-runit release and sha256 check as
# ci.Dockerfile. Repeated here rather than shared: changing ci.Dockerfile
# would move every adopter's Ubuntu source hashes.
ARG JB_VERSION
ARG JB_SHA256
ARG CI_IMAGE_GROUPS
COPY bootstrap.toml /tmp/bootstrap.toml
WORKDIR /tmp
# EL8's curl is 7.61: it has --retry but not --retry-all-errors (7.71).
RUN set -eu; \
    [ -n "$JB_VERSION" ] && [ -n "$JB_SHA256" ] \
      || { echo "JB_VERSION and JB_SHA256 are required" >&2; exit 1; }; \
    [ -n "$CI_IMAGE_GROUPS" ] \
      || { echo "CI_IMAGE_GROUPS is required" >&2; exit 1; }; \
    curl -fsSL --retry 5 --retry-delay 2 \
      -o /tmp/jb.tar.gz \
      "https://github.com/just-buildit/just-runit/releases/download/${JB_VERSION}/just-runit.tar.gz"; \
    echo "${JB_SHA256}  /tmp/jb.tar.gz" | sha256sum -c -; \
    mkdir -p /tmp/jb && tar -xzf /tmp/jb.tar.gz -C /tmp/jb; \
    for g in $CI_IMAGE_GROUPS; do \
        bash /tmp/jb/src/just_runit/install-deps.sh -g "$g" /tmp/bootstrap.toml; \
    done; \
    rm -rf /tmp/jb /tmp/jb.tar.gz /tmp/bootstrap.toml; \
    dnf clean all

# The fingerprint, under ci.Dockerfile's names, so the workflow reads both
# images alike. rpm, not dnf: a query must not reach a mirror.
RUN rpm -qa --qf '%{NAME}\t%{VERSION}-%{RELEASE}\n' | LC_ALL=C sort \
      > /etc/ci-image-packages \
 && sha256sum /etc/ci-image-packages | cut -d' ' -f1 \
      > /etc/ci-image-fingerprint \
 && echo "CI image: $(wc -l < /etc/ci-image-packages) packages," \
         "fingerprint $(cat /etc/ci-image-fingerprint)"

WORKDIR /w
