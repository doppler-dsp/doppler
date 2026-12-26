- **`doppler/doppler.h` now gives every public API.** It lacked the module
    functions (`dp_wfm_*`, `dp_snr_*` and more), the stream API and the CCSDS
    telemetry headers, so a C program had to add those by hand. A program that
    calls the stream API still links `doppler::stream` (#4136).
