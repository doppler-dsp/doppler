# Vendored PFFFT

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://bitbucket.org/jpommier/pffft
- **Revision:** 09796885cd5b9da5692242de2df0d81e5e1f3d21
- **License:** `LicenseRef-pffft-FFTPACK-UCAR`
- **License text:** `vendor/pffft/pffft.c` lines 1-46 (inline notice)
- **Built by:** `native/src/fft/CMakeLists.txt` (module fft)

## Local changes

- `vendor/pffft/pffft.c` lines 1246: pffft_new_setup returns 0 when its setup struct is refused, instead of writing through NULL; backported from the maintained fork, marton78/pffft at 993f43fe6d7e, see #3760
- `vendor/pffft/pffft.c` lines 1258: pffft_new_setup frees the struct and returns 0 when its twiddle data is refused, instead of writing through NULL; backported from marton78/pffft at 993f43fe6d7e, see #3760

## Notes

pffft.h is byte-identical to upstream at the revision, and pffft.c is outside the lines above. Re-vendoring from the maintained fork, which carries the same two checks: #3760. Upstream ships no license file at any revision; the inline notice is the license text. Its clause 3 names NCAR, UCAR and sponsors, and its warranty wording differs from BSD-3-Clause, so it is not declared BSD-3-Clause.
