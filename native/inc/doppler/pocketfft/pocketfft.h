#ifndef DP_POCKETFFT_H
#define DP_POCKETFFT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

  typedef struct dp_pocketfft_plan dp_pocketfft_plan;

  /* Create 1D plan */
  dp_pocketfft_plan *dp_pocketfft_plan_1d (size_t n, int sign);

  /*
   * Execute 1D.  in/out must point to an array of interleaved double
   * pairs (real, imag) — i.e. double _Complex[] in C, std::complex<double>[]
   * in C++.  Using void* keeps the header valid in both languages.
   */
  void dp_pocketfft_execute_1d (dp_pocketfft_plan *p, const void *in,
                                void *out);
  void dp_pocketfft_execute_1d_cf32 (dp_pocketfft_plan *p, const void *in,
                                  void *out);

  /*
   * Integer-IQ 1D execute: `in` is interleaved int16 (ci16) or int8 (ci8)
   * I/Q (2 ints per complex sample, length 2*n); `out` is float _Complex[n].
   * The int->float scale (v/32768 for ci16, v/128 for ci8, matching the cvt
   * module's full-scale ±1.0 convention) is folded into the transform's input
   * read, so there is no separate conversion pass.  Native-float (PFFFT) on
   * supported sizes, else promote-to-double pocketfft.
   */
  void dp_pocketfft_execute_1d_ci16 (dp_pocketfft_plan *p, const void *in,
                                  void *out);
  void dp_pocketfft_execute_1d_ci8 (dp_pocketfft_plan *p, const void *in, void *out);

  /* Destroy plan */
  void dp_pocketfft_destroy_plan (dp_pocketfft_plan *p);

#ifdef __cplusplus
}
#endif

#endif /* DP_POCKETFFT_H */
