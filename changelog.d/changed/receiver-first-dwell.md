- **A new `AsyncDsssReceiver`'s first search dwell costs what the later ones
    do** ([#4048](https://github.com/doppler-dsp/doppler/issues/4048)):
    creating it now runs the search and the fine estimate once, on zeros. At
    the CCSDS 415.1-B-1 point the slowest push of the first dwell goes from
    2.8 to 1.6 ms at 2.2 GHz and from 3.2 to 1.9 ms at 2.8 GHz, and the push
    that starts tracking from 0.6 to 0.46 ms and from 1.0 to 0.66 ms; creating
    a receiver takes 8 to 11 ms longer (x86-64). The results do not change. A
    pool's own receivers run the fine estimate only, since they never search.
