- **`AsyncDsssReceiver` reports each symbol's strobe on the input clock.**
    The telemetry probe `<prefix>.sym.t` places every emitted symbol's
    content in input samples, through the demodulator, the rate converter
    and the code loop, so a timing-loop measurement can be scored against a
    scene's truth: within 0.002 symbol rms on a noiseless scene. It is
    read-only ([#3177](https://github.com/doppler-dsp/doppler/issues/3177)).
