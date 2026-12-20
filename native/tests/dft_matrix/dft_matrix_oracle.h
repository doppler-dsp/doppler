/**
 * @file dft_matrix_oracle.h
 * @brief The long-double direct sum the matrix DFT is measured against.
 *
 * Shared by the C pins (test_dft_matrix_core.c) and the certification
 * harness (native/validation/dft_matrix_certify.c), so the two cannot
 * disagree about what the reference is. It is a direct sum written here,
 * never an FFT: an FFT would share the failure modes of the thing it checks.
 */
#ifndef DFT_MATRIX_ORACLE_H
#define DFT_MATRIX_ORACLE_H

#include "doppler/dp_complex.h"
#include <math.h>
#include <stddef.h>

/* 2 pi, spelled out, in long double. */
#define TWO_PI_L 6.283185307179586476925286766559L

/** Centred offset of bin m on a count-bin axis: m - (count - 1) / 2. */
static inline long double
bin_offset (size_t m, size_t count)
{
  return (long double)m - (long double)(count - 1) / 2.0L;
}

/**
 * @brief Direct sum, Y[r][c] = sum_y sum_x exp(j s 2 pi (f_r y + g_c x)) X.
 *
 * The phase is reduced to [0, 1) cycles in long double before cos/sin, so
 * the oracle is accurate well below the float tolerance. `a` receives
 * sum |X|, the magnitude that sets the bound of each bin (decision 5).
 */
static inline void
oracle (const float _Complex *in, size_t in_stride, size_t ly, size_t lx,
        double fcr, double dfr, size_t nr, double fcc, double dfc, size_t nc,
        int sign, long double *yre, long double *yim, long double *a)
{
  for (size_t r = 0; r < nr; r++)
    {
      const long double fy
          = (long double)fcr + bin_offset (r, nr) * (long double)dfr;
      for (size_t c = 0; c < nc; c++)
        {
          const long double gx
              = (long double)fcc + bin_offset (c, nc) * (long double)dfc;
          long double sr = 0.0L, si = 0.0L, sa = 0.0L;
          for (size_t y = 0; y < ly; y++)
            for (size_t x = 0; x < lx; x++)
              {
                const float _Complex v = in[y * in_stride + x];
                long double ph = fy * (long double)y + gx * (long double)x;
                ph -= floorl (ph);
                const long double th = TWO_PI_L * ph;
                const long double cr = cosl (th);
                const long double ci = (long double)sign * sinl (th);
                const long double vr = crealf (v), vi = cimagf (v);
                sr += vr * cr - vi * ci;
                si += vr * ci + vi * cr;
                sa += cabsf (v);
              }
          yre[r * nc + c] = sr;
          yim[r * nc + c] = si;
          if (a)
            a[r * nc + c] = sa;
        }
    }
}

#endif /* DFT_MATRIX_ORACLE_H */
