- **A state saved by an earlier `AsyncDsssReceiver`, `Ccsds415Receiver` or
    `AsyncDsssPool` is refused** by `set_state()`, with the object left as it
    was: the receiver's timing loop changed
    ([#3132](https://github.com/doppler-dsp/doppler/issues/3132)).
