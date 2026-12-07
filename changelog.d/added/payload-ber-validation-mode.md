- **A per-trial frames-delivered record for the DTTL acceptance run.**
    `validate_payload_ber_trial` sends the 415.1-B-1 period and reads each
    TC frame at its own lag: delivered when its payload is sound, lost
    otherwise, with the start sequence read beside its expectation, the
    first symbols after the gap, and slips and gap drift from the strobe
    probe. `summarize_payload_ber.py` prints one row per SNR and writes one
    row per trial. Six gates run under `make test-sweep`.
