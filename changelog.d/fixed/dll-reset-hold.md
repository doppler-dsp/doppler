- **`Dll.reset()` and `CarrierAcquisition.reset()` give a new object's
    state.** `dp_dll_reset()` left a held loop holding
    (`dp_dll_set_coast()`), at the old signal's rate, and kept the error sum
    `dp_dll_take_error()` reads, so a reused C `Dll` could start on the last
    signal's hold. `CarrierAcquisition` kept its last test's threshold in
    `get_state()`; no estimate used it.
    ([#3972](https://github.com/doppler-dsp/doppler/issues/3972))
