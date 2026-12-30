- **`dp_async_dsss_receiver_reset()` drops the signals a search-only receiver
    found and nobody took.** After `dp_async_dsss_receiver_set_search_only()`,
    `dp_async_dsss_receiver_take_picks()` could give out one from before the
    reset. C only; the receiver pools took each one in time.
