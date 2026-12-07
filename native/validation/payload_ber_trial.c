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
 * uniform [0, DP_CCSDS_415_R_ENV_HZ_S] with a random sign, and the first
 * symbol uniform over the first period. The noise seed is 8807 + seed at
 * every SNR, so the noise is one realisation scaled to each SNR (common
 * random numbers).
 *
 * The stimulus is the 415.1-B-1 period a user sends, built by
 * dp_ccsds_415_period() through dp_s415_draw_period(): the gap, the
 * 128-symbol acquisition sequence, the start sequence, then one TC transfer
 * frame of 1 to DP_CCSDS_415_DATA_MAX octets, its length and data from the
 * draw's own streams of the same seed. A period's length varies with its
 * frame.
 *
 * Scoring is from the truth (plan §3, §4, §6). A frame is one period, its
 * start and end from dp_air_truth(), not from the receiver. Its scored bits
 * are the TC frame's: header, data field and FECF. The gap, acquisition and
 * start sequences are not scored; the acquisition sequence's own errors are
 * recorded beside them. Each period's layout is checked against the bits it
 * carries, and a period whose TC frame cannot be placed whole is refused.
 * A frame is scored only if it is complete and starts at or after T0.
 * Receiver output j maps to truth symbol j + L, with ONE lag L fixed at lock
 * by a full-range search over the first second of output. A frame whose own
 * best lag differs from L is flagged. Bits are scored as delivered (the sign
 * of the real part); the complement's error count is recorded beside them.
 */
#include "async_dsss_receiver_common.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ber/ber_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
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
/* A truth symbol's place in its period. */
enum
{
  PBT_GAP,   /* the code alone: not scored          */
  PBT_ACQ,   /* the acquisition sequence: recorded  */
  PBT_START, /* the start sequence: not scored      */
  PBT_TC     /* the TC transfer frame: scored       */
};
/* The lag is truth symbol minus output index, and the truth counts from the
   emitter's frame start, so the offset can span the whole trial: 20000
   symbols covers a 5 s trial with room to spare. */
#define PBT_LAG_MAX 20000L
#define PBT_LAG_WIN 3000u /* outputs in the lock-time search: 1 s */
#define PBT_LAG_LOCAL 4L  /* per-frame lag search half-width */
/* The disturbed-gap case (--gap-kick D): the demodulator's timing
   integrator is offset over truth symbols [PBT_KICK_ON, PBT_KICK_OFF) of
   each period's gap, inside the 275 symbols with no data
   transitions, so the DTTL makes no correction while it is on. The margins
   keep the window inside the gap for the receiver's own delay. */
#define PBT_KICK_ON 20L
#define PBT_KICK_OFF 255L
/* The recovery verdicts (--assert-recovery, --assert-kick) compare the first
   N TC-frame symbols' error rate with the rest of the frame's, over a 20 s
   gate trial at 4 dB: about 10 scored periods, so about 600 first-N bits
   and 12 errors at Pb ~ 0.02, a ratio standard deviation near 0.3. A
   position effect is called at 1.5. Measured on seeds 980003-980007 at 2.2
   GHz (2026-12-06), first-N / rest with a 0.2-symbol gap kick: 0.55 to 1.21
   with the acquisition sequence and no slip; 2.1 to 3.1 without it
   (--no-acq) on the three seeds that did not slip. The gates run seed
   980004: 0.71 and 2.31. A kick of 0.25 symbol or more slips a whole symbol
   on some seeds with or without the dot pattern, which no timing loop
   undoes, so the kick stays at 0.2. */
#define PBT_POS_RATIO 1.5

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

/* Agreement of outputs [j0, j1) with the truth's bits at lag L: the sum of
   sign(out_j) * (+1 for bit 0, -1 for bit 1: the library's 1 - 2b, the
   convention of dp_bin_to_nrz), over TC-frame symbols only, the random
   ones: the gap's constant run and the dot pattern would agree at lags a
   few symbols off. */
