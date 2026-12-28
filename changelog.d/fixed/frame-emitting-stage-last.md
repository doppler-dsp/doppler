- **A frame description with a stage after its convolutional code is refused.**
    It was accepted, and the frame came out with some of its coded bits
    overwritten and no error. A description that does this now fails to build:
    put the convolutional code last. A stage that covers nothing may still
    follow it ([#4217](https://github.com/doppler-dsp/doppler/issues/4217)).
