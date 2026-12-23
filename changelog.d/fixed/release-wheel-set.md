- **A release with a wheel missing stops before PyPI, and says which.** The
    set is every Python each platform supports, checked by name before
    publishing and again by `make ship`. PyPI now also waits for the C
    archives, so a failed one leaves nothing public.
    ([#3820](https://github.com/doppler-dsp/doppler/issues/3820))
