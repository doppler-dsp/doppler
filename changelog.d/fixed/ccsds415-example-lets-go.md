- **A receiver copied from the C++ 415 example lets go of a lost signal.** The
    example passed 0 for the fade hold, which keeps a signal for ever; it now
    passes the 415 default, `DP_CCSDS_415_FADE_HOLD_S`. If you copied the call
    from an earlier release, change that argument
    ([The project](docs/example-projects/rpm-consumer/ccsds-415.md),
    [#4212](https://github.com/doppler-dsp/doppler/issues/4212)).
