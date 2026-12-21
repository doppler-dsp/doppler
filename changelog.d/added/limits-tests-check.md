- **`make lint` fails a validation report whose limits no test asserts**:
    `make limits-tests-check` requires each `tests/validation/*/validate.py`
    to be listed in its module's `test_validation_limits.py`, built with
    `write=False` and asserted on `failures()`. All 44 reports pass, so
    there is no exemption list
    ([#3798](https://github.com/doppler-dsp/doppler/issues/3798)).
