- **`LockDet` states its rates**
    ([#4046](https://github.com/doppler-dsp/doppler/issues/4046)):
    `set_rates(interval, p_miss, p_false)` says how often it checks and how
    often a check is wrong, and moving a threshold clears them. The state blobs
    of `LockDet` and of every object that holds one change version, so older
    blobs are refused.
