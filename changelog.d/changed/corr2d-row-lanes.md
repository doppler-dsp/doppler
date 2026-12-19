- **A correlation map transforms its rows four at a time** at a code
    length pffft does not take, such as 1023, 2046 or 100, where the
    compiler has the float lanes. At those lengths the last bits of a map
    change, within the FFT's stated error bound; a peak, a detection and
    every other decision stay as they were. A map is still the same bytes
    at any thread count and however a batch is cut. One map split across
    threads now keeps at most a quarter as many busy as it has rows
    ([#3767](https://github.com/doppler-dsp/doppler/issues/3767)).
