- **The FFT benchmark times every single transform back to back.** A row's
    time used to depend on what ran before it, so 256 points read slower than
    1,024 on a small Arm core. The 256-point rows are therefore not comparable
    with v0.95.0's: on x86 they read 7 to 21 % less time with no change to the
    FFT. The other lengths stay within 5 %
    ([#4274](https://github.com/doppler-dsp/doppler/issues/4274)).
