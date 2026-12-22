- **The FFT guide shows how to speed up a column batch on a wide
    power-of-two grid**: allocate the rows a little longer than the grid.
    The bins are the same, and the unpadded batch took up to 1.41 times as
    long on one x86-64 machine and 1.93 on one aarch64 one
    ([the guide](docs/guide/fft.md),
    [#3809](https://github.com/doppler-dsp/doppler/issues/3809)).
