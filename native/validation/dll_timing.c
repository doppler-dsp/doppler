/**
 * @file dll_timing.c
 * @brief What the Dll says about its own time and its signal, against what is.
 *
 *   lock_interval  dp_dll_get_lock_interval() beside the samples between two
 *                  changes of the lock statistic, counted: one segment, four,
 *                  and four with the data-symbol period on, on data that turns
 *                  over every symbol, on random data and on noise alone. The
 *                  control is the interval a reader would take from the
 *                  correlation window, which is shorter than the symbol.
 *   code_wraps     dp_dll_get_code_wraps() beside a second Dll fed the same
 *                  samples one at a time, whose dp_dll_get_code_phase() falls
 *                  at each wrap. Calls of a period, of several, of under one
 *                  and of drawn lengths, on a code fast enough that the wrap
 *                  slides across the calls' edges. The control puts the wraps
 *                  at whole periods from the call's start.
 *
 *   beside         ".early" and ".late", means over the settled half, on a
 * clean code and on one with an echo of half its amplitude half a chip late,
 * with the loop held and tracking, a window of a period, of the look-back and
 * of the symbol aid. Beside them what ".e" alone shows. sample_snr
 * dp_dll_get_sample_snr() on a period's SNR that is given, in the same three
 * ways, with the limit the header's spread puts on the mean; what it reads
 * without taking the noise out of the prompt; and dp_dll_get_lock_decisions()
 * beside the changes of the value.
 *
 *   validate_dll_timing            the long run
 *   validate_dll_timing --check    the regression subset
 *   ... --emit                     CSV blocks, for the report
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_emit;

static void
make_code (uint8_t *code, size_t sf)
{
  uint32_t st = 17u;
  for (size_t i = 0; i < sf; i++)
    code[i] = dp_bit (&st) > 0 ? 0u : 1u;
}

static int
lock_interval (size_t periods)
{
  enum
  {
    SF    = 63,
    SPS   = 4,
    TE    = SF * SPS,
    LOOKS = 10
  };
  static const struct
  {
    size_t segments;
    double period;
  } c[] = { { 1, 0.0 }, { 4, 0.0 }, { 4, 4.0 }, { 4, 4.19 }, { 4, 5.33 } };
  static const char *const sigs[] = { "none", "random", "turning over" };
  uint8_t                  code[SF];
  make_code (code, SF);
  if (g_emit)
    printf ("# lock_interval\n"
            "segments,period,data,decisions,counted,said,by_window\n");
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    for (int sig = 2; sig >= 0; sig--)
      {
        dp_dll_state_t *d = dp_dll_create (code, SF, SPS, 0.0, 0.002, 0.707,
                                           0.5, c[k].segments);
        DP_REQUIRE (d != NULL);
        if (c[k].period > 0.0)
          DP_REQUIRE (dp_dll_set_symbol_period (d, c[k].period) == DP_OK);
        DP_REQUIRE (dp_dll_configure_lock (d, 1e-3, LOOKS, 0.0) == DP_OK);
        /* The symbol in samples; without a period, one that never ends. */
        const double sym = c[k].period * TE / (double)c[k].segments;
        uint32_t     nst = 77u, bst = 5u;
        float _Complex x[TE], y[8];
        double bit = 1.0, next = sym, was = 0.0;
        size_t t = 0, first = 0, last = 0, n = 0;
        for (size_t p = 0; p < periods; p++)
          {
            for (size_t i = 0; i < TE; i++, t++)
              {
                if (sym > 0.0 && (double)t >= next)
                  {
                    bit = sig == 2 ? -bit : dp_bit (&bst) > 0 ? 1.0 : -1.0;
                    next += sym;
                  }
                const double s
                    = (sig > 0) * bit * (code[i / SPS] ? -1.0 : 1.0);
                x[i] = (float)s + dp_cgauss (&nst);
              }
            (void)dp_dll_steps (d, x, TE, y, 8);
            const double now = dp_dll_get_lock_stat (d);
            /* The first eighth is the window being found. */
            if (now != was && p >= periods / 8)
              {
                if (!n++)
                  first = t;
                last = t;
              }
            was = now;
          }
        DP_REQUIRE (n > 100);
        const double got   = (double)(last - first) / (double)(n - 1);
        const double said  = dp_dll_get_lock_interval (d);
        const double win   = c[k].period > 0.0
                                 ? (double)dp_dll_get_symbol_window (d) * LOOKS
                                       * TE / (double)c[k].segments
                                 : 0.0;
        const int    exact = sig == 2 || c[k].period == 0.0;
        DP_CHECK_MSG (got > 0.999 * said
                          && got < (exact ? 1.001 : 1.03) * said,
                      "the decisions come as often as said");
        DP_CHECK_MSG (win == 0.0 || got > 1.1 * win,
                      "and not as often as the window would say");
        if (g_emit)
          printf ("%zu,%.2f,%s,%zu,%.2f,%.2f,%.2f\n", c[k].segments,
                  c[k].period, sigs[sig], n - 1, got, said, win);
        dp_dll_destroy (d);
      }
  return 0;
}

