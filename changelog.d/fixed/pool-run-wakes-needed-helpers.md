- **A parallel run wakes only the helper threads it can use.** A run of
    `n` items on a thread pool used to wake every helper and wait for each,
    so 2 items on a 16-thread pool cost 3.7 times what they cost on a pool
    of 2. It now wakes at most one helper per item past the first
    ([#2696](https://github.com/doppler-dsp/doppler/issues/2696)).
