- **Ctrl+C ends a send in time on a busy machine too.** With a server that does not read
    and more work than CPUs, each send after the press could take some 3 s longer than it
    should: it gave the CPU away 1,000 times before it asked about the stop. Now it asks
    every tenth of a second
    ([#4348](https://github.com/doppler-dsp/doppler/issues/4348)).
