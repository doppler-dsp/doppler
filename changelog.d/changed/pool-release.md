- **A `Ccsds415Pool` frees a receiver when its symbols go bad.** It used to wait for
    the code lock to drop as well, and another signal's code can hold that up. A
    receiver is now free `fade_hold_s` after its symbol lock drops, and that is 0.3 s
    by default, not 2 s, as on `Ccsds415Receiver`. Pass a longer `fade_hold_s` to ride
    out longer dropouts. `released_lost` counts every such release, on
    `AsyncDsssPool` with `reacquire=True` too, where it stayed 0
    ([#4180](https://github.com/doppler-dsp/doppler/issues/4180)).
