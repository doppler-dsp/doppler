- **Ctrl+C on Windows asks a C program to stop instead of ending it.** A
    program that armed only `dp_interrupt_on_signal(SIGINT)` was killed, and
    `wfmgen` was one of them: its capture was left with a header that said it
    held no data. A handler installed with `signal()` before the call,
    Python's included, still hears the event; one registered directly with
    `SetConsoleCtrlHandler()` before it does not
    ([#4132](https://github.com/doppler-dsp/doppler/issues/4132)).
