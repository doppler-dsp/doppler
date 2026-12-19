/**
 * @file pocketfft_private.h
 * @brief The four-lane cf32 executes of the vendored pocketfft plan.
 *
 * Kept out of pocketfft.h because no caller outside the library needs
 * them: their users are fft_core.c's many-sequence executes and the fft
 * tests. A `_private.h` is not exported from the shared library
 * (check_installed_headers.py); a component reaches it through the static
 * archive. A public header must not include it.
 */
#ifndef DP_POCKETFFT_PRIVATE_H
#define DP_POCKETFFT_PRIVATE_H

#include "doppler/pocketfft/pocketfft.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /*
   * Four 1-D cf32 transforms of one plan at once, in float, through the
   * vendored pocketfft's passes built over four-float vectors (#3746 item
   * 8).  `g` holds n groups of 8 floats, group j being sample j of the
   * four transforms, their real parts then their imaginary parts; it is
   * transformed in place, unscaled like the other executes, with no
   * allocation: the lane plan's scratch is made with it (#3767).  Returns
   * 0; or -1, with `g` untouched, when the plan has no lane build
   * (dp_pocketfft_has_lanes() is 0).
   */
  int dp_pocketfft_has_lanes (const pocketfft_plan *p);

  /*
   * Whether two plans of one length run every execute down the same path:
   * both with pffft or both without, and both with the lane build or both
   * without.  Each is set up non-fatally (a refused allocation leaves the
   * slower path), and the paths may round differently, so an engine that
   * must give another's bytes has to match it here (fft_core.c, a worker's
   * engine).
   */
  int dp_pocketfft_same_paths (const pocketfft_plan *a,
                               const pocketfft_plan *b);
  int dp_pocketfft_execute_1d_lanes_cf32 (pocketfft_plan *p, float *g);

#ifdef __cplusplus
}
#endif

#endif /* DP_POCKETFFT_PRIVATE_H */
