- **A frame description tells a receiver what to look for.**
    `FrameDesc.set_marker()` names the field a frame is found by, where no
    stage tells it, and `FrameDesc.set_fixed()` marks a field that has the
    same bits in every frame (`dp_wfm_frame_set_marker()` and
    `dp_wfm_frame_set_fixed()` in C). A scene file says them with `marker`
    and `fixed`
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
