- **`make install-deps` leaves a dev box with uv at the pin.** A fresh box's
    uv 0.13.13 refused every uv target against the 0.13.6 pin; `install-uv-pin`
    now installs the pin into `~/.local/bin`, and `INSTALL_UV_PIN=0` opts out
    ([#3658](https://github.com/doppler-dsp/doppler/issues/3658)).
