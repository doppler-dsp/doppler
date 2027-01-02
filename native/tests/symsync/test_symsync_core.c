/**
 * @file test_symsync_core.c
 * @brief Unit tests for the symbol-timing synchronizer (Gardner + DTTL TEDs).
 *
 * Tests:
 *   1. Lifecycle / order / init parity / reset reproducibility
 *   2. Lock across a range of static timing offsets -> zero BER
 *   3. Clock-rate (asynchronous) tracking -> zero BER + recovered rate
 *   4. All three interpolator orders lock
 *   5. Both TEDs (Gardner, DTTL) lock on a BPSK stream
 */
#include "doppler/detection/detection_core.h"
#include "doppler/dp_complex.h"
#include "doppler/symsync/symsync_core.h"
#include "dp_ber_test.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NSYM 2000
#define SPS 4

/* Nyquist raised-cosine pulse (matched-filtered), unit symbol period T. */
static double
rc (double t, double beta, double T)
{
  double x = t / T;
  double s = (fabs (x) < 1e-9) ? 1.0 : sin (M_PI * x) / (M_PI * x);
  double d = 1.0 - (2.0 * beta * x) * (2.0 * beta * x);
  double c = (fabs (d) < 1e-9) ? M_PI / 4.0 : cos (M_PI * beta * x) / d;
  return s * c;
}

/* Build an RC-shaped BPSK signal at SPS samples/symbol with a fractional
 * timing `offset` (samples) and a clock-rate scale `rate`.  Fills bits[]. */
static size_t
make_signal (float _Complex *rx, int *bits, size_t nsym, double offset,
             double rate, uint32_t seed)
{
  size_t   n    = nsym * SPS;
  uint32_t st   = seed;
  double   beta = 0.35, T = SPS, span = 8 * SPS;
  for (size_t i = 0; i < n; i++)
    rx[i] = 0.0f;
  for (size_t k = 0; k < nsym; k++)
    {
      int b    = dp_bit (&st);
      bits[k]  = b; /* fill every bit so the BER tail is always valid */
      double c = (double)k * SPS * rate + offset;
      if (c + span >= (double)n)
        continue; /* signal ran out, but keep populating bits[] */
      long lo = (long)(c - span), hi = (long)(c + span);
      if (lo < 0)
        lo = 0;
      for (long i = lo; i <= hi && i < (long)n; i++)
        rx[i] += (float)(b * rc ((double)i - c, beta, T));
    }
  return n;
}

/* BER over a clean, fully-locked middle window (it avoids the acquisition
 * transient and the low-signal tail). The lag and the global inversion are
 * DETECTED, by dp_ber_align_at() on a marker of the sent bits; 1.0 where it
 * refuses. The marker's own symbols are not scored. */
static double
tail_ber (const float _Complex *sym, size_t nsym, const int *bits,
          size_t nbits)
{
  const size_t lo = nsym / 4, hi = nsym - nsym / 4; /* middle half */
  uint8_t     *truth = (uint8_t *)malloc (nbits);
  if (!truth)
    return 1.0;
  for (size_t i = 0; i < nbits; i++)
    truth[i] = bits[i] > 0 ? 0u : 1u; /* +1 is BPSK's symbol 0 */
  double              ber = 1.0;
  dp_ber_marker_t     mk;
  const dp_ber_sync_t sy
      = dp_ber_align_at (sym, nsym, truth, nbits, lo, 0, 80, 1, &mk, NULL);
  if (sy.ok)
    {
      dp_ber_t b;
      dp_ber_init (&b, 2, ULONG_MAX);
      dp_ber_score (&b, sym, lo, hi, truth, nbits, &mk, &sy);
      if (b.symbols >= 100)
        ber = (double)b.errors / (double)b.symbols;
      dp_ber_free (&b);
    }
  free (truth);
  return ber;
}

DP_TLM_PLACE_OPS (dp_symsync, dp_symsync_state_t)

