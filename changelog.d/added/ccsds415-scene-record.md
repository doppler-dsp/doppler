- **The 415.1-B-1 scene as one record from Python.**
    `doppler.ccsds.ccsds415_scene(fc, spc, start_hz)` returns a
    `Ccsds415Scene` holding the chip rate, the rate converter's ratio, and
    the Doppler's start and rate in ppm, bit for bit `dp_ccsds_415_scene()`'s
    (a by-value module record, just-makeit 0.138.0's #2755). The spec demo's
    Python twin reads it in place of the literals it typed.
