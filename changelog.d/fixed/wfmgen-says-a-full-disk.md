- **`wfmgen` fails when its output could not all be written**: exit status 1 and
    a message, on a full disk for one. It used to exit 0,
    and with `--continuous` it ran on.
