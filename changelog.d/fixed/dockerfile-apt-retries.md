- **Every `apt-get` in a container fails a stalled mirror fast and
    retries.** Neither a docker build nor a `docker run` reads the host's
    apt stall config, so one refused mirror connection failed a whole
    image build or package smoke. The Makefile declares the timeout and
    retries once; Dockerfiles take them as `APT_OPTS`, container scripts
    write them as a drop-in, and `make lint-apt-stall` holds both.
