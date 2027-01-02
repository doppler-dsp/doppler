- **A capture that ran into a full disk no longer claims samples it doesn't
    hold.** A BLUE header gave up to twice the number in the file, or 0. It
    now has the real one, SigMF, raw and CSV get their sidecar if there is room
    for it, and no later write is put behind the gap. A CSV file ends with a
    whole line, from `wfmgen` too: half a one read back as another number
    ([#4322](https://github.com/doppler-dsp/doppler/issues/4322)).
