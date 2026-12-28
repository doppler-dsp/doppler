- **The 415.1 receiver is certified on both links by commands anyone can run.**
    `make validate-async-receiver-certify` measures the error rate with and without
    pre-compensation at 11 and 12 MSa/s, and the errors and lock times against a
    release you name. `make validate-async-receiver-rate` also holds the link
    without pre-compensation over the peak of its steepest pass, and
    `make validate-async-receiver-events` draws fades, swaps and Doppler steps at
    random. The design page lists what each one asserts
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).
