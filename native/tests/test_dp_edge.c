/**
 * @file test_dp_edge.c
 * @brief dp_edge_test.h's self-test.
 *
 * Each expected chip is from Python, whose division is the IEEE one: the
 * smallest `n` with `n / cps >= k`, found by stepping `n` about `k cps` and
 * dividing. Nothing here comes from the C clock or from dp_edge_stored().
 * The rows are symbol 0, powers of two, an exact tie on each side of its
 * chip, doppler#1725's edge and the six near-ties of doppler#3497, with the
 * 2.2 GHz ones also at the next double up, where no edge is early. An exact
 * halfway quotient needs `cps (k - h)` to be a whole number, which takes a
 * `cps` near 2^52, past the header's range, so there is no row for one.
 *
 * The control: the plain ceiling of `k cps` (here with `cps` exact, in
 * integers) misses some of these rows, which the header must not.
 */
#include "dp_edge_test.h"
#include "dp_test.h"

#include <stdio.h>

static const struct
{
  uint64_t k;
  double   cps;
  uint64_t edge;
} rows[] = {
  { UINT64_C (0), 0x1.0be12ca9612cbp+10,
    UINT64_C (0) }, /* symbol 0 opens on chip 0 */
  { UINT64_C (1), 0x1.0000000000000p+0, UINT64_C (1) }, /* one chip a symbol */
  { UINT64_C (4194304), 0x1.0000000000001p+0,
    UINT64_C (4194305) }, /* a power of two, one chip and a hair */
  { UINT64_C (7), 0x1.8000000000000p+0, UINT64_C (11) }, /* a fraction */
  { UINT64_C (8), 0x1.8000000000000p+0,
    UINT64_C (12) }, /* a tie on a power of two */
  { UINT64_C (51), 0x1.1c2aaaaaaaaabp+10,
    UINT64_C (57970) }, /* doppler#1725's edge */
  { UINT64_C (1989), 0x1.0be12ca9612cbp+10,
    UINT64_C (2131251) }, /* nominal 2.2 GHz: a tie, a chip late */
  { UINT64_C (9945), 0x1.0be12ca9612cbp+10,
    UINT64_C (10656250) }, /* nominal 2.2 GHz: a tie on its chip */
  { UINT64_C (1989), 0x1.54f00a4bf00a5p+10,
    UINT64_C (2712500) }, /* nominal 2.8 GHz */
  { UINT64_C (7956), 0x1.54f00a4bf00a5p+10,
    UINT64_C (10850000) }, /* nominal 2.8 GHz */
  { UINT64_C (1187775), 0x1.0be13e37a864cp+10,
    UINT64_C (1272723982) }, /* 2.2 GHz at -1 ppm: a near-tie, early */
  { UINT64_C (1187775), 0x1.0be13e37a864dp+10,
    UINT64_C (1272723983) }, /* and a bit up, not early */
  { UINT64_C (2375550), 0x1.0be13e37a864cp+10,
    UINT64_C (2545447964) }, /* 2.2 GHz at -1 ppm: a near-tie, early */
  { UINT64_C (2375550), 0x1.0be13e37a864dp+10,
    UINT64_C (2545447965) }, /* and a bit up, not early */
  { UINT64_C (3563325), 0x1.0be13e37a864cp+10,
    UINT64_C (3818171946) }, /* 2.2 GHz at -1 ppm: a near-tie, early */
  { UINT64_C (3563325), 0x1.0be13e37a864dp+10,
    UINT64_C (3818171947) }, /* and a bit up, not early */
  { UINT64_C (1765001), 0x1.54f020a3ed978p+10,
    UINT64_C (2407023630) }, /* 2.8 GHz at -1 ppm: a near-tie, early */
  { UINT64_C (3530002), 0x1.54f020a3ed978p+10,
    UINT64_C (4814047260) }, /* 2.8 GHz at -1 ppm: a near-tie, early */
  { UINT64_C (3774347), 0x1.54eff3f3f56adp+10,
    UINT64_C (5147262946) }, /* 2.8 GHz at +1 ppm: a near-tie, early */
  { UINT64_C (1048576), 0x1.0be12ca9612cbp+10,
    UINT64_C (1123568427) }, /* a power of two */
  { UINT64_C (1048575), 0x1.0be12ca9612cbp+10,
    UINT64_C (1123567355) }, /* below it */
  { UINT64_C (1048577), 0x1.0be12ca9612cbp+10,
    UINT64_C (1123569498) }, /* above it */
  { UINT64_C (4000000), 0x1.54f00a4bf00a5p+10,
    UINT64_C (5455002514) }, /* the last symbol checked elsewhere */
};

/* ceil (k cps), exact: cps = m 2^-s, and k m fits 128 bits by halves. */
static uint64_t
plain_ceiling (uint64_t k, double cps)
{
  int            e;
  const double   f  = frexp (cps, &e);
  const uint64_t m  = (uint64_t)ldexp (f, 53);
  const int      s  = 53 - e;
  const uint64_t lo = (m & 0xFFFFFFFFu) * k;
  const uint64_t hi = (m >> 32) * k + (lo >> 32);
  /* k m = hi 2^32 + (lo mod 2^32), over 2^s, and s is 32 to 52 here */
  const uint64_t n = hi >> (s - 32);
  const uint64_t left
      = (hi & ((UINT64_C (1) << (s - 32)) - 1u)) | (lo & 0xFFFFFFFFu);
  return n + (left != 0);
}

int
main (void)
{
  size_t missed = 0;
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    {
      const uint64_t got = dp_edge_stored (rows[i].k, rows[i].cps);
      if (got != rows[i].edge)
        printf ("  symbol %llu at %a: %llu, not %llu\n",
                (unsigned long long)rows[i].k, rows[i].cps,
                (unsigned long long)got, (unsigned long long)rows[i].edge);
      DP_CHECK_MSG (got == rows[i].edge, "the edge is the IEEE division's");
      missed += plain_ceiling (rows[i].k, rows[i].cps) != rows[i].edge;
    }
  printf ("  the plain ceiling misses %zu of %zu rows\n", missed,
          sizeof rows / sizeof *rows);
  DP_CHECK_MSG (missed >= 3, "the control fails");
  DP_TEST_END ("test_dp_edge");
}
