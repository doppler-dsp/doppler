- **`LockDet` has an opt-in hold: a block-level flip limit that drops a live
    lock.** `configure_hold(hold_n, hold_k)` groups looks into blocks of
    `hold_n`; at a block's end, a lock still held after `hold_k` or more
    decision flips inside that block is dropped. The hold is off by default,
    and the state snapshot is now version 2, so blobs written by version 1
    are refused. The sizing for `hold_k` is
    `dp_det_transition_threshold()`
    ([#3572](https://github.com/doppler-dsp/doppler/issues/3572) tracks its
    measured operating point and user story).
