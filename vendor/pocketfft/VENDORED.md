# Vendored pocketfft

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://github.com/mreineck/pocketfft
- **Revision:** header 81d171a (master, 2019-05-10); pocketfft_c99.c c314ef4 (2018-11-13)
- **License:** `BSD-3-Clause`
- **License text:** `vendor/pocketfft/LICENSE.md`
- **Built by:** `native/src/fft/CMakeLists.txt` (module fft)

## Local changes

- `vendor/pocketfft/pocketfft_c99.c` lines 16-18: include renamed to pocketfft/pocketfft_c99.h, to avoid colliding with doppler's own header
- `vendor/pocketfft/pocketfft_c99.c` lines 283-292: the complex passes replaced by the template include, instantiated over double
- `vendor/pocketfft/pocketfft_c99.c` lines 1542-1636: a second instantiation of the passes over four floats, with its plan and transforms
- `vendor/pocketfft/pocketfft_c99.h` lines 34-47: declarations of the four-float plan and transforms
- `vendor/pocketfft/pocketfft_cpass.inc` lines 1-712: the complex-pass template moved out of pocketfft_c99.c, its names made parameters

## Notes

The header is byte-identical to upstream master at 81d171a outside the lines above; cfft_length and rfft_length are upstream declarations. native/inc/doppler/pocketfft/pocketfft_private.h is doppler's own header and is not vendored. Revision, the re-vendoring procedure and the proof that the double build is unchanged: vendor/pocketfft/README.md.
