/**
 * @file syncword_verify.c
 * @brief The sync word search's false alarms and its place, counted.
 *
 * Three questions, each with the answer that would be wrong beside it:
 *
 * - `pfa`: how often one random place is accepted, against
 *   dp_syncword_pfa(). Half of it, the rate for one polarity, must fall
 *   outside the interval.
 * - `window`: how often a whole search of random bits finds something at the
 *   tolerance dp_syncword_max_errors_for() gives. A looser tolerance must
 *   break the budget. The same searches with a span must find as often.
 * - `place`: where a marker that repeats is found, with a span and without,
 *   behind random bits and a run of zeros, in both polarities. A marker of
 *   random bits needs no span and is the control. A wrong place is counted
 *   against dp_sync_misplace_pred(), the marker's likeness to itself.
 *
 * Intervals are dp_ber_ci()'s: events in exposures.
 *
 *   validate_syncword_verify            the sweep
 *   validate_syncword_verify --check    the regression subset
 *   ... --emit                          CSV blocks, for the report
 */
#include "doppler/syncword/syncword_core.h"
#include "dp_ber_test.h"
#include "dp_rng_test.h"
#include "dp_sync_test.h"
#include "dp_test.h"
#include <stdio.h>
#include <string.h>

#define CONF 0.999
#define NMAX 166

static int g_emit;

static void
random_bits (uint8_t *b, size_t n, uint32_t *st)
{
  for (size_t i = 0; i < n; i++)
    b[i] = (uint8_t)(dp_xs32 (st) >> 31);
}

static int
within (dp_ber_ci_t c, double p)
{
  return p >= c.lo && p <= c.hi;
}

static dp_syncword_state_t *
random_marker (size_t n, uint32_t *st)
{
  uint8_t m[NMAX];
  random_bits (m, n, st);
  return dp_syncword_create (m, n);
}

/* One place at a time, so every trial is independent of the last. */
static int
pfa (unsigned long trials)
{
  static const struct
  {
    size_t   n;
    uint32_t t;
  } AT[] = { { 13, 2 }, { 32, 8 }, { 166, 66 } };
  if (g_emit)
    printf ("# pfa\nbits,max_errors,trials,hits,lo,hi,said\n");
  for (size_t k = 0; k < sizeof AT / sizeof AT[0]; k++)
    {
      uint32_t             st   = 897u + (uint32_t)k;
      dp_syncword_state_t *f    = random_marker (AT[k].n, &st);
      unsigned long        hits = 0;
      DP_REQUIRE (f != NULL);
      for (unsigned long i = 0; i < trials; i++)
        {
          uint8_t w[NMAX];
          random_bits (w, AT[k].n, &st);
          hits += (unsigned long)dp_syncword_find (f, w, AT[k].n, AT[k].t)
                      .found;
        }
      const dp_ber_ci_t c    = dp_ber_ci (hits, trials, CONF);
      const double      said = dp_syncword_pfa (f, AT[k].t);
      if (g_emit)
        printf ("%zu,%u,%lu,%lu,%.6g,%.6g,%.6g\n", AT[k].n, AT[k].t, trials,
                hits, c.lo, c.hi, said);
      else
        printf ("pfa     %3zu bits, %2u errors: %.3e [%.3e, %.3e] said %.3e\n",
                AT[k].n, AT[k].t, c.p_hat, c.lo, c.hi, said);
      DP_CHECK_MSG (within (c, said), "one place's rate is the one said");
      DP_CHECK_MSG (!within (c, said / 2.0), "one polarity's rate is seen");
      dp_syncword_destroy (f);
    }
  return 0;
}

static int
window (unsigned long trials)
{
  enum
  {
    WMAX = 1000
  };
  static const size_t N[]    = { 32, 166 };
  static const size_t W[]    = { 100, WMAX };
  const double        budget = 0.1;
  if (g_emit)
    printf ("# window\nbits,places,budget,max_errors,trials,found,lo,hi,"
            "span_found,loose_errors,loose_found,loose_lo,loose_hi\n");
  for (size_t a = 0; a < 2; a++)
    for (size_t b = 0; b < 2; b++)
      {
        uint32_t             st = 3978u + (uint32_t)(2 * a + b);
        dp_syncword_state_t *f  = random_marker (N[a], &st);
        DP_REQUIRE (f != NULL);
        const int t = dp_syncword_max_errors_for (f, W[b], budget);
        DP_REQUIRE (t >= 0);
        const uint32_t loose = (uint32_t)t + (uint32_t)(N[a] / 16u);
        const size_t   len   = W[b] + N[a] - 1u;
        unsigned long  hit = 0, span = 0, more = 0;
        for (unsigned long i = 0; i < trials; i++)
          {
            uint8_t w[WMAX + NMAX];
            random_bits (w, len, &st);
            const uint32_t e = (uint32_t)t;
            hit += (unsigned long)dp_syncword_find (f, w, len, e).found;
            span += (unsigned long)dp_syncword_find_span (f, w, len, e, 128u)
                        .found;
            more += (unsigned long)dp_syncword_find (f, w, len, loose).found;
          }
        const dp_ber_ci_t c = dp_ber_ci (hit, trials, CONF);
        const dp_ber_ci_t m = dp_ber_ci (more, trials, CONF);
        if (g_emit)
          printf ("%zu,%zu,%g,%d,%lu,%lu,%.6g,%.6g,%lu,%u,%lu,%.6g,%.6g\n",
                  N[a], W[b], budget, t, trials, hit, c.lo, c.hi, span, loose,
                  more, m.lo, m.hi);
        else
          printf ("window  %3zu bits, %4zu places, %2d errors: %.4f "
                  "[%.4f, %.4f] of %.2f; %u errors: %.4f\n",
                  N[a], W[b], t, c.p_hat, c.lo, c.hi, budget, loose, m.p_hat);
        DP_CHECK_MSG (hit > 0, "random bits are accepted at all");
        DP_CHECK_MSG (c.lo < budget, "a search stays within its budget");
        DP_CHECK_MSG (m.lo > budget, "a looser tolerance breaks it");
        DP_CHECK_MSG (span == hit, "a span changes no search's answer");
        dp_syncword_destroy (f);
      }
  return 0;
}

