- **A per-trial payload-bit record and summary for the DTTL BER plan.**
    `validate_payload_ber_trial` sends the 415.1-B-1 period (gap, dot
    pattern, start sequence, TC frame) and records per period the TC
    frame's raw BER, its first symbols, the dot pattern's errors and
    whole-symbol slips from the receiver's strobe-time probe; each trial
    reads slipped, destroyed, degraded or recovered.
    `summarize_payload_ber.py` prints one row per SNR with intervals.
    Six gates run under `make test-sweep`.
