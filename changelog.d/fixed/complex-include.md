- **native/ C includes `doppler/dp_complex.h`, never `<complex.h>`**:
    MSVC's `<complex.h>` has no `crealf`/`cimagf`/`cabsf` for
    `_Complex float`, so a direct include compiled on every platform but
    Windows; the 37 direct includers are converted and `make lint`
    refuses a new one
    ([#3803](https://github.com/doppler-dsp/doppler/issues/3803)).
