- **`FrameReader` takes a stream of bits and gives you the frames in it.**
    Give it the frame's description and push bits as they come. Each frame
    comes out with its last bit, whatever its length, in either sign, with its
    codes undone and its check made. No search, no length and no block size
    to pick. It counts good and bad frames on the way, for `fer()`
    ([Reading Frames](https://doppler-dsp.github.io/doppler/guide/reading-frames/),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
