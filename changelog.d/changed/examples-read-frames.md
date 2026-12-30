- **The CCSDS 415 examples read frames from the receiver itself.** The pool demo
    and the pool scene count each emitter's good frames with `frames()` and
    `frame_data()` in place of lining symbols up by hand, and
    `ccsds415_frames.py` no longer searches for a marker.
