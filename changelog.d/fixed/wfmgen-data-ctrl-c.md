- **Ctrl+C ends `wfmgen --data-from-file -` while data keep coming.** It asked
    for the stop only after a wait that brought nothing, so a sender that wrote
    often enough kept it running until a whole frame had come
    ([#4308](https://github.com/doppler-dsp/doppler/issues/4308)).