/* step() in the loop a user writes: the symbols from the first lock on, each
   with the lock flag it came out under. The symbol is not initialized, and is
   read only after a 1. The build is the test too: this loop is one where
   -Wmaybe-uninitialized fires when step() hides from the compiler that a 1
   means the symbol is written (warnings-check). */
static size_t
from_lock_on (dp_symsync_state_t *s, const float _Complex *x, size_t n,
              float _Complex *out, int *locked)
{
  size_t k    = 0;
  int    seen = 0;
  for (size_t i = 0; i < n; i++)
    {
      float _Complex y;
      const int was = dp_symsync_get_locked (s);
      const int got = dp_symsync_step (s, x[i], &y);
      if (was)
        seen = 1;
      if (!got || !seen)
        continue;
      locked[k] = dp_symsync_get_locked (s);
      out[k++]  = y;
    }
  return k;
}

/* Those symbols are the last ones steps() gives, to rounding. */
static int
test_step_in_a_plain_loop (void)
{
  static float _Complex x[NSYM * SPS], all[NSYM * SPS], tail[NSYM * SPS];
  static int          bits[NSYM], locked[NSYM * SPS];
  const size_t        n = make_signal (x, bits, NSYM, 1.3, 1.0003, 4164u);
  dp_symsync_state_t *a = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                             DP_SYMSYNC_TED_GARDNER);
  dp_symsync_state_t *b = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                             DP_SYMSYNC_TED_GARDNER);
  DP_REQUIRE (a && b);
  const size_t n_all = dp_symsync_steps (a, x, n, all, n);
  const size_t k     = from_lock_on (b, x, n, tail, locked);
  DP_REQUIRE (k > NSYM / 4 && k < n_all);
  double worst = 0.0;
  for (size_t i = 0; i < k; i++)
    {
      const float _Complex d = tail[i] - all[n_all - k + i];
      worst = fmax (worst, hypot ((double)crealf (d), (double)cimagf (d)));
    }
  DP_CHECK (worst < 1e-3);
  DP_CHECK (locked[k - 1]);
  dp_symsync_destroy (b);
  dp_symsync_destroy (a);
  return 0;
}

