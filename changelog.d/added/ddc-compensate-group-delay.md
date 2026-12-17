- **`DDC(compensate=1)`, and `group_delay` on `DDC` and `RateConverter`.**
    A plain DDC on a CIC plan was flat only to about 0.1 fs_out (−3.65 dB at
    0.25 fs_out); with `compensate=1` it is −0.20 dB there (#1571).
    `group_delay` says where an output sits on the input's timeline (output
    `k` carries input `k / rate - group_delay`), so aligning a timestamp no
    longer needs an impulse probe; `DDC.stages` names the cascade (#3746).
