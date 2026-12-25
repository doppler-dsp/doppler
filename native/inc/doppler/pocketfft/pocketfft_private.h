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
  int dp_pocketfft_has_lanes (const dp_pocketfft_plan *p);

  /*
   * Whether two plans of one length run every execute down the same path:
   * both with pffft or both without, and both with the lane build or both
   * without.  Each is set up non-fatally (a refused allocation leaves the
   * slower path), and the paths may round differently, so an engine that
   * must give another's bytes has to match it here (fft_core.c, a worker's
   * engine).
   */
  int dp_pocketfft_same_paths (const dp_pocketfft_plan *a,
                               const dp_pocketfft_plan *b);
  int dp_pocketfft_execute_1d_lanes_cf32 (dp_pocketfft_plan *p, float *g);

  /*
   * The same for cf64, two transforms at once (#3768): `g` holds n groups
   * of 4 doubles, the two real parts then the two imaginary parts.  Built
   * on request, because only a caller that runs cf64 batches needs it: it
   * is a scratch buffer of 4 n doubles.  add_ tries once in a plan's life
   * and returns whether the plan has it; asked_ is whether it was tried;
   * drop_ frees it and leaves the plan without it for good, for an instance
   * one of whose plans was refused it (fft_core.c, lanes_ready_cf64).
   */
  int  dp_pocketfft_add_lanes_cf64 (dp_pocketfft_plan *p);
  int  dp_pocketfft_asked_lanes_cf64 (const dp_pocketfft_plan *p);
  void dp_pocketfft_drop_lanes_cf64 (dp_pocketfft_plan *p);
  int dp_pocketfft_has_lanes_cf64 (const dp_pocketfft_plan *p);
  int dp_pocketfft_execute_1d_lanes_cf64 (dp_pocketfft_plan *p, double *g);

#ifdef __cplusplus
}
#endif

#endif /* DP_POCKETFFT_PRIVATE_H */
