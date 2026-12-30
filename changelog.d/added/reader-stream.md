- **`Reader.stream()`: a recording in chunks, with one `for` loop.** Chunks of
    65,536 samples, however long the file is; `follow=True` goes on with a file
    that is still being written. In C, `DP_STREAM_BLOCK` is the same size
    ([#4268](https://github.com/doppler-dsp/doppler/issues/4268),
    [the guide](docs/guide/chunking.md)).
