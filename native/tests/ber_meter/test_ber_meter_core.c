/*
 * test_ber_meter_core.c — the alignment DECISION, which is the third of the
 * three primitives every receiver number here rests on.
 *
 * This file was a 24-line jm scaffold: create, reset, destroy. The object it
 * covers ships the whole alignment decision — `dp_ber_align_detect` and the
 * stateful `dp_ber_meter_align`/`score` around it — and `dp_ber_align_detect`
 * appeared in exactly ONE place tree-wide (`native/tests/dp_ber_test.h`),
 * asserted by nobody. The scaffold passing meant "it constructs".
 *
 * What makes this primitive worth testing rather than trusting is the failure
 * it exists to prevent. Scoring `min over (lag, rotation)` of the error count
 * is an optimisation over the answer: it finds a lucky alignment on garbage
 * (false PASS) and misses the true one on a healthy receiver (false FLOOR).
 * Both have shipped in this project. Detection replaces that with a gate — so
 * every claim below is about the gate's two directions: it must find a real
 * alignment, and it must REFUSE rather than return a plausible wrong one.
 *
 * Claims from the declaration in ber_meter/ber_meter_core.h:
 *
 *   1. detects a planted lag exactly, and recovers the ABSOLUTE rotation
 *      (which is what removes the min-over-rotation bias);
 *   2. `ok = 0` — not a plausible lag — when the marker is too short to
 *      identify one, since the processing gain is sqrt(2*K*L);
 *   3. repeats are combined NON-COHERENTLY, so a marker too short alone
 *      becomes detectable when it recurs;
 *   4. `saturated` when the peak lands on an edge of the lag search;
 *   5. a stream unrelated to the truth is refused outright;
 *   6. the noise floor is estimated from the off-peak lags (a CFAR
 *      reference), so nothing needs to know the Es/N0 — detection holds
 *      across a range of them;
 *   7. marker symbols are excluded from scoring and land in `skipped`, so
 *      the symbols that fixed the alignment cannot also flatter the rate;
 *   8. the false-alarm rate on unrelated truth holds the stated Pfa at
 *      m = 2 as at m = 4 -- measured as a RATE, since one refusal at 1e-6
 *      (claim 5) cannot see a threshold that is a thousand times too low.
 *      At m = 2 the null is rank-one (doppler#2496), and BPSK still finds a
 *      planted alignment at low Es/N0 under the higher threshold.
 *      It is the rate asked for at every window, the floor being estimated
 *      from the lags the window leaves (doppler#3568);
 *   9. a refusal says why, one name for each check that refused, and none
 *      for an alignment that held;
 *  10. marker_place() moves a marker off data that cannot fix an alignment,
 *      leaves one that can, and answers -1 where nothing further on can;
 *  11. measure() scores past its marker at the lag it detected, or refuses
 *      and stays refused; each verdict is given for its own fault, and none
 *      for an ideal stream; the blob carries all it accumulates.
 */
#include "doppler/ber_meter/ber_meter_core.h"

#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Randomness from dp_rng_test.h — the test layer's one generator and one
   Box-Muller (`make tests-ssot` enforces it). What makes the checks below
   independent of the code under test is the PLANTED lag and rotation, not the
   source of the draws. */
static uint32_t st = 0xD1B54A32u;

#define NSYM 8000
#define M 4

static uint8_t truth[NSYM];
static float _Complex rx[NSYM];

/* QPSK stream carrying `truth`, shifted by `lag` (rx[i] <-> truth[i + lag]),
   rotated by `phase`, at the given per-component noise sigma. */
static void
build (int lag, double phase, double sigma)
{
  for (size_t i = 0; i < NSYM; i++)
    {
      long t = (long)i + lag;
      int  q = (t >= 0 && t < (long)NSYM) ? truth[t] : (int)(dp_uni (&st) * M);
      double ph = 2.0 * M_PI * q / M + M_PI / M + phase;
      float _Complex n
          = (sigma > 0.0) ? (float _Complex) (sigma * dp_cgauss (&st)) : 0.0f;
      rx[i] = (float _Complex) (cos (ph) + sin (ph) * I) + n;
    }
}

/* Claim 8's stream: m-PSK carrying `sent`, rotated by `phase`, at the given
   per-component noise sigma, into `out` (n symbols, no lag). */
#define FA_NSYM 1600
static void
build_m (int m, const uint8_t *sent, double phase, double sigma,
         float _Complex *out)
{
  for (size_t i = 0; i < FA_NSYM; i++)
    {
      double ph = 2.0 * M_PI * sent[i] / m + phase;
      out[i]    = (float _Complex) (cos (ph) + sin (ph) * I)
                  + (float _Complex) (sigma * dp_cgauss (&st));
    }
}

/* Claim 8: of `trials` alignments against truth unrelated to the stream,
   how many does the gate accept, at whole-search Pfa `pfa` over +-`span`
   lags? The marker is `n_marker` symbols at `t0`, repeating every `period`
   (0: once); the occurrences the gate combined, K, come back in `*k`, so a
   caller can assert which null it exercised. */
static int
false_alarms (int m, int trials, double pfa, int span, size_t t0,
              size_t n_marker, size_t period, size_t *k)
{
  static uint8_t sent[FA_NSYM], other[FA_NSYM];
  static float _Complex y[FA_NSYM];
  int n = 0;
  *k    = 0;
  for (int t = 0; t < trials; t++)
    {
      for (size_t i = 0; i < FA_NSYM; i++)
        {
          sent[i]  = (uint8_t)(dp_uni (&st) * m);
          other[i] = (uint8_t)(dp_uni (&st) * m);
        }
      /* Little noise: the data term dominates, which at m = 2 is the
         rank-one null in its purest form, the case #2496 measured. */
      build_m (m, sent, 0.9, 0.05, y);
      dp_ber_align_t a = dp_ber_align_detect (y, FA_NSYM, other, FA_NSYM, m,
                                              t0, n_marker, period, span, pfa);
      n += a.ok;
      *k = a.occurrences;
    }
  return n;
}

