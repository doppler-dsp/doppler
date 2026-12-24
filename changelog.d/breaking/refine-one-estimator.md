- **`AsyncDsssReceiver` never tracks a carrier its refine could not
    confirm** ([#4006](https://github.com/doppler-dsp/doppler/issues/4006)):
    with `m = 2` a detection that fails the fine estimate's check is searched
    again ([guide](docs/guide/dsss-receivers.md)), not tracked on a fallback
    that could be thousands of hertz off. `refine_design_margin_db`,
    `refine_zero_pad` and `refine_sequential` act only without a fine
    estimate (`m = 4`), as do the `.ref.*` telemetry probes; at `m = 2` read
    `.ref_fine.hz`, `.n` and `.snr_db`. State saved by an earlier receiver or
    `AsyncDsssPool` is refused.
