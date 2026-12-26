- **A new C test or validation harness takes its Gaussian noise from the
    library's `awgn`.** `make lint` refuses one that draws its own; the 63
    files that already do are listed with their reasons, and the list may
    only shrink (#937).
