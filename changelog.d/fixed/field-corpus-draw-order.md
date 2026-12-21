- **The Field corpus is the same on every compiler.** One seed gave it
    2606 accepted texts on x86-64 and 2605 on aarch64, because C left the
    order of its draws to the compiler. The counts are now held, and the
    lint that catches two draws in one statement reaches the benches
    ([#3838](https://github.com/doppler-dsp/doppler/issues/3838)).
