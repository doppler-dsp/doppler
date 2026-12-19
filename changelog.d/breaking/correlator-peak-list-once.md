- **A search that lists many peaks reads its surface once, not once a peak**
    ([#3795](https://github.com/doppler-dsp/doppler/issues/3795)): the same
    peaks, from the largest value of each 256-cell block. Breaking for C
    code that reads `dp_correlator_part_t::best`, which is gone, and for
    binaries built against the old header: `dp_correlator_state_t` grew, so
    rebuild them. Saved states still load. Native x86-64, `make bench-ab`
    twice: one-thread search dwells 3 to 5% faster, `push[sf=15,spc=2]` 30%;
    `execute[accumulate][n=63]` and the detector's `push[frame=127]`, which
    read no field that moved, 2 to 3% slower.
