- **Two makes in one Windows clone no longer risk reading a half-written
    `build/msvc-env.mk`**: the file is replaced by a rename from a
    temporary file beside it, not moved in from the system temp directory,
    which on another filesystem is a copy
    ([#3826](https://github.com/doppler-dsp/doppler/issues/3826)).
