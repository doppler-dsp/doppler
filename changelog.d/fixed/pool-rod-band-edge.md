- **The thread-pool validator no longer fails on a cell exactly at the edge of
    its band**: a compiler could answer the same test two ways, so a record run
    could refuse its own result. Work exactly 10% off now counts as within 10%
    ([#3910](https://github.com/doppler-dsp/doppler/issues/3910)).