/* An ideal BPSK stream of `t` at Es/N0 `es` dB, `lag` symbols late, turning
   by `spin` rad a symbol. */
static void
bpsk (const uint8_t *t, int lag, double es, double spin, float _Complex *y)
{
  const double sigma = pow (10.0, -es / 20.0); /* both rails */
  for (size_t i = 0; i < NSYM; i++)
    {
      const long   k = (long)i + lag;
      const double a = (k >= 0 && k < NSYM ? t[k] : 0) ? -1.0 : 1.0;
      y[i] = (float _Complex) (
                 a * (cos (spin * (double)i) + sin (spin * (double)i) * I))
             + (float _Complex) (sigma * dp_cgauss (&st));
    }
}

int
main (void)
{
  for (size_t i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)(dp_uni (&st) * M);

  dp_ber_meter_state_t *obj = dp_ber_meter_create (M, 200, 0.99);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;
  DP_REQUIRE_MSG (dp_ber_meter_set_truth (obj, truth, NSYM) == 0, "set_truth");

  /* ── 0. #2651: no alignment, no score. Before any align() -- and after a
     failed one -- score() used to run at the zeroed lag 0 / phase 0 and
     count a misaligned stream's symbols as errors. ───────────────────── */
  {
    build (37, 0.9, 0.0); /* lag 0 would be wrong on every symbol */
    DP_CHECK (dp_ber_meter_score (obj, rx, NSYM, 0, NSYM) == 0);
    DP_CHECK (dp_ber_meter_get_symbols (obj) == 0
              && dp_ber_meter_get_errors (obj) == 0);
    static float _Complex dead[NSYM]; /* nothing to detect: align fails */
    DP_CHECK (dp_ber_meter_align (obj, dead, NSYM, 1000, 256, 0, 200, 0.0)
              == 0);
    DP_CHECK (dp_ber_meter_score (obj, rx, NSYM, 0, NSYM) == 0);
    DP_CHECK (dp_ber_meter_get_symbols (obj) == 0
              && dp_ber_meter_get_errors (obj) == 0);
  }

  /* ── 1. a planted lag and rotation come back exactly ──────────────────── */
  {
    const int    lags[4] = { 0, 7, -13, 61 };
    const double phase   = 0.9; /* absolute, not a multiple of 2pi/M */
    for (int k = 0; k < 4; k++)
      {
        build (lags[k], phase, 0.15);
        dp_ber_align_t a = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000,
                                                256, 0, 200, 0.0);
        char           msg[160];
        snprintf (msg, sizeof msg,
                  "planted lag %d: got %d, ok=%d, margin %.1f dB", lags[k],
                  a.lag, a.ok, a.margin_db);
        DP_REQUIRE_MSG (a.ok, msg);
        DP_REQUIRE_MSG (a.lag == lags[k], msg);
        DP_REQUIRE_MSG (a.margin_db > 3.0, msg);
        DP_REQUIRE_MSG (!a.saturated, msg);
        /* The phase is ABSOLUTE: modulo 2pi/M would leave the M-fold
           ambiguity the marker exists to resolve. */
        double dphi = fmod (a.phase - phase + 3.0 * M_PI, 2.0 * M_PI) - M_PI;
        snprintf (msg, sizeof msg, "planted phase %.3f: got %.3f (err %.3f)",
                  phase, a.phase, dphi);
        DP_REQUIRE_MSG (fabs (dphi) < 0.10, msg);
      }
  }

  /* ── 6. the gate needs no Es/N0: it holds across a range of them ─────── */
  {
    const double sigmas[4] = { 0.05, 0.2, 0.4, 0.6 };
    for (int k = 0; k < 4; k++)
      {
        build (5, 0.0, sigmas[k]);
        dp_ber_align_t a = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000,
                                                256, 0, 200, 0.0);
        char           msg[128];
        snprintf (msg, sizeof msg, "sigma %.2f: ok=%d lag=%d margin %.1f",
                  sigmas[k], a.ok, a.lag, a.margin_db);
        DP_REQUIRE_MSG (a.ok && a.lag == 5, msg);
      }
  }

  /* ── 2. too short to identify one -> ok = 0, NOT a plausible lag ─────── */
  {
    build (5, 0.0, 0.55);
    dp_ber_align_t a
        = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000, 4, 0, 200, 0.0);
    char msg[128];
    snprintf (msg, sizeof msg, "4-symbol marker: ok=%d lag=%d margin %.1f",
              a.ok, a.lag, a.margin_db);
    DP_REQUIRE_MSG (!a.ok, msg);
  }

  /* ── 3. repeats combine non-coherently and buy that gain back ────────── */
  {
    /* The same short marker, recurring: 32 symbols alone cannot clear the
       gate at this noise, and the identical marker repeated every 256 can.
       That difference IS the non-coherent combining claim. */
    build (5, 0.0, 0.5);
    dp_ber_align_t once = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000,
                                               32, 0, 200, 0.0);
    dp_ber_align_t many = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000,
                                               32, 256, 200, 0.0);
    char           msg[192];
    snprintf (msg, sizeof msg,
              "32 syms alone: ok=%d margin %.1f (%zu occ); repeated: ok=%d "
              "margin %.1f (%zu occ)",
              once.ok, once.margin_db, once.occurrences, many.ok,
              many.margin_db, many.occurrences);
    DP_REQUIRE_MSG (many.occurrences > once.occurrences, msg);
    DP_REQUIRE_MSG (many.margin_db > once.margin_db, msg);
  }

  /* ── 4. a peak on the edge of the search is SATURATED, not a result ──── */
  {
    build (40, 0.0, 0.15);
    dp_ber_align_t a
        = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000, 256, 0, 8, 0.0);
    char msg[128];
    snprintf (msg, sizeof msg, "lag 40 in a +-8 search: ok=%d sat=%d lag=%d",
              a.ok, a.saturated, a.lag);
    DP_REQUIRE_MSG (!a.ok, msg);
  }

  /* ── 5. an unrelated stream is refused ───────────────────────────────── */
  {
    static uint8_t other[NSYM];
    for (size_t i = 0; i < NSYM; i++)
      other[i] = (uint8_t)(dp_uni (&st) * M);
    build (0, 0.0, 0.15); /* carries `truth` */
    dp_ber_align_t a = dp_ber_align_detect (rx, NSYM, other, NSYM, M, 1000,
                                            256, 0, 200, 0.0);
    char           msg[128];
    snprintf (msg, sizeof msg, "unrelated truth: ok=%d lag=%d margin %.1f",
              a.ok, a.lag, a.margin_db);
    DP_REQUIRE_MSG (!a.ok, msg);
  }

  /* ── 7. the marker's own symbols are excluded from the score ─────────── */
  {
    build (0, 0.0, 0.10);
    int ok = dp_ber_meter_align (obj, rx, NSYM, 1000, 256, 0, 200, 0.0);
    DP_REQUIRE_MSG (ok, "meter align on a clean stream");
    size_t scored  = dp_ber_meter_score (obj, rx, NSYM, 0, NSYM);
    size_t skipped = dp_ber_meter_get_skipped (obj);
    char   msg[160];
    snprintf (msg, sizeof msg, "scored %zu of %d, skipped %zu", scored, NSYM,
              skipped);
    DP_REQUIRE_MSG (skipped >= 256, msg);
    DP_REQUIRE_MSG (scored == NSYM - skipped, msg);
    /* And the alignment being right, a clean stream scores no errors. */
    snprintf (msg, sizeof msg, "clean stream scored %zu errors",
              dp_ber_meter_get_errors (obj));
    DP_REQUIRE_MSG (dp_ber_meter_get_errors (obj) == 0, msg);
  }

  /* ── 8. the false-alarm RATE is the one asked for, at any window ──────
     Two defects are held out. The circular law at m = 2 accepted about
     0.9% at any Pfa from 1e-2 to 1e-4 (#2496). And a threshold that takes
     the floor as known, when it is a mean over the other lags, gave 14
     times the 1e-3 asked at +-7 lags and 9 times at +-16 (#3568).

     The rate is held from both sides: a 4-sigma Wilson interval of it must
     reach down to the rate asked, and up to half of it. Half, because an
     alignment must also clear the 3 dB runner-up and not sit on the edge
     of the search, which refuse up to a quarter of the false peaks.

     Each case asserts the K it ran: a blind marker (K = 1), and periodic
     ones with K = 2 and 3. The geometry fixes K: 1500 symbols of room past
     the +-100 lag search, a 64-symbol marker from 200, every 1000 or 600
     symbols. */
  {
    const struct
    {
      int    m, trials, span;
      double pfa;
      size_t t0, n_marker, period, k;
    } cases[] = {
      { 2, 6000, 7, 1e-2, 1000, 256, 0, 1 },    /* BPSK, 8 floor lags    */
      { 4, 6000, 7, 1e-2, 1000, 256, 0, 1 },    /* QPSK, 8 floor lags    */
      { 2, 6000, 16, 1e-2, 1000, 256, 0, 1 },   /* BPSK, narrow          */
      { 4, 6000, 16, 1e-2, 1000, 256, 0, 1 },   /* QPSK, narrow          */
      { 2, 3000, 100, 1e-2, 1000, 64, 0, 1 },   /* BPSK, wide            */
      { 4, 3000, 100, 1e-2, 1000, 64, 0, 1 },   /* QPSK, wide: circular  */
      { 2, 3000, 100, 1e-2, 200, 64, 1000, 2 }, /* BPSK, periodic, K 2  */
      { 2, 3000, 100, 1e-2, 200, 64, 600, 3 },  /* BPSK, periodic, K 3  */
    };
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++)
      {
        size_t k = 0;
        double lo, hi;
        int    n = false_alarms (cases[c].m, cases[c].trials, cases[c].pfa,
                                 cases[c].span, cases[c].t0, cases[c].n_marker,
                                 cases[c].period, &k);
        dp_wilson_z (n, cases[c].trials, 4.0, &lo, &hi);
        char msg[192];
        snprintf (msg, sizeof msg,
                  "m=%d K=%zu +-%d lags: %d false alignments in %d, a rate "
                  "of %.1e to %.1e for the %.0e asked",
                  cases[c].m, k, cases[c].span, n, cases[c].trials, lo, hi,
                  cases[c].pfa);
        DP_CHECK_MSG (k == cases[c].k, msg);
        DP_CHECK_MSG (lo <= cases[c].pfa && hi >= 0.5 * cases[c].pfa, msg);
      }
    /* And the higher m = 2 threshold still finds a planted alignment at a
       per-symbol Es/N0 of 1.4 dB, with margin. */
    static uint8_t sent[FA_NSYM];
    static float _Complex y[FA_NSYM];
    for (size_t i = 0; i < FA_NSYM; i++)
      sent[i] = (uint8_t)(dp_uni (&st) * 2);
    build_m (2, sent, 0.9, 0.6, y);
    dp_ber_align_t a = dp_ber_align_detect (y, FA_NSYM, sent, FA_NSYM, 2, 1000,
                                            256, 0, 200, 0.0);
    char           msg[128];
    snprintf (msg, sizeof msg, "BPSK at 1.4 dB: ok=%d lag=%d margin %.1f dB",
              a.ok, a.lag, a.margin_db);
    DP_REQUIRE_MSG (a.ok && a.lag == 0 && a.margin_db > 3.0, msg);
  }

  /* ── 9. a refusal names the check that refused. Each case trips one and
     clears the others, so a name given for the wrong reason is seen; the
     first case is not refused at all. ─────────────────────────────────── */
  {
    static uint8_t rep[NSYM];
    static float _Complex y[NSYM];
    /* A marker that comes back whole 40 symbols later: two equal peaks. */
    for (size_t i = 0; i < NSYM; i++)
      rep[i]
          = i >= 1000 && i < 1296 ? truth[1000 + (i - 1000) % 40] : truth[i];
    for (size_t i = 0; i < NSYM; i++)
      y[i] = cexpf (I * (float)(2.0 * M_PI * rep[i] / M + M_PI / M));
    dp_ber_meter_state_t *w = dp_ber_meter_create (M, 200, 0.99);
    DP_REQUIRE (w != NULL);
    DP_CHECK (w->last.refusal == DP_BER_REFUSAL_UNTRIED);
    dp_ber_meter_destroy (w);

    build (5, 0.0, 0.1);
    static uint8_t other[NSYM];
    for (size_t i = 0; i < NSYM; i++)
      other[i] = (uint8_t)(dp_uni (&st) * M);
    const struct
    {
      const float _Complex *x;
      const uint8_t        *t;
      size_t                n_marker;
      int                   span, want;
    } c[] = {
      { rx, truth, 256, 200, DP_BER_REFUSAL_NONE },
      { rx, truth, 4, 200, DP_BER_REFUSAL_TOO_SHORT }, /* marker */
      { rx, truth, 256, 5, DP_BER_REFUSAL_TOO_SHORT }, /* lags   */
      { rx, other, 256, 200, DP_BER_REFUSAL_NOT_DETECTED },
      { rx, truth, 256, 5 + 3, DP_BER_REFUSAL_NONE },
      { y, rep, 256, 200, DP_BER_REFUSAL_AMBIGUOUS },
    };
    /* Where nothing is detected the peak lies anywhere, the edge included.
       That is no reason to tell a user to search wider. */
    int on_edge = 0;
    for (size_t t0 = 300; t0 < 7000; t0 += 20)
      {
        dp_ber_align_t a = dp_ber_align_detect (rx, NSYM, other, NSYM, M, t0,
                                                256, 0, 10, 0.0);
        on_edge += a.saturated;
        DP_CHECK (a.refusal == DP_BER_REFUSAL_NOT_DETECTED);
      }
    DP_REQUIRE (on_edge > 0);
    for (size_t k = 0; k < sizeof c / sizeof c[0]; k++)
      {
        dp_ber_align_t a
            = dp_ber_align_detect (c[k].x, NSYM, c[k].t, NSYM, M, 1000,
                                   c[k].n_marker, 0, c[k].span, 0.0);
        char msg[160];
        snprintf (msg, sizeof msg, "case %zu: refusal %d (%s), wanted %d", k,
                  a.refusal, dp_ber_align_why (a.refusal), c[k].want);
        DP_CHECK_MSG (a.refusal == c[k].want, msg);
        DP_CHECK_MSG (a.ok == (c[k].want == DP_BER_REFUSAL_NONE), msg);
      }
    /* The peak on the last lag searched: +-8 around a true lag of 8. */
    build (8, 0.0, 0.1);
    dp_ber_align_t e
        = dp_ber_align_detect (rx, NSYM, truth, NSYM, M, 1000, 256, 0, 8, 0.0);
    DP_CHECK (e.refusal == DP_BER_REFUSAL_AT_EDGE && !e.ok);
    /* No two sentences alike. */
    for (int i = DP_BER_REFUSAL_UNTRIED; i <= DP_BER_REFUSAL_NO_MARKER; i++)
      for (int j = 0; j < i; j++)
        DP_CHECK (strcmp (dp_ber_align_why (i), dp_ber_align_why (j)) != 0);
  }

  /* ── 10. where a marker can go. The first 1000 symbols are all alike. The
     placement itself, noise and all, is pinned in test_dp_ber.c. ───────── */
  {
    static uint8_t idle[NSYM];
    static float _Complex y[NSYM];
    for (size_t i = 0; i < NSYM; i++)
      {
        idle[i] = i < 1000 ? 1 : truth[i];
        y[i]    = cexpf (I * (float)(2.0 * M_PI * idle[i] / M + M_PI / M))
                  + (float _Complex) (0.1 * dp_cgauss (&st));
      }
    dp_ber_meter_state_t *w = dp_ber_meter_create (M, 200, 0.99);
    DP_REQUIRE (w != NULL);
    /* No truth yet, so nowhere. */
    DP_CHECK (dp_ber_meter_marker_place (w, y, NSYM, 0, 0, 0, 0.0) == -1);
    DP_REQUIRE (dp_ber_meter_set_truth (w, idle, NSYM) == 0);
    DP_CHECK (!dp_ber_meter_align (w, y, NSYM, 0, 0, 0, 0, 0.0));
    const int64_t at = dp_ber_meter_marker_place (w, y, NSYM, 0, 0, 0, 0.0);
    DP_REQUIRE (at > 0);
    DP_CHECK (dp_ber_meter_align (w, y, NSYM, (size_t)at, 0, 0, 0, 0.0));
    DP_CHECK (w->last.lag == 0);
    /* One that can already is left where it is. */
    DP_CHECK (dp_ber_meter_marker_place (w, y, NSYM, 3000, 0, 0, 0.0) == 3000);
    /* Nothing past the end, and nothing on a truth that is all alike. */
    DP_CHECK (dp_ber_meter_marker_place (w, y, NSYM, NSYM - 10, 0, 0, 0.0)
              == -1);
    memset (idle, 1, sizeof idle);
    DP_REQUIRE (dp_ber_meter_set_truth (w, idle, NSYM) == 0);
    DP_CHECK (dp_ber_meter_marker_place (w, y, NSYM, 0, 0, 0, 0.0) == -1);
    dp_ber_meter_destroy (w);
  }

  /* ── 11. measure() and its verdicts. ──────────────────────────────────── */
  {
    static uint8_t t[NSYM], other[NSYM];
    static float _Complex y[NSYM];
    for (size_t i = 0; i < NSYM; i++)
      {
        t[i]     = (uint8_t)(dp_uni (&st) * 2);
        other[i] = (uint8_t)(dp_uni (&st) * 2);
      }
    dp_ber_meter_state_t *w = dp_ber_meter_create (2, 40, 0.99);
    DP_REQUIRE (w != NULL);
    DP_CHECK (w->verdict == DP_BER_VERDICT_UNMEASURED);
    DP_CHECK (dp_ber_meter_report (w, 4.0).verdict
              == DP_BER_VERDICT_NO_SYMBOLS);
    DP_REQUIRE (dp_ber_meter_set_truth (w, t, NSYM) == 0);

    /* An ideal receiver at 4 dB, 7 symbols late: the score starts after a
       256-symbol marker that starts a 200-lag span in. */
    bpsk (t, 7, 4.0, 0.0, y);
    dp_ber_meter_report_t r
        = dp_ber_meter_measure (w, y, NSYM, 4.0, 0, 0, 0, 0.0);
    DP_CHECK_MSG (r.ok, dp_ber_verdict_why (r.verdict));
    DP_CHECK (w->last.lag == 7 && r.measured == 1 && r.refused == 0);
    DP_CHECK (r.lo == 456 - 7 && r.hi == NSYM - 7 && r.least == 457);
    DP_CHECK (r.ser_lo < r.theory_ser && r.theory_ser < r.ser_hi);
    DP_CHECK (r.loss_lo < 0.0 && 0.0 < r.loss_hi);
    /* The same with no Es/N0: the same rate, and nothing about theory. */
    dp_ber_meter_reset (w);
    dp_ber_meter_report_t q
        = dp_ber_meter_measure (w, y, NSYM, DP_BER_ESN0_NONE, 0, 0, 0, 0.0);
    DP_CHECK (q.ok && q.ser == r.ser && q.symbols == r.symbols);
    DP_CHECK (isnan (q.theory_ser) && isnan (q.theory_ber) && isnan (q.loss_db)
              && isnan (q.loss_lo) && isnan (q.loss_hi));

    /* Another stream: refused, no symbol scored, and a good burst after it
       does not take that back. reset() does. */
    bpsk (other, 0, 4.0, 0.0, y);
    q = dp_ber_meter_measure (w, y, NSYM, 4.0, 0, 0, 0, 0.0);
    DP_CHECK (q.verdict == DP_BER_VERDICT_REFUSED && !q.ok);
    DP_CHECK (w->last.refusal == DP_BER_REFUSAL_NOT_DETECTED
              || w->last.refusal == DP_BER_REFUSAL_NO_MARKER);
    DP_CHECK (q.symbols == r.symbols && q.measured == 1 && q.refused == 1);
    bpsk (t, 7, 4.0, 0.0, y);
    q = dp_ber_meter_measure (w, y, NSYM, 4.0, 0, 0, 0, 0.0);
    DP_CHECK (w->last.ok && q.measured == 2 && q.refused == 1);
    DP_CHECK (w->last.lag == 7);
    DP_CHECK (q.verdict == DP_BER_VERDICT_REFUSED);

    /* The blob carries it all: a fresh meter gives the same report. */
    {
      static uint8_t blob[512];
      DP_REQUIRE (dp_ber_meter_state_bytes (w) <= sizeof blob);
      dp_ber_meter_get_state (w, blob);
      dp_ber_meter_state_t *z = dp_ber_meter_create (2, 40, 0.99);
      DP_REQUIRE (z != NULL && dp_ber_meter_set_state (z, blob) == DP_OK);
      const dp_ber_meter_report_t v = dp_ber_meter_report (z, 4.0);
      DP_CHECK (v.errors == q.errors && v.symbols == q.symbols
                && v.bit_errors == q.bit_errors && v.bits == q.bits);
      DP_CHECK (v.evm_db == q.evm_db && v.snr_db == q.snr_db);
      DP_CHECK (v.measured == 2 && v.refused == 1 && v.verdict == q.verdict);
      DP_CHECK (v.lo == q.lo && v.hi == q.hi && v.least == q.least);
      /* With the truth back, it scores on the alignment it was given: the
         same counts as the meter saved, and no align() of its own. */
      const size_t had = z->symbols;
#define REFUSES_TRUTH(z)                                                      \
  DP_CHECK (dp_ber_meter_score (z, y, NSYM, 0, NSYM) == 0                     \
            && z->symbols == had && !dp_ber_meter_get_align_ok (z)            \
            && dp_ber_meter_get_align_refusal (z)                             \
                   == DP_BER_REFUSAL_WRONG_TRUTH)
      /* No truth yet; one symbol short; one symbol other. None is scored. */
      REFUSES_TRUTH (z);
      DP_REQUIRE (dp_ber_meter_set_truth (z, t, NSYM - 1) == DP_OK);
      REFUSES_TRUTH (z);
      t[NSYM - 1] ^= 1u;
      DP_REQUIRE (dp_ber_meter_set_truth (z, t, NSYM) == DP_OK);
      REFUSES_TRUTH (z);
      t[NSYM - 1] ^= 1u;
#undef REFUSES_TRUTH
      DP_REQUIRE (dp_ber_meter_set_truth (z, t, NSYM) == DP_OK);
      DP_CHECK (dp_ber_meter_get_align_ok (z)
                && dp_ber_meter_get_align_refusal (z) == DP_BER_REFUSAL_NONE);
      const size_t took = dp_ber_meter_score (w, y, NSYM, 0, NSYM);
      DP_CHECK (took > 0 && dp_ber_meter_score (z, y, NSYM, 0, NSYM) == took);
      DP_CHECK (z->errors == w->errors && z->symbols == w->symbols
                && z->skipped == w->skipped);
      /* A verdict there is no name for is refused, and nothing moves. */
      const size_t last = dp_ber_meter_state_bytes (w) - sizeof (uint64_t);
      blob[last] ^= 0x40u;
      DP_CHECK (dp_ber_meter_set_state (z, blob) == DP_ERR_INVALID
                && z->errors == w->errors);
      blob[last] ^= 0x40u;
      /* Nor are contents no scoring can leave. Each is one field of a blob
         that is taken as it stands, before and after. */
      {
        const double nophase = NAN;
        uint64_t     nan_bits;
        memcpy (&nan_bits, &nophase, sizeof nan_bits);
        const struct
        {
          size_t   field; /* which, counted in eight bytes */
          uint64_t v;
        } bad[] = {
          { 0, w->symbols + 1 }, /* errors past the symbols */
          { 1, w->symbols + 1 }, /* symbols that had no bits */
          { 2, w->bits + 1 },    /* bit errors past the bits */
          { 3, 2 * w->bits },    /* the bits of a QPSK meter */
          { 11, nan_bits },      /* a phase that is none */
        };
        DP_REQUIRE (w->armed);
        dp_ber_meter_get_state (w, blob);
        for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++)
          {
            uint8_t *at = blob + sizeof (dp_state_hdr_t) + 8 * bad[k].field;
            uint64_t was;
            char     msg[64];
            snprintf (msg, sizeof msg, "field %zu was taken", bad[k].field);
            DP_REQUIRE (dp_ber_meter_set_state (z, blob) == DP_OK);
            memcpy (&was, at, sizeof was);
            memcpy (at, &bad[k].v, sizeof was);
            DP_CHECK_MSG (dp_ber_meter_set_state (z, blob) == DP_ERR_INVALID
                              && z->errors == w->errors
                              && z->symbols == w->symbols && z->bits == w->bits
                              && z->last.phase == w->last.phase,
                          msg);
            memcpy (at, &was, sizeof was);
          }
      }
      /* With no truth, neither align() nor measure() guesses at one. */
      dp_ber_meter_state_t *n = dp_ber_meter_create (2, 40, 0.99);
      DP_REQUIRE (n != NULL);
      DP_CHECK (!dp_ber_meter_align (n, y, NSYM, 0, 0, 0, 0, 0.0)
                && dp_ber_meter_get_align_refusal (n)
                       == DP_BER_REFUSAL_WRONG_TRUTH);
      const dp_ber_meter_report_t u
          = dp_ber_meter_measure (n, y, NSYM, 4.0, 0, 0, 0, 0.0);
      DP_CHECK (u.verdict == DP_BER_VERDICT_REFUSED && u.symbols == 0
                && dp_ber_meter_get_align_refusal (n)
                       == DP_BER_REFUSAL_WRONG_TRUTH);
      dp_ber_meter_destroy (n);
      blob[0] ^= 0xFFu;
      DP_CHECK (dp_ber_meter_set_state (z, blob) == DP_ERR_INVALID);
      dp_ber_meter_destroy (z);
    }

    /* Too short for a marker and one symbol, and just long enough. */
    dp_ber_meter_reset (w);
    bpsk (t, 0, 20.0, 0.0, y);
    q = dp_ber_meter_measure (w, y, 456, 20.0, 0, 0, 0, 0.0);
    DP_CHECK (q.refused == 1 && q.symbols == 0 && q.least == 457
              && w->last.refusal == DP_BER_REFUSAL_TOO_SHORT);
    dp_ber_meter_reset (w);
    q = dp_ber_meter_measure (w, y, 457, 20.0, 0, 0, 0, 0.0);
    DP_CHECK (q.refused == 0 && q.symbols == 1);
    DP_CHECK (isnan (q.evm_db)); /* too few to read one */

    /* The pull-in is the caller's to leave out. */
    for (size_t i = 0; i < 1500; i++)
      y[i] = -y[i];
    dp_ber_meter_reset (w);
    q = dp_ber_meter_measure (w, y, NSYM, 20.0, 1500, 0, 0, 0.0);
    DP_CHECK (q.errors == 0 && q.start == 1500 && q.lo == 1956);
    dp_ber_meter_reset (w);
    q = dp_ber_meter_measure (w, y, NSYM, 20.0, 0, 0, 0, 0.0);
    DP_CHECK (q.errors > 1000);

    /* A receiver that runs on after the signal ends, or that started before
       it: the noise out there is in no reading. The first 3,000 symbols are
       known here, and the reports with and without the rest are the same. */
    {
      enum
      {
        KNOWN = 3000
      };
      DP_REQUIRE (NSYM >= 2 * KNOWN);
      DP_REQUIRE (dp_ber_meter_set_truth (w, t, KNOWN) == 0);
      bpsk (t, 0, 6.0, 0.0, y);
      for (size_t i = KNOWN; i < NSYM; i++)
        y[i] = (float _Complex) (0.5 * dp_cgauss (&st));
      dp_ber_meter_reset (w);
      const dp_ber_meter_report_t cut
          = dp_ber_meter_measure (w, y, KNOWN, 6.0, 0, 0, 0, 0.0);
      dp_ber_meter_reset (w);
      q = dp_ber_meter_measure (w, y, NSYM, 6.0, 0, 0, 0, 0.0);
      DP_CHECK (cut.verdict == DP_BER_VERDICT_FEW_ERRORS
                || cut.verdict == DP_BER_VERDICT_OK);
      DP_CHECK_MSG (q.verdict == cut.verdict, dp_ber_verdict_why (q.verdict));
      DP_CHECK (q.errors == cut.errors && q.symbols == cut.symbols);
      DP_CHECK (q.evm_db == cut.evm_db && q.snr_db == cut.snr_db);
      DP_CHECK (q.hi == KNOWN && cut.hi == KNOWN && q.lo == cut.lo);

      /* 100 symbols of noise first: the signal starts at 100, so lag -100. */
      static float _Complex late[NSYM];
      for (size_t i = 0; i < 100; i++)
        late[i] = (float _Complex) (3.0 * dp_cgauss (&st));
      memcpy (late + 100, y, KNOWN * sizeof *y);
      DP_REQUIRE (
          dp_ber_meter_align (w, late, KNOWN + 100, 1000, 256, 0, 200, 0.0));
      DP_REQUIRE (w->last.lag == -100);
      dp_ber_meter_reset (w);
      DP_REQUIRE (
          dp_ber_meter_align (w, late, KNOWN + 100, 1000, 256, 0, 200, 0.0));
      dp_ber_meter_score (w, late, KNOWN + 100, 0, SIZE_MAX);
      const dp_ber_meter_report_t a = dp_ber_meter_report (w, 6.0);
      DP_CHECK (a.lo == 100 && a.hi == KNOWN + 100);
      DP_CHECK (a.evm_db == dp_ber_evm_db (y, KNOWN, 0, KNOWN, 2));
    }

    /* A truth with nothing to hold on to. */
    memset (other, 1, sizeof other);
    DP_REQUIRE (dp_ber_meter_set_truth (w, other, NSYM) == 0);
    dp_ber_meter_measure (w, y, NSYM, 20.0, 0, 0, 0, 0.0);
    DP_CHECK (w->last.refusal == DP_BER_REFUSAL_NO_MARKER);
    DP_REQUIRE (dp_ber_meter_set_truth (w, t, NSYM) == 0);

    /* One fault each. Stated is what the caller claims, es what is there. */
    const struct
    {
      double es, stated, spin;
      int    want;
    } f[] = {
      { 4.0, 4.0, 0.0, DP_BER_VERDICT_OK },
      { 10.0, 4.0, 0.0, DP_BER_VERDICT_EVM_TOO_GOOD },
      { 5.7, 4.0, 0.0, DP_BER_VERDICT_BEATS_THEORY },
      { 4.0, 8.0, 0.0, DP_BER_VERDICT_SNR_OFF },
      { 4.0, NAN, 0.004, DP_BER_VERDICT_SCATTERED },
      { 4.0, 4.0, 0.004, DP_BER_VERDICT_SCATTERED },
      { 12.0, 12.0, 0.0, DP_BER_VERDICT_FEW_ERRORS },
      { 300.0, NAN, 0.0, DP_BER_VERDICT_FEW_ERRORS }, /* no noise */
    };
    for (size_t k = 0; k < sizeof f / sizeof f[0]; k++)
      {
        dp_ber_meter_reset (w);
        bpsk (t, 0, f[k].es, f[k].spin, y);
        q = dp_ber_meter_measure (w, y, NSYM, f[k].stated, 0, 0, 0, 0.0);
        char msg[200];
        snprintf (msg, sizeof msg,
                  "case %zu: verdict %d (%s), wanted %d; EVM %.2f, blind "
                  "%.2f, %zu errors",
                  k, q.verdict, dp_ber_verdict_why (q.verdict), f[k].want,
                  q.evm_db, q.snr_db, q.errors);
        DP_CHECK_MSG (q.verdict == f[k].want, msg);
        DP_CHECK (q.ok == (q.verdict == DP_BER_VERDICT_OK));
        DP_CHECK (w->verdict == q.verdict);
      }
    /* 45 dB with a hundredth of a turn of phase wobble: a good stream. Its EVM
       is 10 dB over what 45 dB allows, and only the stop at 30 dB says that
       such a remainder is no fault. */
    dp_ber_meter_reset (w);
    bpsk (t, 0, 45.0, 0.0, y);
    for (size_t i = 0; i < NSYM; i++)
      y[i] *= cexpf (I * 0.03f * sinf (0.05f * (float)i));
    q = dp_ber_meter_measure (w, y, NSYM, DP_BER_ESN0_NONE, 0, 0, 0, 0.0);
    DP_CHECK (q.snr_db > 40.0
              && q.evm_db > dp_ber_evm_ideal_db (q.snr_db) + 5.0);
    DP_CHECK (q.verdict == DP_BER_VERDICT_FEW_ERRORS);
    /* A carrier lost for good after the marker: every phase alike likely. */
    dp_ber_meter_reset (w);
    bpsk (t, 0, 10.0, 0.0, y);
    for (size_t i = 456; i < NSYM; i++)
      y[i] *= cexpf (I * (float)(2.0 * M_PI * dp_uni (&st)));
    q = dp_ber_meter_measure (w, y, NSYM, DP_BER_ESN0_NONE, 0, 0, 0, 0.0);
    DP_CHECK (w->last.ok && q.verdict == DP_BER_VERDICT_SCATTERED);
    /* The limits' own origin: 544 scored symbols of an ideal stream, 60
       times at the Es/N0 where each limit is nearest, and none is called
       wrong. The EVM's nearest is QPSK at 4 dB (dp_ber_evm_db() alone there:
       at m = 4 the meter's truth is a second one). */
    int wrong = 0;
    for (int k = 0; k < 60; k++)
      {
        dp_ber_meter_reset (w);
        bpsk (t, 0, 4.0, 0.0, y);
        q = dp_ber_meter_measure (w, y, 1000, 4.0, 0, 0, 0, 0.0);
        DP_CHECK (q.symbols == 544);
        wrong += q.verdict != DP_BER_VERDICT_OK
                 && q.verdict != DP_BER_VERDICT_FEW_ERRORS;
        for (size_t i = 0; i < NSYM; i++)
          truth[i] = (uint8_t)(dp_uni (&st) * M);
        build (0, 0.0, sqrt (pow (10.0, -4.0 / 10.0)));
        wrong += dp_ber_evm_db (rx, NSYM, 0, 544, M)
                 < dp_ber_evm_ideal_db (4.0) - DP_BER_EVM_AGREE_DB;
      }
    DP_CHECK_MSG (wrong == 0, "an ideal stream was called wrong");
    /* The rate check has its own false-alarm rate. 5044 symbols where
       theory has 7.9 errors: one error is 1 chance in 300, which a 99 %
       interval calls impossible and this does not. None where 95 are due is
       impossible, and there is no error to build an interval on. */
    dp_ber_meter_reset (w);
    w->symbols = w->bits = 5044;
    w->errors = w->bit_errors = 1;
    w->bursts                 = 1;
    const double es8          = dp_ber_esn0_db_for_ser (2, 7.9 / 5044.0);
    q                         = dp_ber_meter_report (w, es8);
    DP_CHECK (q.ser_hi < q.theory_ser);
    DP_CHECK (q.verdict == DP_BER_VERDICT_FEW_ERRORS);
    w->errors = w->bit_errors = 0;
    q = dp_ber_meter_report (w, dp_ber_esn0_db_for_ser (2, 95.0 / 5044.0));
    DP_CHECK (q.verdict == DP_BER_VERDICT_BEATS_THEORY);
    /* The header's table: how far under theory a rate has to be, one point
       past the edge and one point inside it. */
    const struct
    {
      size_t errors;
      double under;
    } edge[] = { { 10, 0.71 }, { 100, 0.36 }, { 1000, 0.14 } };
    for (size_t i = 0; i < sizeof edge / sizeof *edge; i++)
      for (int past = 0; past < 2; past++)
        {
          const double under = edge[i].under + (past ? 0.01 : -0.01);
          const double due   = (double)edge[i].errors / (1.0 - under);
          w->symbols = w->bits = 1000000;
          w->errors = w->bit_errors = edge[i].errors;
          q = dp_ber_meter_report (w, dp_ber_esn0_db_for_ser (2, due / 1e6));
          DP_CHECK_MSG ((q.verdict == DP_BER_VERDICT_BEATS_THEORY) == past,
                        "the rate check's edge is not where the header says");
        }
    for (int i = DP_BER_VERDICT_UNMEASURED; i <= DP_BER_VERDICT_FEW_ERRORS;
         i++)
      for (int j = 0; j < i; j++)
        DP_CHECK (strcmp (dp_ber_verdict_why (i), dp_ber_verdict_why (j))
                  != 0);
    dp_ber_meter_destroy (w);
  }

  /* loss(): the rate and both limits, each through the theory curve, at the
     meter's own constellation and confidence. */
  {
    obj->errors                = 40;
    obj->symbols               = 20000;
    const dp_rate_interval_t r = dp_ber_meter_ser (obj);
    dp_ber_loss_t            l = dp_ber_meter_loss (obj, 12.0);
    DP_CHECK (l.loss_db == dp_ber_loss_db (obj->m, 12.0, r.p_hat));
    DP_CHECK (l.lo == dp_ber_loss_db (obj->m, 12.0, r.lo));
    DP_CHECK (l.hi == dp_ber_loss_db (obj->m, 12.0, r.hi));
    DP_CHECK (l.lo < l.loss_db && l.loss_db < l.hi);
    obj->errors = 0;
    l           = dp_ber_meter_loss (obj, 12.0);
    DP_CHECK (isnan (l.loss_db) && isnan (l.lo) && isfinite (l.hi));
  }

  dp_ber_meter_reset (obj);
  DP_REQUIRE_MSG (dp_ber_meter_get_errors (obj) == 0
                      && dp_ber_meter_get_symbols (obj) == 0,
                  "reset clears the accumulation");
  dp_ber_meter_destroy (obj);
  DP_TEST_END ("test_ber_meter_core");
}
