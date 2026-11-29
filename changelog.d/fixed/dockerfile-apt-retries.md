- **Every `apt-get` in a Dockerfile fails a stalled mirror fast and
    retries.** A docker build never read the host's apt stall config, so
    one refused connection to the Ubuntu mirror failed a whole image
    build. The Makefile declares the timeout and retries once; every
    Dockerfile takes them as `APT_OPTS`, every build passes it, and
    `make lint-apt-stall` holds both.
