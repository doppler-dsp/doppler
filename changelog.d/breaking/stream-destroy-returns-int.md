- **The stream destroys and `dp_ctx_release()` return `int`; they returned
    `void`.** `DP_ERR_TIMEOUT` says that the connection could not be closed in
    1 s. A call that ignores the result is unchanged. A pointer to one of them
    needs the new type: `int (*) (dp_sub_t *)`
    ([#4122](https://github.com/doppler-dsp/doppler/issues/4122)).
