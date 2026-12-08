- **`doppler.cellular.Downlink` renders an LTE or NR downlink radio frame**
    (TS 36.211, TS 38.211; 15 kHz, normal prefix, no coding) as a layout
    over `Ofdm`: the reference signal (LTE's CRS port 0, NR's DM-RS type 1)
    and primary sync signal at the standard's elements and values, the
    control region, PBCH and SSS as QPSK stand-ins, and the payload on one
    constellation, QPSK to 256-QAM, by 38.211 5.1's mapper.
    `Downlink(standard="nr").frame(bits)` is 10 ms at 30.72 MHz; `points()`
    gives the constellation points in layout order. C:
    `dp_cellular_create`, `dp_cellular_frame`, `dp_cellular_points`, and
    `dp_cellular_rs_sequence`, the reference sequence `r(m)`.
