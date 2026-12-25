- **Closing a stream socket while another thread is using it no longer
    crashes.** `close()` (C: `dp_*_destroy()`) returns without waiting for
    the call. A blocked receive ends within about 100 ms, with
    `RuntimeError` in Python and `DP_ERR_CLOSED` in C; a send runs to its
    end. A C thread that calls repeatedly takes a hold with the new
    `dp_ctx_retain()` / `dp_ctx_release()`. See the
    [streaming guide](docs/guide/streaming.md#closing-a-socket-from-another-thread)
    ([#2063](https://github.com/doppler-dsp/doppler/issues/2063)).
