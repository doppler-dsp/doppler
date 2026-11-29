- **No pipe in doppler's own shell feeds a reader that stops early.**
    Under pipefail, `producer | grep -q` or `| head` fails by timing, and
    a `!` in front inverts it, so a check or an `if` could decide wrongly.
    The 24 such pipes now drain their input, and `make lint` runs the
    vendored `pipefail-readers.py` over every tracked shell file
    ([#3389](https://github.com/doppler-dsp/doppler/issues/3389)).