int
main (void)
{
  DP_REQUIRE (test_step_in_a_plain_loop () == 0);

  float _Complex *rx   = malloc (NSYM * SPS * sizeof (*rx));
  int            *bits = malloc (NSYM * sizeof (int));
  float _Complex *sym  = malloc (NSYM * sizeof (*sym));

  /* 0. The lock's verify counts are derived from the (pfa, pd) the
     threshold is sized at and DP_SYMSYNC_LOCK_BUDGET (#3133): the defaults,
     and a re-sizing at other rates, each give dp_det_verify_count()'s counts.
     Negative control: the counts the defaults had (1 and 8) are not what
     the budget gives at the re-sized rates, so a count left on a literal
     fails the same predicate. */
  {
    dp_symsync_state_t *s = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (s != NULL);
    if (s)
      {
        DP_CHECK_MSG (s->lock.n_up
                              == (uint32_t)dp_det_verify_count (
                                  1e-3, DP_SYMSYNC_LOCK_BUDGET)
                          && s->lock.n_down
                                 == (uint32_t)dp_det_verify_count (
                                     0.1, DP_SYMSYNC_LOCK_BUDGET),
                      "symsync's default counts are the budget's");
        DP_CHECK_MSG (s->lock.n_up > 1, "a declare needs more than one block");
        DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1e-4, 0.99)
                  == DP_OK);
        const uint32_t up
            = (uint32_t)dp_det_verify_count (1e-4, DP_SYMSYNC_LOCK_BUDGET);
        const uint32_t down
            = (uint32_t)dp_det_verify_count (0.01, DP_SYMSYNC_LOCK_BUDGET);
        DP_CHECK_MSG (s->lock.n_up == up && s->lock.n_down == down,
                      "re-sized counts follow the rates");
        DP_CHECK_MSG (!(up == 1u && down == 8u),
                      "control: the old literals fail the re-sized predicate");
        dp_symsync_destroy (s);
      }
  }

  /* 1. Lifecycle / order / reset reproducibility */
  {
    dp_symsync_state_t *s = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (s != NULL);
    if (!s)
      return 1;
    DP_CHECK (s->farrow.order == DP_FARROW_CUBIC);
    DP_CHECK (s->ted == DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (fabs (dp_symsync_get_bn (s) - 0.01) < 1e-12);
    make_signal (rx, bits, NSYM, 1.3, 1.0, 3u);
    size_t k1 = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
    double r1 = dp_symsync_get_rate (s);
    dp_symsync_reset (s);
    size_t k2 = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
    DP_CHECK (k1 == k2);
    DP_CHECK (dp_symsync_get_rate (s) == r1);
    dp_symsync_destroy (s);
  }

  /* 2. Lock across static timing offsets */
  {
    for (int oi = 0; oi < 8; oi++)
      {
        double              off = oi * (double)SPS / 8.0;
        dp_symsync_state_t *s   = dp_symsync_create (
            SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
        make_signal (rx, bits, NSYM, off, 1.0, 7u);
        size_t k   = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
        double ber = tail_ber (sym, k, bits, NSYM);
        DP_CHECK (ber == 0.0);
        dp_symsync_destroy (s);
      }
  }

  /* 3. Clock-rate (asynchronous) tracking */
  {
    double rates[3] = { 1.0, 1.005, 0.995 };
    for (int ri = 0; ri < 3; ri++)
      {
        dp_symsync_state_t *s = dp_symsync_create (
            SPS, 0.005, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
        make_signal (rx, bits, NSYM, 1.3, rates[ri], 11u);
        size_t k   = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
        double ber = tail_ber (sym, k, bits, NSYM);
        DP_CHECK (ber == 0.0);
        /* recovered samples/symbol tracks the true clock rate to ~1% */
        DP_CHECK (fabs (dp_symsync_get_rate (s) - SPS * rates[ri]) < 0.05);
        dp_symsync_destroy (s);
      }
  }

  /* 4. All three interpolator orders lock */
  {
    for (int order = 0; order <= 2; order++)
      {
        dp_symsync_state_t *s = dp_symsync_create (SPS, 0.01, 0.707, order,
                                                   DP_SYMSYNC_TED_GARDNER);
        make_signal (rx, bits, NSYM, 1.7, 1.0, 13u);
        size_t k = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
        DP_CHECK (tail_ber (sym, k, bits, NSYM) == 0.0);
        dp_symsync_destroy (s);
      }
  }

  /* 5. Both TEDs lock on a BPSK stream. DTTL's sign() decision device is
   * only valid for BPSK/QPSK-like independent I/Q rails; make_signal()'s
   * stream is real-valued BPSK so both TEDs are in their valid domain here.
   * DTTL's decision-directed detector gain differs from Gardner's smooth
   * product, so the same nominal bn does not yield the same loop bandwidth
   * across TEDs -- this only asserts lock (zero BER), not a bandwidth
   * target. */
  {
    int teds[2] = { DP_SYMSYNC_TED_GARDNER, DP_SYMSYNC_TED_DTTL };
    for (int ti = 0; ti < 2; ti++)
      {
        dp_symsync_state_t *s
            = dp_symsync_create (SPS, 0.01, 0.707, DP_FARROW_CUBIC, teds[ti]);
        make_signal (rx, bits, NSYM, 2.1, 1.0, 17u);
        size_t k = dp_symsync_steps (s, rx, NSYM * SPS, sym, NSYM);
        DP_CHECK (tail_ber (sym, k, bits, NSYM) == 0.0);
        dp_symsync_destroy (s);
      }
  }

  /* dp_symsync_init() (by-value, in place) produces a state byte-for-byte
   * identical to dp_symsync_create()'s calloc + init — including a
   * stack-embedded target with arbitrary prior contents (dp_symsync_init
   * memsets first). The whole-struct memcmp IS the init==create contract:
   * identical state implies identical behaviour. (A per-sample stream compare
   * would be fragile here — the compiler inlines dp_symsync_step separately
   * for the heap and stack instances and may contract FMAs differently between
   * the two, ~1 ULP, which is a codegen artifact, not a state difference.) */
  {
    dp_symsync_state_t *c = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_DTTL);
    /* poison the target so memset-or-not is actually exercised */
    dp_symsync_state_t v;
    memset (&v, 0xFF, sizeof v);
    dp_symsync_init (&v, SPS, 0.01, 0.707, DP_FARROW_CUBIC,
                     DP_SYMSYNC_TED_DTTL);
    DP_CHECK (memcmp (c, &v, sizeof *c)
              == 0); /* init == create, byte-for-byte */
    dp_symsync_destroy (c);
  }

  free (rx);
  free (bits);
  free (sym);
  /* serializable state — pointer-free composition resumes whole-struct.
   * (Moved above the final _fails check: this block used to sit after it,
   * so its own failures could never fail the test.) */
  {
    float _Complex rx[256], sym[32];
    for (int i = 0; i < 256; i++)
      rx[i] = (float)(i % 8) - 4.0f + 0.3f * I;
    dp_symsync_state_t *a = dp_symsync_create (8, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_DTTL);
    dp_symsync_state_t *b = dp_symsync_create (8, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_DTTL);
    DP_CHECK (a != NULL && b != NULL);
    (void)dp_symsync_steps (a, rx, 256, sym, 32);
    DP_STATE_ROUNDTRIP_TEST (dp_symsync, a, b);
    DP_CHECK (b->timing.phase == a->timing.phase); /* nco child */
    DP_CHECK (b->last_error == a->last_error);
    DP_CHECK (b->ted == a->ted);
    dp_symsync_destroy (a);
    dp_symsync_destroy (b);
  }

  /* telemetry attach — five probes per recovered symbol; blobs stay
   * deterministic (attachment zeroed); a live attachment survives
   * set_state; detach reverts to the no-op path. */
  {
    float _Complex trx[512], tsym[160];
    for (int i = 0; i < 512; i++)
      trx[i] = ((i / 4) % 2 ? 1.0f : -1.0f) + 0.0f * I; /* BPSK, sps=4 */
    dp_tlm_t           *tlm = dp_tlm_create (1024);
    dp_symsync_state_t *a = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (tlm != NULL && a != NULL);
    DP_CHECK (dp_symsync_set_telemetry (a, tlm, "sync", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    DP_CHECK (dp_tlm_probe_id (tlm, "sync.e") == a->tlm.id_e);
    DP_CHECK (dp_tlm_probe_id (tlm, "sync.freq") == a->tlm.id_freq);
    DP_CHECK (dp_tlm_probe_id (tlm, "sync.rate") == a->tlm.id_rate);
    DP_CHECK (dp_tlm_probe_id (tlm, "sync.lock") == a->tlm.id_lock);
    DP_CHECK (dp_tlm_probe_id (tlm, "sync.locked") == a->tlm.id_locked);

    size_t n_sym = dp_symsync_steps (a, trx, 512, tsym, 160);
    DP_CHECK (n_sym > 0);
    dp_tlm_rec_t recs[1024];
    size_t       n_rec = dp_tlm_read (tlm, 1024, recs, 1024);
    DP_CHECK (n_rec == 5 * n_sym); /* e + freq + rate + lock + locked */
    DP_CHECK (recs[n_rec - 1].probe == (uint16_t)a->tlm.id_locked);
    DP_CHECK (recs[n_rec - 1].value == (float)a->lock.locked);

    /* Blob determinism: attached vs detached serialize identically. */
    dp_symsync_state_t *d = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (d != NULL);
    *d = *a;
    memset (&d->tlm, 0, sizeof d->tlm);
    uint8_t blob_a[sizeof (dp_state_hdr_t) + sizeof (dp_symsync_state_t)];
    uint8_t blob_d[sizeof (blob_a)];
    DP_CHECK (dp_symsync_state_bytes (a) == sizeof (blob_a));
    dp_symsync_get_state (a, blob_a);
    dp_symsync_get_state (d, blob_d);
    DP_CHECK (memcmp (blob_a, blob_d, sizeof (blob_a)) == 0);

    /* Restore into an attached instance keeps the live attachment. */
    dp_tlm_t           *tlm2 = dp_tlm_create (1024);
    dp_symsync_state_t *b = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (tlm2 != NULL && b != NULL);
    DP_CHECK (dp_symsync_set_telemetry (b, tlm2, "rx.sync", 1) == DP_OK);
    dp_tlm_every_event (tlm2);
    DP_CHECK (dp_symsync_set_state (b, blob_a) == DP_OK);
    DP_CHECK (b->rate_est == a->rate_est);
    DP_CHECK (b->tlm.ctx == tlm2);

    /* Detach: no further records. */
    DP_CHECK (dp_symsync_set_telemetry (a, NULL, "sync", 1) == DP_OK);
    (void)dp_symsync_steps (a, trx, 512, tsym, 160);
    DP_CHECK (dp_tlm_read (tlm, 1024, recs, 1024) == 0);

    dp_symsync_destroy (d);
    dp_symsync_destroy (b);
    dp_symsync_destroy (a);
    dp_tlm_destroy (tlm2);
    dp_tlm_destroy (tlm);
  }

  /* telemetry edge paths: the public per-sample step flushes when
   * attached; the attached-DTTL block loop emits; a full probe table
   * fails the attach whole. */
  {
    float _Complex trx2[64], tsym2[32];
    for (int i = 0; i < 64; i++)
      trx2[i] = ((i / 4) % 2 ? 1.0f : -1.0f) + 0.0f * I;
    dp_tlm_t           *tlm = dp_tlm_create (1024);
    dp_symsync_state_t *a = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_DTTL);
    DP_CHECK (tlm != NULL && a != NULL);
    DP_CHECK (dp_symsync_set_telemetry (a, tlm, "s", 1) == DP_OK);
    dp_tlm_every_event (tlm);

    /* Attached DTTL block loop. */
    size_t       n_sym = dp_symsync_steps (a, trx2, 64, tsym2, 32);
    dp_tlm_rec_t recs[256];
    DP_CHECK (dp_tlm_read (tlm, 256, recs, 256) == 5 * n_sym);

    /* Public single-sample step (dispatches + flushes when attached). */
    float _Complex y;
    size_t n_step_sym = 0;
    for (int i = 0; i < 64; i++)
      if (dp_symsync_step (a, trx2[i], &y))
        n_step_sym++;
    DP_CHECK (n_step_sym > 0);
    DP_CHECK (dp_tlm_read (tlm, 256, recs, 256) == 5 * n_step_sym);

    /* Fill the probe table; a fresh attach must fail whole and leave the
     * object detached. */
    char pname[DP_TLM_NAME_MAX];
    for (size_t i = 0; dp_tlm_probe_count (tlm) < DP_TLM_MAX_PROBES; i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm, pname, 1);
      }
    dp_symsync_state_t *c = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (c != NULL);
    DP_CHECK (dp_symsync_set_telemetry (c, tlm, "full", 1) == DP_ERR_INVALID);
    DP_CHECK (c->tlm.ctx == NULL);

    dp_symsync_destroy (c);
    dp_symsync_destroy (a);
    dp_tlm_destroy (tlm);
  }

  /* 6. Lock detector: locks on a clean matched-filtered eye, does not
   * false-lock on noise. make_signal()'s pulse is truncated near the very
   * end of its buffer (no room left for the tail once c+span >= n), so
   * -- like tail_ber() above -- only feed a prefix well clear of that
   * truncated region; reading final state after processing the whole
   * (partly-silent) buffer would read a corrupted, not steady-state,
   * value. */
  {
    size_t nsym    = 4000;
    size_t measure = nsym - 100; /* well clear of the ~8-symbol
                                     (span/SPS) truncated tail */
    float _Complex *lrx   = malloc (nsym * SPS * sizeof (*lrx));
    int            *lbits = malloc (nsym * sizeof (*lbits));
    float _Complex *lsym  = malloc (nsym * sizeof (*lsym));

    make_signal (lrx, lbits, nsym, 1.3, 1.0, 13u);
    dp_symsync_state_t *s = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    (void)dp_symsync_steps (s, lrx, measure * SPS, lsym, nsym);
    DP_CHECK (dp_symsync_get_locked (s) == 1);
    DP_CHECK (dp_symsync_get_lock_stat (s)
              > 0.5); /* default threshold ~0.24 */
    dp_symsync_destroy (s);

    uint32_t st = 9090u;
    for (size_t i = 0; i < nsym * SPS; i++)
      lrx[i] = dp_cgauss (&st);
    dp_symsync_state_t *n = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    (void)dp_symsync_steps (n, lrx, nsym * SPS, lsym, nsym);
    DP_CHECK (dp_symsync_get_locked (n) == 0);
    dp_symsync_destroy (n);

    free (lrx);
    free (lbits);
    free (lsym);
  }

  /* 7. configure_lock() derives (avgs, threshold) from (rolloff, esno_min,
   * pfa, pd); configure_lock_raw() is the escape hatch for direct control;
   * bad pfa/pd are rejected. */
  {
    dp_symsync_state_t *s = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1e-3, 0.9) == DP_OK);
    /* It states what it was sized for, in samples; the raw call, whose
       rates nobody stated, forgets them. */
    DP_CHECK (s->lock.interval == (double)(s->avgs * s->sps));
    DP_CHECK_NEAR (s->lock.p_miss, 0.1, 1e-12);
    DP_CHECK (s->lock.p_false == 1e-3);
    dp_symsync_configure_lock_raw (s, 64, 0.3, 0.3, 1, 8);
    DP_CHECK (s->lock.interval == 0.0);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1e-3, 0.9) == DP_OK);
    DP_CHECK (s->avgs > 0);
    /* Pin the DERIVED VALUES, not merely that they are positive. `avgs > 0`
       passes on any formula at all, including a wrong one -- and this pair is
       the whole output of the sizing chain. At the defaults (rolloff 0.35,
       Es/N0 10 dB, pfa 1e-3, pd 0.9) the per-look mean is 0.4399539 and
       SYMSYNC_LOCK_STAT_VARIANCE is 1.343, giving: */
    DP_CHECK (s->avgs == 133);
    DP_CHECK (fabs (s->lock.up_thresh - 0.310985128970) < 1e-9);
    /* Sensitivity, so the pin above cannot be satisfied by constants: a
       stricter budget costs looks and raises the bar, a stronger signal
       (higher Es/N0 -> larger mean) buys both back. */
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1e-6, 0.99) == DP_OK);
    DP_CHECK (s->avgs > 133);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 20.0, 1e-3, 0.9) == DP_OK);
    DP_CHECK (s->avgs < 133);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1e-3, 0.9) == DP_OK);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 0.0, 0.9)
              == DP_ERR_INVALID);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 1.0, 0.9)
              == DP_ERR_INVALID);
    DP_CHECK (dp_symsync_configure_lock (s, 0.35, 10.0, 0.9, 0.9)
              == DP_ERR_INVALID); /* pd must exceed pfa */

    /* raw: an unreachable threshold never locks even on a strong signal. */
    size_t          nsym  = 4000;
    float _Complex *lrx   = malloc (nsym * SPS * sizeof (*lrx));
    int            *lbits = malloc (nsym * sizeof (*lbits));
    float _Complex *lsym  = malloc (nsym * sizeof (*lsym));
    make_signal (lrx, lbits, nsym, 1.3, 1.0, 13u);
    dp_symsync_configure_lock_raw (s, 20, 100.0, 100.0, 1, 1);
    DP_CHECK (s->avgs == 20);
    (void)dp_symsync_steps (s, lrx, (nsym - 100) * SPS, lsym, nsym);
    DP_CHECK (dp_symsync_get_locked (s) == 0);
    dp_symsync_destroy (s);
    free (lrx);
    free (lbits);
    free (lsym);
  }

  /* A bad loop parameter is refused at create and by every setter, and a
     refused retune changes nothing -- bn, zeta and the gains -- so the
     getter never reports a bandwidth the loop is not running. A finite bn
     of 1e200 overflows the gains to NaN, which the predicate now refuses
     (doppler#2112). */
  {
    DP_CHECK (dp_symsync_create (SPS, NAN, 0.707, DP_FARROW_CUBIC,
                                 DP_SYMSYNC_TED_GARDNER)
              == NULL);
    DP_CHECK (dp_symsync_create (SPS, 1e200, 0.707, DP_FARROW_CUBIC,
                                 DP_SYMSYNC_TED_GARDNER)
              == NULL);
    dp_symsync_state_t *c = dp_symsync_create (
        SPS, 0.01, 0.707, DP_FARROW_CUBIC, DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (c != NULL);
    if (c)
      {
        /* The whole object, not its loop filter: a refusal changes no byte. */
        const size_t   cb     = dp_symsync_state_bytes (c);
        unsigned char *before = malloc (cb), *after = malloc (cb);
        dp_symsync_get_state (c, before);
        const double bn = c->bn, zeta = c->zeta;
        DP_CHECK (dp_symsync_configure (c, NAN, 0.707) == DP_ERR_INVALID);
        DP_CHECK (dp_symsync_configure (c, 0.05, INFINITY) == DP_ERR_INVALID);
        DP_CHECK (dp_symsync_configure (c, 1e200, 0.707) == DP_ERR_INVALID);
        /* Twice: a refusal must not compound (CarrierNda rescaled its
           unchanged gains by 1/2pi on each). */
        DP_CHECK (dp_symsync_set_bn (c, NAN) == DP_ERR_INVALID);
        DP_CHECK (dp_symsync_set_bn (c, NAN) == DP_ERR_INVALID);
        dp_symsync_get_state (c, after);
        DP_CHECK (memcmp (after, before, cb) == 0);
        free (before);
        free (after);
        DP_CHECK (c->bn == bn && c->zeta == zeta);
        /* The control: a good retune is taken. */
        DP_CHECK (dp_symsync_configure (c, 0.02, 1.0) == DP_OK && c->bn == 0.02
                  && c->zeta == 1.0);
        dp_symsync_destroy (c);
      }
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged order or verdict is refused, the object untouched *
   * ---------------------------------------------------------------- */
  {
    /* The embedded Farrow and detector are checked by their own
       predicates; create() refuses an order outside the three. */
    DP_CHECK (dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC + 1,
                                 DP_SYMSYNC_TED_GARDNER)
              == NULL);
    dp_symsync_state_t *s = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                                               DP_SYMSYNC_TED_GARDNER);
    DP_CHECK (s != NULL);
    const size_t od    = sizeof (dp_state_hdr_t)
                         + offsetof (dp_symsync_state_t, farrow)
                         + offsetof (dp_farrow_state_t, order);
    const size_t lk    = sizeof (dp_state_hdr_t)
                         + offsetof (dp_symsync_state_t, lock)
                         + offsetof (dp_lockdet_state_t, locked);
    const int    nine  = 9;
    const int    seven = 7;
    DP_STATE_FORGE_TEST (dp_symsync, s, DP_SYMSYNC_STATE_MAGIC,
                         DP_SYMSYNC_STATE_VERSION, od, &nine, sizeof nine);
    DP_STATE_FORGE_TEST (dp_symsync, s, DP_SYMSYNC_STATE_MAGIC,
                         DP_SYMSYNC_STATE_VERSION, lk, &seven, sizeof seven);
    /* The embedded loop filter's gains are the ones its bn, zeta and t give
       (#2641): a forged NaN gain is refused, as LoopFilter's restore does. */
    const size_t kp_off = sizeof (dp_state_hdr_t)
                          + offsetof (dp_symsync_state_t, lf)
                          + offsetof (dp_loop_filter_state_t, kp);
    const double nan_g  = NAN;
    DP_STATE_FORGE_TEST (dp_symsync, s, DP_SYMSYNC_STATE_MAGIC,
                         DP_SYMSYNC_STATE_VERSION, kp_off, &nan_g,
                         sizeof nan_g);
    /* avgs = 0 is unreachable (init always sets it to 1 or more), and it
       makes lock_sum/avgs infinite, so it is refused (#2142). */
    const size_t av
        = sizeof (dp_state_hdr_t) + offsetof (dp_symsync_state_t, avgs);
    const size_t zero = 0;
    DP_STATE_FORGE_TEST (dp_symsync, s, DP_SYMSYNC_STATE_MAGIC,
                         DP_SYMSYNC_STATE_VERSION, av, &zero, sizeof zero);
    /* A zeroed loop filter is a forgery here, not an unseeded embedding:
       nothing embeds a symsync, and a zero filter freezes the timing loop,
       so the bare predicate refuses it. */
    dp_loop_filter_state_t lf0;
    memset (&lf0, 0, sizeof lf0);
    DP_STATE_FORGE_TEST (
        dp_symsync, s, DP_SYMSYNC_STATE_MAGIC, DP_SYMSYNC_STATE_VERSION,
        sizeof (dp_state_hdr_t) + offsetof (dp_symsync_state_t, lf), &lf0,
        sizeof lf0);
    dp_symsync_destroy (s);
  }

  /* A record is on the sample its symbol came out on, by the block call and
     by the per-sample step, with either detector. */
  for (int ted = DP_SYMSYNC_TED_GARDNER; ted <= DP_SYMSYNC_TED_DTTL; ted++)
    {
      static float _Complex rx[400 * SPS];
      static int          bits[400];
      const size_t        n = make_signal (rx, bits, 400, 1.3, 1.0003, 4164u);
      dp_symsync_state_t *a
          = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC, ted);
      dp_symsync_state_t *b
          = dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC, ted);
      dp_tlm_t *t = dp_tlm_create (4096);
      DP_REQUIRE (a && b && t);
      DP_TLM_PLACE_CHECK (dp_symsync, a, rx, n);
      DP_CHECK (dp_symsync_set_telemetry (b, t, "s", 1) == DP_OK);
      dp_tlm_every_event (t);
      size_t syms = 0;
      for (size_t i = 0; i < n; i++)
        {
          float _Complex y;
          dp_tlm_rec_t r[5];
          const int    got = dp_symsync_step (b, rx[i], &y);
          DP_CHECK (dp_tlm_read (t, 0, r, 5) == (got ? 5u : 0u));
          DP_CHECK (!got || (r[0].n == i && r[4].n == i));
          syms += (size_t)got;
        }
      DP_CHECK (syms > 300);
      dp_tlm_destroy (t);
      dp_symsync_destroy (b);
      dp_symsync_destroy (a);
    }

  DP_TEST_END ("test_symsync_core");
}
