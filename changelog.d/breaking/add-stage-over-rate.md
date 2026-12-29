- **`dp_frame_add_stage_over()` takes the rate of a convolutional stage.** Two
    arguments came at the end, `emit_num` and `emit_den`: pass 2 and 1 for
    rate 1/2, and 0 and 0 for any other stage. In Python they are optional, and
    calls you have go on as they are
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).
