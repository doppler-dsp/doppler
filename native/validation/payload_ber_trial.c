/*
 * payload_ber_trial.c -- one trial of the payload-bit BER plan
 * (native/validation/lock_trials/PLAN_dttl_ber_5s.md, rev 2).
 *
 * One trial per call: --fc GHZ --esn0 DB --seed S [--secs 5] [--t0 1.333]
 * [--noiseless] [--slip K]. Prints the per-frame record as CSV on stdout
 * (a provenance comment line first) and a one-line summary on stderr.
 *
 * The channel draw comes from the seed ALONE, so trial k has the same draw at
 * every SNR (plan §1, §2): f0 uniform +/-DP_CCSDS_415_SPAN_HZ, rate magnitude
 * uniform [0, DP_CCSDS_415_R_ENV_HZ_S] with a random sign, frame_off uniform
 * over 0..999 symbols. The payload bits come from a second stream of the same
 * seed. The noise seed is 8807 + seed at every SNR, so the noise is one
 * realisation scaled to each SNR (common random numbers).
 *
 * Scoring is from the truth (plan §3, §4, §6). A frame is the truth's
 * 1000-symbol frame counted from the emitter's frame start; its start and end
 * come from dp_air_truth(), not from the receiver. A frame is scored only if
 * it is complete and starts at or after T0. Receiver output j maps to truth
 * symbol j + L, with ONE lag L fixed at lock by a full-range search over the
 * first second of output. A frame whose own best lag differs from L is
 * flagged. Bits are scored as delivered (the sign of the real part); the
 * complement's error count is recorded beside them.
 */
#include "async_dsss_receiver_common.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ber/ber_core.h"
#include "dp_air_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <complex.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PBT_PUSH                                                              \
  4096u /* samples per receiver block (the pull-in's PI_PUSH)                 \
         */
#define PBT_SF 1023u
#define PBT_FRAME 1000u /* symbols a frame */
/* The lag is truth symbol minus output index, and the truth counts from the
   emitter's frame start, so the offset can span the whole trial: 20000
   symbols covers a 5 s trial with room to spare. */
#define PBT_LAG_MAX 20000L
#define PBT_LAG_WIN 3000u /* outputs in the lock-time search: 1 s */
#define PBT_LAG_LOCAL 4L  /* per-frame lag search half-width */

static double
arg_or (int argc, char **argv, const char *name, double dflt)
{
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], name) == 0)
      return strtod (argv[i + 1], NULL);
  return dflt;
}

static int
has_flag (int argc, char **argv, const char *name)
{
  for (int i = 1; i < argc; i++)
    if (strcmp (argv[i], name) == 0)
      return 1;
  return 0;
}

/* The truth symbol at receive sample n, or -1 before the frame's first
   symbol (dp_air_truth's DP_AIR_SYMBOL_BEFORE is negative). */
static long
truth_sym (const dp_air_t *air, uint64_t n)
{
  const long s = dp_air_truth (air, 0, n).symbol;
  return s < 0 ? -1 : s;
}

/* The first receive sample whose truth symbol reaches `target`, by bisection
   on the monotone truth. UINT64_MAX if the trial ends first. */
static uint64_t
sample_of_symbol (const dp_air_t *air, long target, uint64_t n_max)
{
  uint64_t lo = 0, hi = n_max;
  if (truth_sym (air, hi) < target)
    return UINT64_MAX;
  while (lo < hi)
    {
      const uint64_t mid = lo + (hi - lo) / 2;
      if (truth_sym (air, mid) >= target)
        hi = mid;
      else
        lo = mid + 1;
    }
  return lo;
}

/* Agreement of outputs [j0, j1) with the truth's payload bits at lag L: the
   sum of sign(out_j) * (+1 for bit 1, -1 for bit 0), over payload symbols
   only. dp_air_symbol_bit returns 0 or 1 for a payload symbol and 0 for a
   code-only one, which dp_air_frame_class separates. */
static double
agree (const dp_air_t *air, const float *sgn, size_t n_out, size_t j0,
       size_t j1, long L)
{
  double acc = 0.0;
  for (size_t j = j0; j < j1 && j < n_out; j++)
    {
      const long n = (long)j + L;
      if (n < 0 || dp_air_frame_class (air, 0, n) != 0)
        continue;
      acc += (double)sgn[j] * (dp_air_symbol_bit (air, 0, n) > 0 ? 1.0 : -1.0);
    }
  return acc;
}

