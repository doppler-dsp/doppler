- **In C, `dp_req_recv()` returns `DP_ERR_NO_REPLIER` when nobody replies**,
    where it returned `DP_ERR_RECV`; `dp_req_recv_signal()` as well. A program
    that compares with `DP_ERR_RECV` to find that case has to compare with the
    new code. In Python it stays a `RuntimeError`
    ([#4269](https://github.com/doppler-dsp/doppler/issues/4269)).
