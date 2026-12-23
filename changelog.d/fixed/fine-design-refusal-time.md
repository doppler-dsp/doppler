- **`AsyncDsssReceiver` refuses a design that costs too much without the
    wait.** It built a full-length window at every dwell it tried, so the
    [guide's `refine_max_error_db` example](docs/guide/dsss-receivers.md)
    took seconds to be told no. What is accepted and refused is unchanged
    ([#3997](https://github.com/doppler-dsp/doppler/issues/3997)).
