- **`FFT2D` is now the rows, then the columns, through `execute_many`**:
    every shape is faster in CF32, 1.18x to 2.37x on one thread and most
    where a length is awkward (90 x 1024, 2046 x 90), and CF64 ties or wins
    except two shapes measured inside their run-to-run spread, 64 x 800
    (0.983) and 90 x 2046 (0.991)
    ([#3746](https://github.com/doppler-dsp/doppler/issues/3746)). Output
    changes in the last bits, as two 1-D passes; each bin is held to
    `(B(nx) + B(ny)) u sum|x|` of the exact 2-D DFT. See the
    [FFT guide](docs/guide/fft.md).