/* The markers `place` looks for. An alternating run and a start word is how
   CCSDS 231.0-B-4 opens a frame; the last has header bits a receiver knows
   behind it. */
enum
{
  RUN  = 128,
  LEAD = 300,
  ZERO = 275,
  TAIL = 200,
  LEN  = LEAD + ZERO + NMAX + TAIL
};

static size_t
marker (size_t which, uint8_t *m, uint32_t *st)
{
  if (which == 0u)
    {
      random_bits (m, NMAX, st);
      return NMAX;
    }
  for (size_t i = 0; i < RUN; i++)
    m[i] = (uint8_t)(1u ^ (i & 1u));
  for (size_t i = 0; i < 16u; i++)
    m[RUN + i] = (uint8_t)((0xEB90u >> (15u - i)) & 1u);
  if (which == 1u)
    return RUN + 16u;
  /* Header: 6 fixed bits, a 10-bit and a 6-bit identifier. */
  for (size_t i = 0; i < NMAX - RUN - 16u; i++)
    m[RUN + 16u + i] = (uint8_t)((0x080A81u >> (21u - i)) & 1u);
  return NMAX;
}

static int
place (unsigned long base)
{
  /* BPSK's bit error rate at 10, 7 and 4 dB, and one far past use. */
  static const double BER[] = { 3.87e-6, 7.73e-4, 1.25e-2, 5e-2 };
  if (g_emit)
    printf ("# place\nmarker,bits,ber,max_errors,trials,missed,first_wrong,"
            "span_wrong,span_lo,span_hi,predicted,one_polarity,"
            "polarity_wrong\n");
  for (size_t k = 0; k < 3u; k++)
    for (size_t b = 0; b < sizeof BER / sizeof BER[0]; b++)
      {
        uint32_t             st = 415u + (uint32_t)(8u * k + b);
        uint8_t              m[NMAX];
        const size_t         n = marker (k, m, &st);
        dp_syncword_state_t *f = dp_syncword_create (m, n);
        DP_REQUIRE (f != NULL);
        const int t = dp_syncword_max_errors_for (f, LEN, 1e-6);
        DP_REQUIRE (t >= 0);
        /* The one cell where a wrong repeat is common enough to count. */
        const int           often  = k == 1u && b == 3u;
        const unsigned long trials = often && base < 20000ul ? 20000ul : base;
        const double pred = dp_sync_misplace_pred (m, n, BER[b], RUN, 1);
        const double one
            = often ? dp_sync_misplace_pred (m, n, BER[b], RUN, 0) : 0.0;
        unsigned long missed = 0, first = 0, best = 0, pol = 0;
        for (unsigned long i = 0; i < trials; i++)
          {
            uint8_t       w[LEN];
            const uint8_t inv = (uint8_t)(i & 1u);
            random_bits (w, LEN, &st);
            memset (w + LEAD, 0, ZERO);
            memcpy (w + LEAD + ZERO, m, n);
            for (size_t j = 0; j < LEN; j++)
              w[j] ^= (uint8_t)(inv ^ (dp_uni (&st) < BER[b]));
            const dp_syncword_result_t one
                = dp_syncword_find (f, w, LEN, (uint32_t)t);
            const dp_syncword_result_t hit
                = dp_syncword_find_span (f, w, LEN, (uint32_t)t, RUN);
            missed += (unsigned long)!hit.found;
            first += (unsigned long)(one.found && one.offset != LEAD + ZERO);
            const int off = hit.found && hit.offset != LEAD + ZERO;
            best += (unsigned long)off;
            pol += (unsigned long)(hit.found && !off && hit.inverted != inv);
          }
        const dp_ber_ci_t c = dp_ber_ci (best, trials, CONF);
        if (g_emit)
          printf ("%zu,%zu,%g,%d,%lu,%lu,%lu,%lu,%.6g,%.6g,%.3g,%.3g,%lu\n", k,
                  n, BER[b], t, trials, missed, first, best, c.lo, c.hi, pred,
                  one, pol);
        else
          printf (
              "place   marker %zu, %zu bits, BER %.2e, %d errors: missed "
              "%lu, first wrong %lu, with a span %lu of %lu (at most %.2e, "
              "predicted %.1e)\n",
              k, n, BER[b], t, missed, first, best, trials, c.hi, pred);
        DP_CHECK_MSG (missed == 0, "the marker is found");
        DP_CHECK_MSG (c.lo <= pred, "a wrong place no oftener than predicted");
        if (often)
          {
            DP_CHECK_MSG (within (c, pred), "and as often, where countable");
            DP_CHECK_MSG (c.lo > one, "one polarity's rate is too low");
          }
        DP_CHECK_MSG (pol == 0, "in the polarity it was sent");
        if (k == 0u)
          DP_CHECK_MSG (first == 0, "a random marker needs no span");
        else
          DP_CHECK_MSG (first == trials, "a repeating one is found early");
        dp_syncword_destroy (f);
      }
  return 0;
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      g_emit |= strcmp (argv[i], "--emit") == 0;
    }
  if (pfa (check ? 100000ul : 1000000ul))
    return 1;
  if (window (check ? 3000ul : 30000ul))
    return 1;
  if (place (check ? 2000ul : 50000ul))
    return 1;
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_syncword_verify");
}
