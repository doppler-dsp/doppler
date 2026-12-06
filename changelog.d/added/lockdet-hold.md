- **`LockDet` has an opt-in hold that freezes a look with too few decision
    transitions.** `configure_hold(hold_k)` sets the threshold, and
    `step_held(metric, n_c)` takes the owner's transition count for the
    look's block: below `hold_k` the look neither declares nor drops, and
    the verify run is untouched. The hold is off by default (`hold_k = 0`),
    and the state layout is version 2, so blobs written by version 1 are
    refused. Its threshold is sized by `dp_det_transition_threshold()`
    ([#3572](https://github.com/doppler-dsp/doppler/issues/3572) tracks its
    measured operating point and user story).
