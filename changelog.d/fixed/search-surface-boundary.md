- **A native build searches 5 to 6 % faster on one thread.** The search's power
    surface now starts on a 64-byte boundary, where `malloc` put it 16 bytes
    past one. The wheels are not native builds and keep their speed
    ([#4202](https://github.com/doppler-dsp/doppler/issues/4202)).
