- **Closing the console window on Windows lets a program finish its files.**
    `wfmgen`, and any program that arms `SIGTERM` with
    `dp_interrupt_on_signal()`, was ended at once, and an open capture kept a
    header that said it held no data. It now has the time Windows allows, about
    5 s, to see the flag and return
    ([Interrupt guide](docs/guide/interrupt.md)).
