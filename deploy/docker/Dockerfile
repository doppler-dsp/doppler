# check=skip=InvalidDefaultArgInFrom
# ^ ARG STOCK_REGISTRY has no default on purpose: the Makefile passes it, and
#   a forgotten build-arg must fail the FROM, not fall back to Docker Hub
#   (doppler#1950). BuildKit would otherwise warn on every build.
#
# doppler streaming producer/consumer image for the k8s pipeline.
#
#   # build into minikube's docker daemon (no registry needed):
#   eval $(minikube docker-env)
#   docker build --build-arg STOCK_REGISTRY="$(make -s print-stock-registry)" \
#       --build-arg APT_OPTS="$(make -s print-apt-opts)" \
#       -t doppler-stream:dev -f deploy/docker/Dockerfile .
#
# Builds the static-embedded stream_tool (deploy/docker/stream_tool.c) against
# the doppler core (libdoppler.a, lo object) + the stream tier
# (libdoppler_stream.a, with vendored nats.c folded in).  The whole build is
# pure C, so the runtime image needs only libc.

ARG STOCK_REGISTRY
FROM ${STOCK_REGISTRY}/debian:bookworm AS builder
# The Makefile's apt stall options (APT_OPTS: fail a stalled mirror fast,
# retry), with no default: a docker build never reads the host's apt.conf,
# and a forgotten build-arg must fail here, not run apt with no retry.
ARG APT_OPTS
RUN : "${APT_OPTS:?the APT_OPTS build-arg is required: make -s print-apt-opts}" \
    && apt-get $APT_OPTS update \
    && apt-get $APT_OPTS install -y --no-install-recommends \
        build-essential cmake ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -B build -DBUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build --target doppler_lib_static doppler_stream_static \
        -j"$(nproc)" \
 && gcc -c deploy/docker/stream_tool.c -Inative/inc -O2 -o /tmp/tool.o \
 && gcc /tmp/tool.o build/libdoppler_stream.a build/libdoppler.a \
        -lm -lpthread \
        -o /usr/local/bin/stream_tool

FROM ${STOCK_REGISTRY}/debian:bookworm-slim
COPY --from=builder /usr/local/bin/stream_tool /usr/local/bin/stream_tool
ENTRYPOINT ["stream_tool"]