static int
code_wraps (int calls)
{
  enum
  {
    SF  = 31,
    SPS = 4,
    TE  = SF * SPS,
    MAX = 5 * TE
  };
  static const struct
  {
    const char *name;
    size_t      len; /* 0: drawn, 1 to MAX */
  } c[] = { { "a period", TE },
            { "five periods", MAX },
            { "7 samples", 7 },
            { "one and a half", 3 * TE / 2 },
            { "drawn", 0 } };
  uint8_t code[SF];
  make_code (code, SF);
  if (g_emit)
    printf ("# code_wraps\n"
            "call,calls,wraps,said,none,two,worst,by_period\n");
  for (size_t k = 0; k < sizeof c / sizeof *c; k++)
    {
      /* a reports; b is the truth, one sample at a time. */
      dp_dll_state_t *a
          = dp_dll_create (code, SF, SPS, 11.3, 1e-4, 0.707, 0.5, 4);
      dp_dll_state_t *b
          = dp_dll_create (code, SF, SPS, 11.3, 1e-4, 0.707, 0.5, 4);
      DP_REQUIRE (a != NULL && b != NULL);
      dp_dll_set_rate_aid (a, 2e-3);
      dp_dll_set_rate_aid (b, 2e-3);
      static float _Complex x[MAX], y[64];
      double   at[16], worst = 0.0, naive = 0.0;
      uint32_t st = 3u, lst = 9u;
      size_t   wraps = 0, said = 0, none = 0, two = 0;
      for (int q = 0; q < calls; q++)
        {
          const size_t len = c[k].len ? c[k].len : 1u + dp_xs32 (&lst) % MAX;
          for (size_t i = 0; i < len; i++)
            x[i] = dp_cgauss (&st);
          (void)dp_dll_steps (a, x, len, y, 64);
          const size_t n = dp_dll_get_code_wraps (a, at, 16);
          size_t       w = 0;
          for (size_t i = 0; i < len; i++)
            {
              const double was = dp_dll_get_code_phase (b);
              (void)dp_dll_steps (b, x + i, 1, y, 64);
              if (dp_dll_get_code_phase (b) >= was)
                continue;
              /* It wrapped within sample i: from i to i + 1. */
              if (w < n)
                worst = fmax (
                    worst, fmax ((double)i - at[w], at[w] - (double)i - 1.0));
              w++;
              naive = fmax (naive, fabs ((double)(w * TE) - (double)i));
            }
          DP_CHECK_MSG (w == n, "as many wraps as said");
          wraps += w;
          said += n;
          none += w == 0;
          two += w == 2;
        }
      DP_CHECK_MSG (worst < 0.05, "each in the sample it fell in");
      DP_CHECK_MSG (naive > 1.0, "and not at whole periods from the start");
      if (g_emit)
        printf ("%s,%d,%zu,%zu,%zu,%zu,%.4f,%.1f\n", c[k].name, calls, wraps,
                said, none, two, worst, naive);
      dp_dll_destroy (a);
      dp_dll_destroy (b);
    }
  return 0;
}

/* A loop on a code of 1,023 at 3.42 samples a chip, a period of 3,500, whose
   steers and looks span a period (0), the look-back (1) or the symbol aid's
   window (2). */
#define LONG_SF 1023u
#define LONG_TE 3500u
static const char *const ways[] = { "period", "look-back", "symbol aid" };

static dp_dll_state_t *
long_loop (const uint8_t *code, int way, double at, double bn)
{
  dp_dll_state_t *d = dp_dll_create (code, LONG_SF, (double)LONG_TE / LONG_SF,
                                     at, bn, 0.707, 0.5, way ? 4 : 1);
  if (d && way == 2 && dp_dll_set_symbol_period (d, 4.0) != DP_OK)
    return NULL;
  return d;
}

