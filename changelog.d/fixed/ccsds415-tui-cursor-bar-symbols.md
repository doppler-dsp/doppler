- **The 415 C++ project's `make tui`**: the terminal's cursor no longer shows
    beside the display, and comes back however the program ends. Ctrl-C now
    ends it as `q` does, where it did nothing or left it drawing into the
    restored terminal, and so does closing its window. The progress bar keeps
    its length to the end, and the symbols fill their panel at any Es/N0, on
    one scale for the whole run
    ([The TUI](docs/example-projects/rpm-consumer/ccsds-415.md#the-tui),
    [#4212](https://github.com/doppler-dsp/doppler/issues/4212)).
