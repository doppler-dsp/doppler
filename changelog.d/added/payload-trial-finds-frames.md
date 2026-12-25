- **The payload-BER trial also finds its frames, as a receiver would.**
    `dp_s415_find_frame()` searches the decisions for the 166 bits known
    beforehand, reads the length and checks the FECF. `FrameMeter` counts the
    outcomes, and the truth only judges the place. The error-rate guide shows
    the same method in Python
    ([#3978](https://github.com/doppler-dsp/doppler/issues/3978)).
