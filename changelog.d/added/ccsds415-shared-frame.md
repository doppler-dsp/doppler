- **One shared CCSDS 415 frame description for receivers.**
    `dp_ccsds_415_frame_default()` returns it: there is nothing to build, free
    or check, and it reads frames of every length
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
