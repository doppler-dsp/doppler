- **`Dll`'s first code period no longer leaves far too large.** A data
    transition inside the first period after create or reset could cancel
    the sum its output is divided by: the C test's case left 2,048 times too
    large. It is now divided by a level a transition cannot cancel. In
    `AsyncDsssReceiver` this could refuse a signal the search had found
    correctly, 4 of 8,000 hand-seeded trials at 2.8 GHz and 4 dB, now none.
    ([#4044](https://github.com/doppler-dsp/doppler/issues/4044))