/* The code against itself @p t chips away, a unit for the whole of it, each
   chip a pulse and the replica's edges half a chip long: the periodic
   correlation at whole chips, interpolated, and averaged over a quarter chip
   either side. */
static double
self (const uint8_t *code, double t)
{
  double sum = 0.0;
  for (int j = 0; j < 100; j++)
    {
      const double u    = t + (j + 0.5) / 200.0 - 0.25;
      const double lo   = floor (u);
      double       c[2] = { 0.0, 0.0 };
      for (int k = 0; k < 2; k++)
        for (size_t i = 0; i < LONG_SF; i++)
          c[k] += code[i]
                          == code[(size_t)((double)(i + LONG_SF) + lo + k)
                                  % LONG_SF]
                      ? 1.0
                      : -1.0;
      sum += c[0] + (u - lo) * (c[1] - c[0]);
    }
  return sum / (100.0 * LONG_SF);
}

/* What the two probes read on that code with an echo, @p r of its amplitude
   and half a chip late: at the code's own place (@p held), or where the loop
   settles, the two equal. */
static void
beside_theory (const uint8_t *code, double r, int held, double want[2])
{
  double lo = 0.0, hi = 0.5, t = 0.0;
  for (int k = 0; k < (held || r == 0.0 ? 1 : 16); k++)
    {
      t = held || r == 0.0 ? 0.0 : 0.5 * (lo + hi);
      double at[3];
      for (int j = 0; j < 3; j++)
        {
          const double u = t + 0.5 * (j - 1);
          at[j]          = self (code, u) + r * self (code, u - 0.5);
        }
      want[0]                          = at[0] / at[1];
      want[1]                          = at[2] / at[1];
      *(want[1] > want[0] ? &lo : &hi) = t;
    }
}

static int
beside (size_t periods)
{
  const size_t    len = periods * LONG_TE;
  uint8_t         code[LONG_SF];
  float _Complex *x   = malloc (len * sizeof *x);
  float _Complex *y   = malloc (8 * periods * sizeof *y);
  dp_tlm_rec_t   *rec = malloc (16 * periods * sizeof *rec);
  DP_REQUIRE (x && y && rec);
  dp_dsss_gold_1023 (code);
  if (g_emit)
    printf (
        "# "
        "beside\necho,loop,window,early,late,e,want_early,want_late,apart\n");
  double clean[2];
  beside_theory (code, 0.0, 1, clean);
  /* 4 (1 + s) / (7 + s), s the code against itself one chip apart. */
  DP_CHECK_NEAR (clean[0], 4.0 * (1.0 - 65.0 / 1023) / (7.0 - 65.0 / 1023),
                 1e-3);
  for (int echo = 0; echo < 2; echo++)
    {
      const double sps = (double)LONG_TE / LONG_SF;
      dp_dsss_echo (x, len, code, LONG_SF, sps, 1.0f, echo ? 0.5f : 0.0f);
      for (int held = 0; held < 2; held++)
        for (int way = 0; way < 3; way++)
          {
            double want[2];
            beside_theory (code, echo ? 0.5 : 0.0, held, want);
            dp_dll_state_t *d
                = long_loop (code, way, LONG_SF - 0.5 / sps, 0.02);
            dp_tlm_t *t = dp_tlm_create (1u << 14);
            DP_REQUIRE (d && t && 16 * periods <= 1u << 14);
            dp_dll_set_coast (d, held);
            DP_REQUIRE (dp_dll_set_telemetry (d, t, "o", 1) == DP_OK);
            (void)dp_dll_steps (d, x, len, y, 8 * periods);
            const char *const name[] = { "o.early", "o.late", "o.e" };
            double            mean[3];
            const size_t      n = dp_tlm_read (t, 0, rec, 16 * periods);
            for (int p = 0; p < 3; p++)
              {
                const int id  = dp_tlm_probe_id (t, name[p]);
                double    sum = 0.0;
                size_t    m   = 0;
                for (size_t i = 0; i < n; i++)
                  if ((int)rec[i].probe == id && 2 * rec[i].n > len)
                    {
                      sum += (double)rec[i].value;
                      m++;
                    }
                DP_REQUIRE (m > periods / 4);
                mean[p] = sum / (double)m;
              }
            DP_CHECK_NEAR (mean[0], want[0], 0.03);
            DP_CHECK_NEAR (mean[1], want[1], 0.03);
            /* An echo is told from none by the two of them. */
            const double apart
                = fmax (fabs (want[0] - clean[0]), fabs (want[1] - clean[1]));
            DP_CHECK (!echo || apart > 0.06);
            if (g_emit)
              printf ("%s,%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",
                      echo ? "yes" : "none", held ? "held" : "tracking",
                      ways[way], mean[0], mean[1], mean[2], want[0], want[1],
                      apart);
            dp_dll_destroy (d);
            dp_tlm_destroy (t);
          }
    }
  free (x);
  free (y);
  free (rec);
  return 0;
}

