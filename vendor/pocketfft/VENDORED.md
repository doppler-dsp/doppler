# Vendored pocketfft

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://github.com/mreineck/pocketfft
- **Revision:** header 81d171a (master, 2019-05-10); pocketfft_c99.c c314ef4 (2018-11-13)
- **License:** `BSD-3-Clause`
- **License text:** `vendor/pocketfft/LICENSE.md`
- **Built by:** `native/src/fft/CMakeLists.txt` (module fft)

## Local changes

- `vendor/pocketfft/pocketfft_c99.c` lines 16-18: include renamed to pocketfft/pocketfft_c99.h, to avoid colliding with doppler's own header

## Notes

The header is byte-identical to 81d171a: cfft_length and rfft_length are upstream. Item 8 (ffb1d1542) adds pocketfft_cpass.inc, a four-float instantiation and cfft4_* declarations; this entry is rebased when it lands.
