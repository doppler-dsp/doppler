- **A frame reader or receiver that is refused memory says `out of memory`.**
    `FrameReader` blamed `conf` when its error count got none, and
    `AsyncDsssReceiver`, `Ccsds415Receiver` and the pools passed that on
    ([#4302](https://github.com/doppler-dsp/doppler/issues/4302)).
