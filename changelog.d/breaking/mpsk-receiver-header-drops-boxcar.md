- **`mpsk_receiver_core.h` no longer includes `boxcar_core.h`.** The
    receiver dropped its boxcar when the Costas arm went (gh-768), and
    the include outlived it. Code that called `dp_boxcar_*` through this
    header alone now includes `doppler/boxcar/boxcar_core.h` itself.