static int
sample_snr (size_t decisions)
{
  enum
  {
    LOOKS = 20
  };
  static const double at[] = { 10.0, 1.0, 0.0 }; /* a period's SNR */
  uint8_t             code[LONG_SF];
  float _Complex x[LONG_TE], z[LONG_TE], y[8];
  dp_dsss_gold_1023 (code);
  if (g_emit)
    printf ("# sample_snr\n"
            "window,snr,read,by,without,decisions,said\n");
  for (size_t c = 0; c < sizeof at / sizeof *at; c++)
    for (int way = 0; way < 3; way++)
      {
        const double     snr = at[c] / LONG_TE;
        dp_dll_state_t  *d   = long_loop (code, way, 0.0, 0.0005);
        dp_awgn_state_t *g   = dp_awgn_create (99u, 1.0f); /* a power of 2 */
        DP_REQUIRE (d && g);
        DP_REQUIRE (dp_dll_configure_lock (d, 1e-3, LOOKS, 0.0) == DP_OK);
        dp_dsss_echo (x, LONG_TE, code, LONG_SF, (double)LONG_TE / LONG_SF,
                      (float)sqrt (2.0 * snr), 0.0f);
        double         sum = 0.0, plain = 0.0, last = 0.0;
        size_t         n = 0, changes = 0;
        const uint64_t was = dp_dll_get_lock_decisions (d);
        const size_t   end = decisions * LOOKS;
        for (size_t p = 0; p < end; p++)
          {
            DP_REQUIRE (dp_awgn_generate (g, LONG_TE, z, LONG_TE) == LONG_TE);
            for (size_t i = 0; i < LONG_TE; i++)
              z[i] += x[i];
            (void)dp_dll_steps (d, z, LONG_TE, y, 8);
            const double v = dp_dll_get_sample_snr (d);
            if (v == last)
              continue;
            last = v;
            changes++;
            if (4 * p < end) /* the reference fills */
              continue;
            const double r = dp_dll_get_lock_stat (d);
            sum += v;
            plain += r * r / (2.0 * LOOKS);
            n++;
          }
        DP_REQUIRE (n > decisions / 2);
        const uint64_t said = dp_dll_get_lock_decisions (d) - was;
        /* The samples of a look. */
        const double m    = way == 0   ? LONG_TE
                            : way == 1 ? LONG_TE / 4.0
                                       : (double)dp_dll_get_symbol_window (d)
                                             * LONG_TE / 4.0;
        const double sd   = sqrt ((1.0 + 2.0 * snr * m) / LOOKS) / m;
        const double by   = 4.0 * sd / sqrt ((double)n) + 0.04 * snr;
        const double v    = sum / (double)n;
        const double over = way == 2 && snr == 0.0 ? 0.2 / m : 0.0;
        /* The replica's cost is put back in both. */
        const double left = plain / (double)n / m * 160.0 / 147.0;
        DP_CHECK (v > snr - by && v < snr + over + by);
        DP_CHECK_MSG (left > snr + over + by,
                      "with the noise left in it would not pass");
        DP_CHECK (said == changes);
        if (g_emit)
          printf ("%s,%g,%.4f,%.4f,%.4f,%zu,%zu\n", ways[way], at[c],
                  v * LONG_TE, (by + over) * LONG_TE, left * LONG_TE, changes,
                  (size_t)said);
        dp_awgn_destroy (g);
        dp_dll_destroy (d);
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
  DP_CHECK (lock_interval (check ? 8000 : 80000) == 0);
  DP_CHECK (code_wraps (check ? 600 : 20000) == 0);
  DP_CHECK (beside (check ? 400 : 1000) == 0);
  DP_CHECK (sample_snr (check ? 100 : 2000) == 0);
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_dll_timing");
}
