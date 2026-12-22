- **An offline make waits on the uv pin's fetch once, not in every nested
    make**: a failed fetch of the pinned uv is remembered for the rest of
    the top-level make, so a nested make skips it instead of waiting out
    uv's roughly 13 s timeout again
    ([#3824](https://github.com/doppler-dsp/doppler/issues/3824)).
