- **`make ci-run TARGET='pyext test-python'` passes in the CI image**: three
    gate tests asked make about the container's build and checked the answer
    against the host's defaults
    ([#3817](https://github.com/doppler-dsp/doppler/issues/3817)).