static double
agree (const dp_air_t *air, const uint8_t *cls, long n_sym, const float *sgn,
       size_t n_out, size_t j0, size_t j1, long L)
{
  double acc = 0.0;
  for (size_t j = j0; j < j1 && j < n_out; j++)
    {
      const long n = (long)j + L;
      if (n < 0 || n >= n_sym || cls[n] != PBT_TC)
        continue;
      acc += (double)sgn[j] * (dp_air_symbol_bit (air, 0, n) > 0 ? -1.0 : 1.0);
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
  const char *host = getenv ("LT_HOST");
  if (!host)
    {
      fprintf (stderr, "refused: set LT_HOST (a row must name its box)\n");
      return 2;
    }
  /* The plan's carriers are the two FC points, nothing between (plan §1).
     Within 1 Hz, since the argument is decimal GHz. */
  const double fc = arg_or (argc, argv, "--fc", 2.2) * 1e9;
  if (fabs (fc - DP_CCSDS_415_FC_LO) > 1.0
      && fabs (fc - DP_CCSDS_415_FC_HI) > 1.0)
    {
      fprintf (stderr,
               "refused: --fc %g GHz; the plan's carriers are %g and %g\n",
               fc / 1e9, DP_CCSDS_415_FC_LO / 1e9, DP_CCSDS_415_FC_HI / 1e9);
      return 2;
    }
  const double   esn0      = arg_or (argc, argv, "--esn0", 4.0);
  const uint32_t seed      = (uint32_t)arg_or (argc, argv, "--seed", 970000);
  const double   secs      = arg_or (argc, argv, "--secs", 5.0);
  const double   t0        = arg_or (argc, argv, "--t0", 1.333333333);
  const int      noiseless = has_flag (argc, argv, "--noiseless");
  const long     slip      = (long)arg_or (argc, argv, "--slip", -1.0);
  const double   kick_syms = arg_or (argc, argv, "--gap-kick", 0.0);
  /* The integrator is a fractional rate (ctrl = integ * R, ratesync_core.c),
     so an offset d held over the window drifts the timing by d symbols per
     symbol: D symbols over the window is d = D / window. */
  const double kick = kick_syms / (double)(PBT_KICK_OFF - PBT_KICK_ON);
  /* N: one decay time of the demodulator's timing loop, from the library's
     settle time at a 1/e tolerance (symbols, since the bn is
     symbol-normalized). The full 2 % settle (778.5 symbols) outlasts the
     725-symbol payload, so it cannot split a frame; a residual left by the
     gap is largest inside the first decay time. */
  const size_t first_n = (size_t)ceil (dp_loop_filter_settle_time (
      ASYNC_DSSS_RX_DEMOD_BN_TIMING, ASYNC_DSSS_RX_DEMOD_ZETA, exp (-1.0)));

  uint8_t code[PBT_SF];
  dp_dsss_gold_1023 (code);

  /* The channel draw: the seed alone, in a fixed order (plan §1). */
  uint32_t     st = trial_rng (seed);
  const double f0
      = -DP_CCSDS_415_SPAN_HZ + 2.0 * DP_CCSDS_415_SPAN_HZ * dp_uni (&st);
  const double rmag  = DP_CCSDS_415_R_ENV_HZ_S * dp_uni (&st);
  const double rate  = (dp_uni (&st) < 0.5 ? -1.0 : 1.0) * rmag;
  const double u_off = dp_uni (&st);

  /* The stimulus: whole periods, each frame's length and data from the
     draw's own streams keyed by the seed, past the run's symbols with one
     period to spare. */
  uint32_t ps[DP_S415_DRAW_N_PARTS];
  for (int i = 0; i < DP_S415_DRAW_N_PARTS; i++)
    ps[i] = seed;
  dp_s415_draw_t pd        = { 0 };
  size_t         dbit      = 0;
  size_t         frame_off = 0;
  for (size_t k = 0;; k++)
    {
      size_t o = 1
                 + (size_t)floor (dp_s415_draw_u (ps, DP_S415_DRAW_LENGTHS, k,
                                                  0.0, DP_CCSDS_415_DATA_MAX));
      if (o > DP_CCSDS_415_DATA_MAX)
        o = DP_CCSDS_415_DATA_MAX;
      DP_REQUIRE (dp_s415_draw_period (&pd, ps, o, &dbit) == 0);
      if (k == 0)
        {
          frame_off = (size_t)floor (u_off * (double)pd.period_len[0]);
          if (frame_off >= pd.period_len[0])
            frame_off = pd.period_len[0] - 1;
        }
      if (pd.n_bits > frame_off + (size_t)ceil (secs * DP_CCSDS_415_SYM)
                          + pd.period_len[k])
        break;
    }

  /* Each truth symbol's class, from the builder's own layout: the TC frame
     starts DP_CCSDS_415_HEADER_BITS before the data field, the start and
     acquisition sequences before it. A period whose bits do not carry the
     start sequence and the dot pattern where the layout puts them cannot
     place its TC frame whole, and the trial refuses rather than score it. */
  const long n_sym = (long)pd.n_bits;
  uint8_t   *cls   = dp_xmalloc (pd.n_bits);
  for (size_t k = 0; k < pd.n_periods; k++)
    {
      size_t         data_off = 0;
      const size_t   len = dp_ccsds_415_period (NULL, NULL, pd.octets[k], NULL,
                                                0, &data_off, NULL);
      const size_t   t   = data_off - DP_CCSDS_415_HEADER_BITS;
      const size_t   a   = t - DP_CCSDS_415_START_BITS - DP_CCSDS_415_ACQ_BITS;
      const uint8_t *b   = pd.bits + pd.period_at[k];
      int ok = len == pd.period_len[k] && data_off > DP_CCSDS_415_HEADER_BITS
               && t < len;
      for (size_t i = 0; ok && i < DP_CCSDS_415_START_BITS; i++)
        ok = b[t - DP_CCSDS_415_START_BITS + i]
             == ((DP_CCSDS_415_START_SEQ >> (DP_CCSDS_415_START_BITS - 1u - i))
                 & 1u);
      for (size_t i = 1; ok && i < DP_CCSDS_415_ACQ_BITS; i++)
        ok = b[a + i] != b[a + i - 1];
      for (size_t i = 0; ok && i < a; i++)
        ok = b[i] == 0;
      if (!ok)
        {
          fprintf (stderr,
                   "refused: period %zu (%zu octets) does not carry the "
                   "layout its TC frame is placed by\n",
                   k, pd.octets[k]);
          return 2;
        }
      for (size_t q = 0; q < len; q++)
        cls[pd.period_at[k] + q]
            = (uint8_t)(q < a                           ? PBT_GAP
                        : q < a + DP_CCSDS_415_ACQ_BITS ? PBT_ACQ
                        : q < t                         ? PBT_START
                                                        : PBT_TC);
    }

  /* The failing case of the recovery verdict (--no-acq): the acquisition
     sequence sent as zeros, so the gap runs on through it and only the TC
     frame's own transitions can pull the timing back. Its symbols stay
     classed, so their errors are still recorded against what was sent. */
  if (has_flag (argc, argv, "--no-acq"))
    for (long n = 0; n < n_sym; n++)
      if (cls[n] == PBT_ACQ)
        pd.bits[n] = 0;

  const double     cn0 = dp_ccsds_415_cn0 (esn0);
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, f0, rate, cn0, 0.0, 100u + seed);
  /* The period carries its own gap as zero bits, which render as the code
     alone: the fixed window is off. */
  e.code_only_sym = 0;
  e.frame_sym     = 0;
  e.frame_off     = frame_off;
  e.bits          = pd.bits;
  e.n_bits        = pd.n_bits;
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

  /* The kick windows, as receive samples: period k's window opens at its
     first symbol + PBT_KICK_ON and closes at + PBT_KICK_OFF, inside its gap.
     Applied at block granularity (a block is about 1.1 symbols). */
  size_t kick_k  = 0;
  int    kick_in = 0;
  for (size_t b = 0; b < n_blk; b++)
    {
      if (kick != 0.0 && rx->rx && kick_k < pd.n_periods)
        {
          const uint64_t n0 = (uint64_t)b * PBT_PUSH;
          const long     fk = (long)pd.period_at[kick_k];
          const uint64_t on
              = sample_of_symbol (&air, fk + PBT_KICK_ON, n_samp);
          const uint64_t off
              = sample_of_symbol (&air, fk + PBT_KICK_OFF, n_samp);
          if (!kick_in && on != UINT64_MAX && n0 >= on
              && (double)on / DP_CCSDS_415_FS >= t0)
            {
              rx->rx->l.timing.lf.integ += kick;
              kick_in = 1;
            }
          if (kick_in && off != UINT64_MAX && n0 >= off)
            {
              rx->rx->l.timing.lf.integ -= kick;
              kick_in = 0;
              kick_k++;
            }
          else if (!kick_in && on != UINT64_MAX && n0 >= on)
            kick_k++; /* a pre-T0 frame: no kick */
        }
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
        const double a = fabs (agree (&air, cls, n_sym, sgn, n_out, j_lock,
                                      j_lock + PBT_LAG_WIN, c));
        if (a > best)
          {
            best  = a;
            L     = c;
            has_L = 1;
          }
      }

  /* Truth symbol -> output sign, through the fixed lag. 0: no output mapped.
   */
  float *sym_s = dp_xmalloc ((size_t)n_sym * sizeof *sym_s);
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
          "lag_lock=%ld has_lag=%d t_sync_s=%.4f first_n=%zu "
          "gap_kick_syms=%.4f frame=builder n_periods=%zu no_acq=%d\n",
          fc / 1e9, esn0, seed, f0, rate, frame_off, 8807u + seed, noiseless,
          slip, t0, secs, drift_chips, L, has_L, t_sync, first_n, kick_syms,
          pd.n_periods, has_flag (argc, argv, "--no-acq"));
  printf ("frame,t_start_s,scored,reason,n_payload_bits,n_errors,"
          "n_err_complement,longest_error_run,floor_n_mapped_pb,"
          "sync_flag_frac,"
          "lag_frame,lag_flag,n_mapped,n_first_bits,n_first_errors,"
          "n_first_mapped,octets,period_len,n_acq_bits,n_acq_errors,"
          "n_acq_mapped\n");

  /* Accumulators for the mapping assertions (--assert-clean, --assert-slip).
   */
  size_t a_err = 0, a_flag = 0, a_burst = 0, a_burst_flag = 0;
  /* The recovery verdicts' sums over scored frames: all delivered bits and
     errors, and the first-N subset of each. */
  size_t r_map = 0, r_err = 0, r_fmap = 0, r_ferr = 0;

  for (long k = 0; k < (long)pd.n_periods; k++)
    {
      const long     p0 = (long)pd.period_at[k];
      const long     p1 = p0 + (long)pd.period_len[k];
      const uint64_t s0 = sample_of_symbol (&air, p0, n_samp);
      if (s0 == UINT64_MAX)
        break;
      const uint64_t s1      = sample_of_symbol (&air, p1, n_samp);
      const double   t_start = (double)s0 / DP_CCSDS_415_FS;
      const double   t_end
          = s1 == UINT64_MAX ? NAN : (double)s1 / DP_CCSDS_415_FS;

      /* The period's TC-frame symbols, and what the receiver mapped to them;
         its acquisition sequence's beside them. */
      size_t n_pb = 0, n_err = 0, n_map = 0, run = 0, run_max = 0;
      size_t f_pb = 0, f_err = 0, f_map = 0; /* the first N TC symbols */
      size_t q_pb = 0, q_err = 0, q_map = 0; /* the acquisition sequence */
      for (long n = p0; n < p1 && n < n_sym; n++)
        {
          if (cls[n] == PBT_ACQ)
            {
              q_pb++;
              if (sym_s[n] != 0.0f)
                {
                  q_map++;
                  q_err += (dp_air_symbol_bit (&air, 0, n) > 0)
                           != (sym_s[n] > 0.0f);
                }
            }
          if (cls[n] != PBT_TC)
            {
              run = 0; /* not scored; the run restarts here */
              continue;
            }
          const int first = n_pb < first_n;
          n_pb++;
          f_pb += first;
          if (sym_s[n] == 0.0f)
            {
              run = 0; /* no output for this symbol */
              continue;
            }
          n_map++;
          f_map += first;
          const int bit = dp_air_symbol_bit (&air, 0, n) > 0;
          const int got = sym_s[n] < 0.0f; /* 1 - 2b: negative is bit 1 */
          if (bit != got)
            {
              n_err++;
              f_err += first;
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
          if (n < p0 || n >= p1)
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
              const double a = fabs (
                  agree (&air, cls, n_sym, sgn, n_out, lf_j0, lf_j1, c));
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
          r_map += n_map;
          r_err += n_err;
          r_fmap += f_map;
          r_ferr += f_err;
          if (n_err * 4 > n_map)
            { /* a burst: more than a quarter of the frame's bits wrong */
              a_burst++;
              a_burst_flag += lag_flag;
            }
        }
      printf ("%ld,%.6f,%d,%s,%zu,%zu,%zu,%zu,%.6g,%.4f,%ld,%d,%zu,%zu,%zu,"
              "%zu,%zu,%zu,%zu,%zu,%zu\n",
              k, t_start, scored, reason, n_pb, n_err, n_map - n_err, run_max,
              (double)n_map * Pb, frac, lag_frame, lag_flag, n_map, f_pb,
              f_err, f_map, pd.octets[k], pd.period_len[k], q_pb, q_err,
              q_map);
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
  /* The recovery verdicts (plan §3, amendment D): the first N payload
     symbols after the gap against the rest of the frame, in the trial's own
     orientation (an inverted trial is read complemented). */
  if (r_err * 2 > r_map)
    {
      r_err  = r_map - r_err;
      r_ferr = r_fmap - r_ferr;
    }
  const double p_first = r_fmap ? (double)r_ferr / (double)r_fmap : NAN;
  const double p_rest
      = r_map > r_fmap ? (double)(r_err - r_ferr) / (double)(r_map - r_fmap)
                       : NAN;
  if (has_flag (argc, argv, "--assert-recovery")
      && !(p_first <= PBT_POS_RATIO * p_rest))
    {
      fprintf (stderr, "ASSERT recovery: first-%zu %.4g rest %.4g\n", first_n,
               p_first, p_rest);
      fail = 1;
    }
  if (has_flag (argc, argv, "--assert-kick")
      && !(p_first > PBT_POS_RATIO * p_rest))
    {
      fprintf (stderr, "ASSERT kick: first-%zu %.4g rest %.4g\n", first_n,
               p_first, p_rest);
      fail = 1;
    }
  fprintf (stderr, "first-%zu %.4g rest %.4g\n", first_n, p_first, p_rest);
  fprintf (stderr,
           "trial seed=%u fc=%.1f esn0=%.1f lag=%ld sync=%.3f "
           "agree=%.0f outputs=%zu\n",
           seed, fc / 1e9, esn0, L, t_sync, best, n_out);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  dp_s415_draw_free (&pd);
  free (cls);
  return fail;
}
