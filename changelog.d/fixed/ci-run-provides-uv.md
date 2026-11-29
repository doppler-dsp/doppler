- **`make ci-run` reproduces the CI gates that call uv.** The pinned CI
    image has no uv (CI's jobs install it in a step before make), so
    `make ci-run TARGET=warnings-check` died on `uv: not found` before
    compiling. `ci-run` now installs the pinned uv inside the container
    first, and `make ci-run-check` holds that in the `docker` job
    ([#3433](https://github.com/doppler-dsp/doppler/issues/3433)).
