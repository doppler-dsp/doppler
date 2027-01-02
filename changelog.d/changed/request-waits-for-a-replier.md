- **`Requester.recv()` waits for a `Replier` that is not running yet**, as it
    was documented to, instead of raising at once. The two may start in any
    order, and the request never arrives twice. With `timeout_ms` it raises
    `TimeoutError`, no longer `RuntimeError`, and says if nobody replies. In C,
    `dp_req_recv()` and `dp_req_recv_signal()` do the same and return
    `DP_ERR_TIMEOUT`. `DP_ERR_NO_REPLIER` is now what a send returns while nobody
    replies and the request before it still waits; in Python it raises `RuntimeError`
    ([#4320](https://github.com/doppler-dsp/doppler/issues/4320)).
