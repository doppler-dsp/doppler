# Vendored pocketfft

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://github.com/mreineck/pocketfft
- **Revision:** header 81d171a (master, 2019-05-10); pocketfft_c99.c c314ef4 (2018-11-13)
- **License:** `BSD-3-Clause`
- **License text:** `vendor/pocketfft/LICENSE.md`
- **Built by:** `native/src/fft/CMakeLists.txt` (module fft)

## Local changes

- `vendor/pocketfft/pocketfft_c99.c` lines 16-18: include renamed to pocketfft/pocketfft_c99.h, to avoid colliding with doppler's own header
- `vendor/pocketfft/pocketfft_c99.c` lines 280-283: the complex plan carries its transform scratch (#3767)
- `vendor/pocketfft/pocketfft_c99.c` lines 287-296: the complex passes replaced by the template include, instantiated over double
- `vendor/pocketfft/pocketfft_c99.c` lines 387-388: destroy_cfftp_plan declared ahead of make_cfftp_plan, which frees through it on a refused scratch (#3767)
- `vendor/pocketfft/pocketfft_c99.c` lines 399-421: make_cfftp_plan allocates the plan's scratch, destroy_cfftp_plan frees it (#3767)
- `vendor/pocketfft/pocketfft_c99.c` lines 1558-1731: a second and a third instantiation of the passes, over four floats and over two doubles (#3768), each with its plan, its scratch and its transforms
- `vendor/pocketfft/pocketfft_c99.h` lines 34-60: declarations of the four-float and two-double plans and transforms
- `vendor/pocketfft/pocketfft_cpass.inc` lines 1-728: the complex-pass template moved out of pocketfft_c99.c, its names made parameters, its scratch the plan's and its first pass ahead of the loop (#3767)

## Notes

The header is byte-identical to upstream master at 81d171a outside the lines above; cfft_length and rfft_length are upstream declarations. native/inc/doppler/pocketfft/pocketfft_private.h is doppler's own header and is not vendored. Revision, the re-vendoring procedure and the proofs that the double build's output is unchanged: vendor/pocketfft/README.md. Change 4 leaves Bluestein's per-call buffer as upstream has it (#3769).
