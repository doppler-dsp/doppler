- **`make` works with any installed uv**, on every platform. When the uv on
    `PATH` is not the version doppler pins, `make` fetches that one into the
    user's cache and uses it, instead of failing in uv's refusal
    ([#3694](https://github.com/doppler-dsp/doppler/issues/3694)).
