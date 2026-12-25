/*
 * test_arith_core.c — the arith module's fixed-point free functions.
 *
 * These are the Q15 and Q8 kernels, and the only interesting thing about
 * them is what happens at the rails. A Q-format add is not integer
 * addition: it SATURATES rather than wrapping, because a wrapped sample is
 * a full-scale sign flip in the middle of a waveform and a clipped one is
 * merely clipped. Every claim below is about that boundary, the rounding
 * rule at the LSB, or the identity the kernel is supposed to preserve away
 * from both.
 *
 * The two widths are tested identically on purpose. They are the same
 * source transliterated between 16 and 8 bits, so a defect in one and not
 * the other is exactly what a shared test finds — and doppler#905 records
 * that the two have already diverged in cost, which is a reason to keep
 * checking that they have not diverged in behaviour.
 */
#include "doppler/arith/arith_core.h"
#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define Q15_MAX 32767
#define Q15_MIN (-32768)
#define Q8_MAX 127
#define Q8_MIN (-128)

int
main (void)
{
  /* ── Q15: saturation, not wrap ──────────────────────────────────── */
  {
    const int16_t big[4] = { Q15_MAX, Q15_MIN, Q15_MAX, Q15_MIN };
    const int16_t one[4] = { 1, -1, Q15_MAX, Q15_MIN };
    int16_t       out[4] = { 0 };

    dp_add_q15 (big, 4, one, 4, out);
    DP_CHECK (out[0] == Q15_MAX); /* 32767 + 1 clamps, does not wrap */
    DP_CHECK (out[1] == Q15_MIN);
    DP_CHECK (out[2] == Q15_MAX); /* max + max is still max */
    DP_CHECK (out[3] == Q15_MIN);

    dp_sub_q15 (big, 4, one, 4, out);
    DP_CHECK (out[0] == Q15_MAX - 1);
    DP_CHECK (out[1] == Q15_MIN + 1); /* min - (-1) rises by one, no wrap */
    DP_CHECK (out[2] == 0);
    DP_CHECK (out[3] == 0);

    /* The saturating case for subtract, which the block above does not
       reach: min - max is -65535, which is not a small negative number. */
    {
      const int16_t lo[2]  = { Q15_MIN, Q15_MAX };
      const int16_t hi[2]  = { Q15_MAX, Q15_MIN };
      int16_t       sat[2] = { 0 };
      dp_sub_q15 (lo, 2, hi, 2, sat);
      DP_CHECK (sat[0] == Q15_MIN);
      DP_CHECK (sat[1] == Q15_MAX);
    }
  }

  /* ── Q15: the multiply is a Q15 product, not an integer one ─────── */
  {
    const int16_t a[3]   = { Q15_MAX, 16384, Q15_MIN }; /* 1.0-, 0.5, -1.0 */
    const int16_t b[3]   = { Q15_MAX, 16384, Q15_MIN };
    int16_t       out[3] = { 0 };

    dp_mul_q15 (a, 3, b, 3, out);
    /* 0.5 * 0.5 = 0.25 -> 8192, exactly representable. */
    DP_CHECK (out[1] == 8192);
    /* (1-eps)^2 stays inside the range and near full scale. */
    DP_CHECK (out[0] > 32000 && out[0] <= Q15_MAX);
    /* (-1) * (-1) = +1.0, which Q15 cannot hold -> saturates to max. */
    DP_CHECK (out[2] == Q15_MAX);
  }

  /* ── Q15: the dot product accumulates WIDE ──────────────────────── */
  {
    /* Eight full-scale products overflow a 32-bit Q15 accumulator's
       headroom if the accumulation is done narrow. The return type is
       int64_t precisely so this cannot happen; check the value rather
       than the type, since only the value is observable. */
    int16_t a[8], b[8];
    for (int i = 0; i < 8; i++)
      {
        a[i] = Q15_MAX;
        b[i] = Q15_MAX;
      }
    const int64_t d = dp_dot_q15 (a, 8, b, 8);
    DP_CHECK (d == 8LL * (int64_t)Q15_MAX * (int64_t)Q15_MAX);
    DP_CHECK (d > 0); /* the sign is what a narrow accumulator loses */
  }

  /* ── Q15: shifts saturate on the way up, sign-extend on the way down */
  {
    const int16_t a[4]   = { 16384, -16384, 1, -1 };
    int16_t       out[4] = { 0 };

    dp_shl_q15 (a, 4, out, 1);
    DP_CHECK (out[0] == Q15_MAX); /* 0.5 << 1 = 1.0, not representable */
    DP_CHECK (out[1] == Q15_MIN);
    DP_CHECK (out[2] == 2);
    DP_CHECK (out[3] == -2);

    dp_shr_q15 (a, 4, out, 1);
    DP_CHECK (out[0] == 8192);
    DP_CHECK (out[1] == -8192);
    /* A right shift of a negative odd value must not round toward zero
       differently from the positive case, or a signal acquires a DC term
       proportional to how often it is scaled. */
    DP_CHECK (out[2] == 0 || out[2] == 1);
    DP_CHECK (out[3] == 0 || out[3] == -1);

    /* Shifting by zero is the identity. */
    dp_shl_q15 (a, 4, out, 0);
    for (int i = 0; i < 4; i++)
      DP_CHECK (out[i] == a[i]);
  }

  /* ── Q8: the same claims, same order ────────────────────────────── */
  {
    const int8_t big[4] = { Q8_MAX, Q8_MIN, Q8_MAX, Q8_MIN };
    const int8_t one[4] = { 1, -1, Q8_MAX, Q8_MIN };
    int8_t       out[4] = { 0 };

    dp_add_q8 (big, 4, one, 4, out);
    DP_CHECK (out[0] == Q8_MAX);
    DP_CHECK (out[1] == Q8_MIN);
    DP_CHECK (out[2] == Q8_MAX);
    DP_CHECK (out[3] == Q8_MIN);

    dp_sub_q8 (big, 4, one, 4, out);
    DP_CHECK (out[0] == Q8_MAX - 1);
    DP_CHECK (out[1] == Q8_MIN + 1);
    DP_CHECK (out[2] == 0);
    DP_CHECK (out[3] == 0);

    {
      const int8_t lo[2]  = { Q8_MIN, Q8_MAX };
      const int8_t hi[2]  = { Q8_MAX, Q8_MIN };
      int8_t       sat[2] = { 0 };
      dp_sub_q8 (lo, 2, hi, 2, sat);
      DP_CHECK (sat[0] == Q8_MIN);
      DP_CHECK (sat[1] == Q8_MAX);
    }
  }

  {
    const int8_t a[3]   = { Q8_MAX, 64, Q8_MIN }; /* 1.0-, 0.5, -1.0 */
    const int8_t b[3]   = { Q8_MAX, 64, Q8_MIN };
    int8_t       out[3] = { 0 };

    dp_mul_q8 (a, 3, b, 3, out);
    DP_CHECK (out[1] == 32); /* 0.5 * 0.5 = 0.25 */
    DP_CHECK (out[0] > 120 && out[0] <= Q8_MAX);
    DP_CHECK (out[2] == Q8_MAX); /* (-1)^2 saturates, as in Q15 */
  }

  {
    int8_t a[8], b[8];
    for (int i = 0; i < 8; i++)
      {
        a[i] = Q8_MAX;
        b[i] = Q8_MAX;
      }
    const int32_t d = dp_dot_q8 (a, 8, b, 8);
    DP_CHECK (d == 8 * Q8_MAX * Q8_MAX);
    DP_CHECK (d > 0);
  }

  {
    const int8_t a[4]   = { 64, -64, 1, -1 };
    int8_t       out[4] = { 0 };

    dp_shl_q8 (a, 4, out, 1);
    DP_CHECK (out[0] == Q8_MAX);
    DP_CHECK (out[1] == Q8_MIN);
    DP_CHECK (out[2] == 2);

    dp_shr_q8 (a, 4, out, 1);
    DP_CHECK (out[0] == 32);
    DP_CHECK (out[1] == -32);

    dp_shl_q8 (a, 4, out, 0);
    for (int i = 0; i < 4; i++)
      DP_CHECK (out[i] == a[i]);
  }

  /* ── int64 shifts: no saturation, because there is no Q format ──── */
  {
    const int64_t a[3]   = { 1, -1, 1LL << 40 };
    int64_t       out[3] = { 0 };

    dp_shl_i64 (a, 3, out, 4);
    DP_CHECK (out[0] == 16);
    DP_CHECK (out[1] == -16);
    DP_CHECK (out[2] == (1LL << 44));

    dp_shr_i64 (a, 3, out, 4);
    DP_CHECK (out[2] == (1LL << 36));

    dp_shl_i64 (a, 3, out, 0);
    for (int i = 0; i < 3; i++)
      DP_CHECK (out[i] == a[i]);
  }

  /* ── Length mismatch is the shorter of the two ─────────────────────
     Each two-array kernel, in both argument orders: the shorter length's
     elements are the equal-length call's, and nothing past them is
     written, so a caller's `out` needs only that many (doppler#3749). */
  {
#define SHORTER(FN, T)                                                        \
  do                                                                          \
    {                                                                         \
      const T a[5]     = { 40, 41, 42, 43, 44 };                              \
      const T b[5]     = { 90, 91, 92, 93, 94 };                              \
      T       whole[5] = { 0 };                                               \
      FN (a, 5, b, 5, whole);                                                 \
      for (int swap = 0; swap < 2; swap++)                                    \
        {                                                                     \
          T out[5] = { -77, -77, -77, -77, -77 };                             \
          FN (a, swap ? 2 : 5, b, swap ? 5 : 2, out);                         \
          for (int i = 0; i < 5; i++)                                         \
            DP_CHECK (out[i] == (i < 2 ? whole[i] : (T) - 77));               \
        }                                                                     \
    }                                                                         \
  while (0)
    SHORTER (dp_add_q15, int16_t);
    SHORTER (dp_sub_q15, int16_t);
    SHORTER (dp_mul_q15, int16_t);
    SHORTER (dp_add_q8, int8_t);
    SHORTER (dp_sub_q8, int8_t);
    SHORTER (dp_mul_q8, int8_t);
#undef SHORTER

    /* And one by its values, so the check does not rest on the kernel
       agreeing with itself. */
    const int16_t a[4]   = { 100, 200, 300, 400 };
    const int16_t b[2]   = { 1, 2 };
    int16_t       out[4] = { -1, -1, -1, -1 };

    dp_add_q15 (a, 4, b, 2, out);
    DP_CHECK (out[0] == 101);
    DP_CHECK (out[1] == 202);
    DP_CHECK (out[2] == -1 && out[3] == -1);
  }

  /* ── cmul: one product per sample, wherever the sample sits ──────
     dp_cmul_* promise the same bits for a sample whatever the length of
     the call, its offset in it, or whether the call is in place
     (doppler#2805). Each claim compares bytes between two ways of making
     the same products; the reference check stops all of them agreeing on
     a wrong body. */
#define CMUL_N 200
#define CMUL_CHECKS(SUF, T, RE, IM, U)                                        \
  do                                                                          \
    {                                                                         \
      static T a[CMUL_N], b[CMUL_N], whole[CMUL_N], part[CMUL_N], ip[CMUL_N]; \
      uint32_t st          = 0x3746u;                                         \
      const size_t cuts[]  = { 0, 1, 31, 32, 33, 50, 97, 129, CMUL_N };       \
      int          near_ok = 1;                                               \
      /* / 3.0 fills a double's fraction: a product of two widened floats     \
         is exact in double, and would hide any difference in rounding */     \
      for (size_t i = 0; i < CMUL_N; i++)                                     \
        {                                                                     \
          a[i] = (T)(dp_cgauss (&st) / 3.0);                                  \
          b[i] = (T)(dp_cgauss (&st) / 3.0);                                  \
        }                                                                     \
      dp_cmul_##SUF (a, CMUL_N, b, CMUL_N, whole);                            \
      /* the same data split at arbitrary points, out of place */             \
      for (size_t c = 0; c + 1 < sizeof cuts / sizeof *cuts; c++)             \
        dp_cmul_##SUF (a + cuts[c], cuts[c + 1] - cuts[c], b + cuts[c],       \
                       cuts[c + 1] - cuts[c], part + cuts[c]);                \
      DP_CHECK_MSG (memcmp (whole, part, sizeof whole) == 0,                  \
                    #SUF ": a split call gives the whole call's bytes");      \
      /* in place on a, then on b */                                          \
      memcpy (ip, a, sizeof ip);                                              \
      dp_cmul_##SUF (ip, CMUL_N, b, CMUL_N, ip);                              \
      DP_CHECK_MSG (memcmp (whole, ip, sizeof whole) == 0,                    \
                    #SUF ": in place on a gives the out-of-place bytes");     \
      memcpy (ip, b, sizeof ip);                                              \
      dp_cmul_##SUF (a, CMUL_N, ip, CMUL_N, ip);                              \
      DP_CHECK_MSG (memcmp (whole, ip, sizeof whole) == 0,                    \
                    #SUF ": in place on b gives the out-of-place bytes");     \
      /* in place, split at the same points */                                \
      memcpy (ip, a, sizeof ip);                                              \
      for (size_t c = 0; c + 1 < sizeof cuts / sizeof *cuts; c++)             \
        dp_cmul_##SUF (ip + cuts[c], cuts[c + 1] - cuts[c], b + cuts[c],      \
                       cuts[c + 1] - cuts[c], ip + cuts[c]);                  \
      DP_CHECK_MSG (memcmp (whole, ip, sizeof whole) == 0,                    \
                    #SUF ": split in place gives the whole call's bytes");    \
      /* the same products wherever the buffers sit: a, b and out each        \
         at every element offset across 128 bytes, and in place.  The         \
         offsets differ, so no two share an alignment by accident. */         \
      {                                                                       \
        enum                                                                  \
        {                                                                     \
          OFF = 128 / sizeof (T),                                             \
          M   = 37                                                            \
        };                                                                    \
        static T pa[M + OFF], pb[M + OFF], po[M + OFF];                       \
        int      moved = 0;                                                   \
        for (size_t i = 0; i < OFF; i++)                                      \
          for (size_t j = 0; j < OFF; j++)                                    \
            {                                                                 \
              const size_t k = (i + 3 * j) % OFF;                             \
              memcpy (pa + i, a, M * sizeof *a);                              \
              memcpy (pb + j, b, M * sizeof *b);                              \
              dp_cmul_##SUF (pa + i, M, pb + j, M, po + k);                   \
              moved += memcmp (po + k, whole, M * sizeof *a) != 0;            \
              dp_cmul_##SUF (pa + i, M, pb + j, M, pa + i);                   \
              moved += memcmp (pa + i, whole, M * sizeof *a) != 0;            \
            }                                                                 \
        DP_CHECK_MSG (moved == 0,                                             \
                      #SUF ": the same bytes at every buffer alignment");     \
      }                                                                       \
      /* the products, within the header's 2 u |a| |b| of the exact one;      \
         long double holds a cf32 product exactly and a cf64 one far          \
         inside the bound */                                                  \
      for (size_t i = 0; i < CMUL_N; i++)                                     \
        {                                                                     \
          long double ar = RE (a[i]), ai = IM (a[i]);                         \
          long double br = RE (b[i]), bi = IM (b[i]);                         \
          long double re = ar * br - ai * bi, im = ar * bi + ai * br;         \
          long double bound                                                   \
              = 2.0L * U * sqrtl ((ar * ar + ai * ai) * (br * br + bi * bi)); \
          near_ok &= fabsl ((long double)RE (whole[i]) - re) <= bound         \
                     && fabsl ((long double)IM (whole[i]) - im) <= bound;     \
        }                                                                     \
      DP_CHECK_MSG (near_ok,                                                  \
                    #SUF ": out[i] is a[i] * b[i] within 2 u |a| |b|");       \
      /* min(a_len, b_len): the short operand decides, nothing past it */     \
      T sent[6] = { 7, 7, 7, 7, 7, 7 };                                       \
      dp_cmul_##SUF (a, 5, b, 3, sent);                                       \
      DP_CHECK_MSG (memcmp (sent, whole, 3 * sizeof *sent) == 0               \
                        && sent[3] == 7 && sent[4] == 7,                      \
                    #SUF ": min(a_len, b_len) samples, no more");             \
    }                                                                         \
  while (0)
  CMUL_CHECKS (cf32, float _Complex, crealf, cimagf, 0x1p-24L);
  CMUL_CHECKS (cf64, double _Complex, creal, cimag, 0x1p-53L);

  DP_TEST_END ("test_arith_core");
}
