- **`doppler.detection.NMS`: streaming 1-D non-maximum suppression.** Each
    peak is the first maximum of its neighbourhood within `half_width` samples,
    above a per-sample `floor`, and it is emitted `half_width` samples late.
    `update` returns the peaks decided so far and `flush` the rest. The state
    can be saved with `get_state` and restored with `set_state`, so a stream
    split anywhere resumes with the same peaks. The design is
    [`docs/design/detection-nms.md`](docs/design/detection-nms.md), and the
    guide section is [Streaming peak picking](docs/guide/detection.md).
