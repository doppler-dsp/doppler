- **`StateFilter.margins(delay)` says how much gain error the loop can take.**
    It gives the loop gains the filter is stable between, and its phase and
    delay margins. A third-order loop breaks below a lower gain edge whatever
    its gains are; the design page now proves it, and compares this filter's
    gains with every other shape. See
    [the guide](docs/guide/tracking-loops.md#what-the-loop-needs-of-the-rest)
    ([#3123](https://github.com/doppler-dsp/doppler/issues/3123)).
