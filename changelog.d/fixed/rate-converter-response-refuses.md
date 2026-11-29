- **`dp_RateConverter_response()` refuses on a failed allocation.** It
    aborted the process; it now returns `DP_ERR_MEMORY`, and
    `dp_RateConverter_response_len()` returns 0.
