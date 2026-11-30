- **`doppler-specan` peaks read the right frequency across the span.**
    `SpecanEngine` scaled a peak by the span, which is one bin narrower than
    the display it was found in, so a peak at offset `f` read `-f / bins`
    off: 2.2 kHz at 900 kHz in a 1.875 MHz span, and nothing at the center.
    It now uses the bin-to-Hz mapping `specan_core.h` documents. The docs
    page's recorded demo now labels its frequency axis from the span, not
    `fs_out`, which had placed its 100 kHz tone at 128 kHz.