int
main (int argc, char **argv)
{
  /* Provenance (plan §10): a row without the harness and build SHAs is not
     citable, so the trial refuses to run rather than print one. */
  const char *h_sha = getenv ("LT_HARNESS_SHA");
  const char *b_sha = getenv ("LT_BUILD_SHA");
  if (!h_sha || !b_sha)
    {
      fprintf (stderr, "refused: set LT_HARNESS_SHA and LT_BUILD_SHA "
                       "(an unstamped row is not citable)\n");
      return 2;
    }
  /* The box is named by the caller (LT_HOST): gethostname() is POSIX and the
     Windows build compiles this file too. */
  const char    *host = getenv ("LT_HOST") ? getenv ("LT_HOST") : "unknown";
  const double   fc   = arg_or (argc, argv, "--fc", 2.2) * 1e9;
  const double   esn0 = arg_or (argc, argv, "--esn0", 4.0);
  const uint32_t seed = (uint32_t)arg_or (argc, argv, "--seed", 970000);
  const double   secs = arg_or (argc, argv, "--secs", 5.0);
  const double   t0   = arg_or (argc, argv, "--t0", 1.333333333);
  const int      noiseless = has_flag (argc, argv, "--noiseless");
  const long     slip      = (long)arg_or (argc, argv, "--slip", -1.0);

  uint8_t code[PBT_SF];
  dp_dsss_gold_1023 (code);

  /* The channel draw: the seed alone, in a fixed order (plan §1). */
  uint32_t     st = trial_rng (seed);
  const double f0
      = -DP_CCSDS_415_SPAN_HZ + 2.0 * DP_CCSDS_415_SPAN_HZ * dp_uni (&st);
  const double rmag      = DP_CCSDS_415_R_ENV_HZ_S * dp_uni (&st);
  const double rate      = (dp_uni (&st) < 0.5 ? -1.0 : 1.0) * rmag;
  size_t       frame_off = (size_t)(1000.0 * dp_uni (&st));
  if (frame_off > 999)
    frame_off = 999;

  /* The payload: one bit a data symbol, from the seed's second stream. */
  uint32_t     sp    = trial_rng (seed ^ 0x5bd1e995u);
  const size_t n_pay = (size_t)(secs * DP_CCSDS_415_SYM) + 2000;
  uint8_t     *pay   = dp_xmalloc (n_pay);
  for (size_t i = 0; i < n_pay; i++)
    pay[i] = (uint8_t)(dp_uni (&sp) < 0.5);

  const double     cn0 = dp_ccsds_415_cn0 (esn0);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, f0, rate, cn0, 0.0, 100u + seed);
  e.frame_off = frame_off;
  e.bits      = pay;
  e.n_bits    = n_pay;
  dp_air_t air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, DP_CCSDS_415_FS, noiseless ? NAN : cn0,
                           8807u + seed, PBT_PUSH));

  dp_async_dsss_receiver_state_t *rx = dp_s415_rx (code, fc, true);
  DP_REQUIRE (rx != NULL);

  const uint64_t n_samp = (uint64_t)(secs * DP_CCSDS_415_FS);
  const size_t   n_blk  = (size_t)(n_samp / PBT_PUSH);
  const size_t   cap    = (size_t)(secs * DP_CCSDS_415_SYM) + 4096;
  float complex *x      = dp_xmalloc (PBT_PUSH * sizeof *x);
  float complex *out    = dp_xmalloc (cap * sizeof *out);
  uint8_t       *lock_j = dp_xmalloc (cap); /* the lock flag at each output */
  size_t         n_out  = 0;
  long           sync_blk = -1;

  for (size_t b = 0; b < n_blk; b++)
    {
      DP_REQUIRE (dp_air_next (&air, x, PBT_PUSH));
      const size_t got = dp_async_dsss_receiver_steps (
          rx, x, PBT_PUSH, out + n_out, cap - n_out);
      const int locked = dp_async_dsss_receiver_get_locked (rx) != 0;
      if (locked && sync_blk < 0)
        sync_blk = (long)b;
      for (size_t k = 0; k < got; k++)
        lock_j[n_out + k] = (uint8_t)locked;
      n_out += got;
    }
  const double t_sync
      = sync_blk < 0 ? NAN
                     : (double)(sync_blk + 1) * PBT_PUSH / DP_CCSDS_415_FS;

  /* The outputs as signs of the BPSK real part, scored as delivered (plan §6).
     The slip proof drops output `slip`, so every later output shifts by one.
   */
  float *sgn = dp_xmalloc (n_out * sizeof *sgn);
  for (size_t j = 0; j < n_out; j++)
    sgn[j] = crealf (out[j]) >= 0.0f ? 1.0f : -1.0f;
  if (slip >= 0 && (size_t)slip < n_out)
    {
      memmove (sgn + slip, sgn + slip + 1, (n_out - slip - 1) * sizeof *sgn);
      memmove (lock_j + slip, lock_j + slip + 1, n_out - slip - 1);
      n_out--;
    }

  /* The lock-time lag L: the best |agreement| over the first second of outputs
     after the receiver locks, searched over the full range. Fixed for the
     trial (plan §4). With no lock there is no L and no scored frame. */
  size_t j_lock = 0;
  while (j_lock < n_out && !lock_j[j_lock])
    j_lock++;
  long   L     = 0;
  int    has_L = 0;
  double best  = -1.0;
  if (j_lock < n_out)
    for (long c = -PBT_LAG_MAX; c <= PBT_LAG_MAX; c++)
      {
        const double a
            = fabs (agree (&air, sgn, n_out, j_lock, j_lock + PBT_LAG_WIN, c));
        if (a > best)
          {
            best  = a;
            L     = c;
            has_L = 1;
          }
      }

  /* Truth symbol -> output sign, through the fixed lag. 0: no output mapped.
   */
  const long n_sym = (long)(secs * DP_CCSDS_415_SYM) + 2000;
  float     *sym_s = dp_xmalloc ((size_t)n_sym * sizeof *sym_s);
  for (long n = 0; n < n_sym; n++)
    sym_s[n] = 0.0f;
  if (has_L)
    for (size_t j = 0; j < n_out; j++)
      {
        const long n = (long)j + L;
        if (n >= 0 && n < n_sym)
          sym_s[n] = sgn[j];
      }

  const double chip_rate = dp_ccsds_415_chip_rate (fc);
  const double drift_chips
      = chip_rate * (f0 * secs + rate * secs * secs / 2.0) / fc;
  const double Pb = dp_ber_theory_ser (2, pow (10.0, esn0 / 10.0));

  printf ("# harness=%s build=%s host=%s argv=\"", h_sha, b_sha, host);
  for (int i = 0; i < argc; i++)
    printf ("%s%s", i ? " " : "", argv[i]);
  printf ("\" fc_ghz=%.1f esn0_db=%.1f seed=%u "
          "f0_hz=%.3f rate_hz_s=%.4f frame_off=%zu noise_seed=%u "
          "noiseless=%d slip=%ld t0_s=%.6f secs=%.1f drift_chips=%.3f "
          "lag_lock=%ld has_lag=%d t_sync_s=%.4f\n",
          fc / 1e9, esn0, seed, f0, rate, frame_off, 8807u + seed, noiseless,
          slip, t0, secs, drift_chips, L, has_L, t_sync);
  printf ("frame,t_start_s,scored,reason,n_payload_bits,n_errors,"
          "n_err_complement,longest_error_run,floor_n_mapped_pb,"
          "sync_flag_frac,"
          "lag_frame,lag_flag,n_mapped\n");

  /* Accumulators for the mapping assertions (--assert-clean, --assert-slip).
   */
  size_t a_err = 0, a_flag = 0, a_burst = 0, a_burst_flag = 0;

  for (long k = 0;; k++)
    {
      const uint64_t s0 = sample_of_symbol (&air, k * (long)PBT_FRAME, n_samp);
      if (s0 == UINT64_MAX)
        break;
      const uint64_t s1
          = sample_of_symbol (&air, (k + 1) * (long)PBT_FRAME, n_samp);
      const double t_start = (double)s0 / DP_CCSDS_415_FS;
      const double t_end
          = s1 == UINT64_MAX ? NAN : (double)s1 / DP_CCSDS_415_FS;

      /* The frame's payload symbols, and what the receiver mapped to them. */
      size_t n_pb = 0, n_err = 0, n_map = 0, run = 0, run_max = 0;
      for (long q = 0; q < (long)PBT_FRAME; q++)
        {
          const long n = k * (long)PBT_FRAME + q;
          if (n >= n_sym)
            break;
          if (dp_air_frame_class (&air, 0, n) != 0)
            {
              run = 0; /* code-only: not scored; the run restarts here */
              continue;
            }
          n_pb++;
          if (sym_s[n] == 0.0f)
            {
              run = 0; /* no output for this symbol */
              continue;
            }
          n_map++;
          const int bit = dp_air_symbol_bit (&air, 0, n) > 0;
          const int got = sym_s[n] > 0.0f;
          if (bit != got)
            {
              n_err++;
              run++;
              if (run > run_max)
                run_max = run;
            }
          else
            run = 0;
        }

      /* The scoring rule (plan §3). */
      const char *reason = "scored";
      int         scored = 1;
      if (t_start < t0)
        {
          scored = 0;
          reason = "pre-T0";
        }
      else if (isnan (t_end) || t_end > secs + 1e-9)
        {
          scored = 0;
          reason = "truncated";
        }
      else if (n_map == 0)
        {
          scored = 0;
          reason = "no_output";
        }

      /* The frame's own lag, from the outputs that fall in its symbols, and
         the lock flag's fraction over those outputs. */
      size_t lf_j0 = 0, lf_j1 = 0, lock_n = 0, out_n = 0;
      for (size_t j = 0; has_L && j < n_out; j++)
        {
          const long n = (long)j + L;
          if (n < k * (long)PBT_FRAME || n >= (k + 1) * (long)PBT_FRAME)
            continue;
          if (out_n == 0)
            lf_j0 = j;
          lf_j1 = j + 1;
          out_n++;
          lock_n += lock_j[j];
        }
      long lag_frame = L;
      int  lag_flag  = 0;
      if (out_n > 0)
        {
          double bestf = -1.0;
          for (long c = L - PBT_LAG_LOCAL; c <= L + PBT_LAG_LOCAL; c++)
            {
              const double a
                  = fabs (agree (&air, sgn, n_out, lf_j0, lf_j1, c));
              if (a > bestf)
                {
                  bestf     = a;
                  lag_frame = c;
                }
            }
          lag_flag = lag_frame != L;
        }
      const double frac = out_n ? (double)lock_n / (double)out_n : NAN;
      if (scored)
        {
          a_err += n_err;
          a_flag += lag_flag;
          if (n_err * 4 > n_map)
            { /* a burst: more than a quarter of the frame's bits wrong */
              a_burst++;
              a_burst_flag += lag_flag;
            }
        }
      printf ("%ld,%.6f,%d,%s,%zu,%zu,%zu,%zu,%.6g,%.4f,%ld,%d,%zu\n", k,
              t_start, scored, reason, n_pb, n_err, n_map - n_err, run_max,
              (double)n_map * Pb, frac, lag_frame, lag_flag, n_map);
      if (s1 == UINT64_MAX)
        break;
    }

  /* The mapping gates (plan §4). The clean trial must score zero errors and
     flag no scored frame; the slipped trial must show bursts, every burst
     frame flagged. */
  int fail = 0;
  if (has_flag (argc, argv, "--assert-clean") && (a_err || a_flag))
    {
      fprintf (stderr, "ASSERT clean: errors=%zu flagged=%zu\n", a_err,
               a_flag);
      fail = 1;
    }
  if (has_flag (argc, argv, "--assert-slip")
      && !(a_burst > 0 && a_burst == a_burst_flag && a_err > 0))
    {
      fprintf (stderr, "ASSERT slip: errors=%zu bursts=%zu flagged=%zu\n",
               a_err, a_burst, a_burst_flag);
      fail = 1;
    }
  fprintf (stderr,
           "trial seed=%u fc=%.1f esn0=%.1f lag=%ld sync=%.3f "
           "agree=%.0f outputs=%zu\n",
           seed, fc / 1e9, esn0, L, t_sync, best, n_out);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  return fail;
}
