- **`locked` never comes up on noise, and a check says so.** The
    `AsyncDsssReceiver` certification now tracks false seeds until the
    receiver lets go, and fails if `locked` rises once, at both carriers and
    with or without pre-compensation. The same count with a real signal must
    see it rise. A short version runs in CI
    ([#3143](https://github.com/doppler-dsp/doppler/issues/3143)).
