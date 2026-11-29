- **The matched rectangle's derivative bank is readable beside each output.**
    `dp_RateConverter_execute_ctrl_push_pair()` returns each output's
    derivative-bank value `dy`, its arm and the factor `cu` to the unit-noise
    arm, the three things the derivative-bank timing detector reads.
    `dp_resamp_set_dbank()` gives a Resampler that second bank. C only for
    now ([#3423](https://github.com/doppler-dsp/doppler/issues/3423);
    [#3359](https://github.com/doppler-dsp/doppler/issues/3359)).
