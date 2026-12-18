- **`dp_det_nms_*`: streaming 1-D non-maximum suppression**, the C core
    under the detector's peak picking. Each peak is the first maximum of its
    neighbourhood within `W` samples, above a per-sample floor, and it is
    emitted `W` samples late. Not yet bound to Python; the design is
    `docs/design/detection-nms.md`.
