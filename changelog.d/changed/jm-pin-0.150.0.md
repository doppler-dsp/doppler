- **just-makeit pin 0.145.0 → 0.150.0.** A row of a record array reads its
    fields with a dot as well, `reader.frames()[0].at`; `["at"]` works as
    before, and is the way to a field whose name NumPy uses itself, like
    `flags`. `doppler.wfm.RateInterval` and `doppler.ber.RateInterval` are
    one class. `set_state()` with a blob of the wrong length says both
    lengths and what may be the cause. Most methods called
    after `close()` or `destroy()` name the class now, "Reader is closed" or
    "DelayCf64 is destroyed"; some of `FFT`, `Synth` and telemetry still say
    "destroyed" alone.
