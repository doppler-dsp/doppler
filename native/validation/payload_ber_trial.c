/*
 * payload_ber_trial.c -- one trial of the payload-bit BER plan
 * (native/validation/lock_trials/PLAN_dttl_ber_5s.md, rev 4).
 *
 * One trial per call: --fc GHZ --esn0 DB --seed S [--secs 5] [--t0 1.333]
 * [--noiseless] [--slip K [--slip-len N]] [--other-data] [--pred-off N]
 * [--random-out] [--no-acq] [--gap-kick D [--kick-periods N]] [--no-reference]
 * [--start-on-edge] [--tau-trace FILE] [--tlm-trace FILE].
 * Prints the per-frame record as CSV on stdout (a provenance comment line
 * first) and its summary on stderr: the frames delivered, the alignment, the
 * recovery verdict and the gap drift. Gates: --assert-clean,
 * --assert-lost N, --assert-unaligned N, --assert-between N,
 * --assert-verdict NAME, --assert-not-recovered, --assert-slips N,
 * --assert-inverted-at-lock, --assert-pre-decl N, --assert-found N,
 * --assert-missed N, --assert-misplaced N, --assert-fecf-failed N,
 * --assert-by-finder N.
 *
 * The channel draw comes from the seed ALONE, so trial k has the same draw at
 * every SNR (plan §1, §2): f0 uniform +/-DP_CCSDS_415_SPAN_HZ, rate magnitude
 * uniform [0, DP_CCSDS_415_R_ENV_HZ_S] with a random sign, the first symbol
 * uniform over the first period, and the start uniform over a symbol
 * (dp_s415_start_s()). --start-on-edge opens the signal on a symbol edge at
 * sample 0 instead, for a pin on one seed's own case, chosen before the start
 * was drawn (doppler#4047). The noise seed is 8807 + seed at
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
 * Receiver output j maps to truth symbol j + L, and each frame has its own
 * L, detected on its own symbols through dp_ber_test.h or refused
 * (doppler#3978): the best of a set of lags is never taken. A frame too
 * short to be detected is read at the lag of the frames either side when
 * they agree (pbt_align_all()), and one that has neither lag is read where
 * the finder below put it. A frame with none of the three is "unaligned":
 * lost, and in no error rate, since nothing says where its bits are. A
 * frame whose lag moved is flagged. Whether a receiver FINDS its frames is a
 * separate question, asked of the frames whose opening comes after the
 * lock: the
 * finder (dp_s415_find_frame()) reads the decisions alone, and the truth
 * only judges the place it gives. Bits are scored as delivered (the sign of
 * the real part); the complement's error count is recorded beside them.
 */
#include "async_dsss_receiver_common.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ber/ber_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "doppler/frame_meter/frame_meter_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "dp_air_test.h"
#include "dp_ber_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_sync_test.h"
#include "dp_test.h"
#include <limits.h>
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
/* How far behind its prediction an output may be, in symbols. The
   prediction is the truth at the end of the push that delivered it, so it
   is never ahead: a symbol is delivered after it is received (0). Behind,
   it is the receiver's own delay and what the push held back: 3 to 6 over
   2,862 frames of 600 trials (2.2 and 2.8 GHz; 4, 7 and 10 dB; seeds
   980000-980099, 10 s), and a push is 1.1 symbols, so one more push either
   way stays within 8. */
#define PBT_LATE_MIN 0L
#define PBT_LATE_MAX 8L
/* The lag search's half-width, in symbols about the prediction: the one
   that leaves the fewest frames without a detected lag. Wide, a short
   frame's search reaches the gap and the dot pattern beside it, whose own
   correlation lifts the detector's floor. Narrow, the floor is the mean of
   few lags, and the threshold rises to hold its false-alarm rate on it
   (doppler#3568). Of the 2,862 frames above, 89 had none at 16, 58 at 32,
   46 at 64 and 66 at DP_BER_LAG_SPAN. */
#define PBT_ALIGN_SPAN 64L
/* The per-frame placement bound, set by the error it must catch: a frame
   read in place scores the channel's rate, one read off its place scores
   one half. It is a different statistic from PBT_SOUND_DB's pooled rate,
   and the two stay separate constants. Each frame's bound is set from its
   own length n: k(n), the smallest error count a sound frame (at the sound
   bound's rate, 0.0375 at 4 dB, above the 0.022 the receiver delivers)
   exceeds with probability under PBT_FALSE_LOSS. At 4 dB that is 13 of 64
   bits (0.20), 72 of 1,000 (0.072) and 401 of 8,192 (0.049); at 10 dB, 3,
   5 and 12. A frame read off its place holds k(n) or fewer with 9.4e-7 at
   64 bits and under 1e-189 from 1,000. Over the run's ~4,400 scored frames
   the expected false losses are under 4.4e-4. A slip partway through a
   payload leaves the part on one side of it misaligned, about half of
   those bits wrong, so on a long frame a slip loses its frame once it
   leaves about a tenth of the payload misaligned. The trial prints n, k(n)
   and both tails for the shortest and longest TC frame on its "frame
   bound" lines, and each frame's k(n) in its row (loss_bound). */
#define PBT_FALSE_LOSS 1e-7
/* The disturbed-gap case (--gap-kick D): the demodulator's timing
   integrator is offset over truth symbols [PBT_KICK_ON, PBT_KICK_OFF) of
   each period's gap, inside the 275 symbols with no data
   transitions, so the DTTL makes no correction while it is on. The margins
   keep the window inside the gap for the receiver's own delay. D is the
   strobe's net displacement by the gap's end, in symbols, per gap: the
   offset is D / (PBT_KICK_OFF - PBT_KICK_ON) a symbol, and the record's
   gap_drift column reads it back one for one. The loop pulls it in after
   the gap, so it does not add up across periods. */
#define PBT_KICK_ON 20L
#define PBT_KICK_OFF 255L
/* The recovery verdicts compare the first N TC-frame symbols' error rate
   with the rest of the frame's, over a 20 s gate trial at 4 dB: about 10
   scored periods, so about 600 first-N bits and 12 errors at Pb ~ 0.02, a
   ratio standard deviation near 0.3. A position effect is called at 1.5.
   Measured on the in-phase DTTL (doppler#3132), x86-64, seeds
   980003-980007 at 2.2 GHz, of five:

     gap kick, symbol        0.1    0.15   0.2    0.25   0.3
     with the sequence
       recovered             5      5      5      5      4
     without it (--no-acq)
       recovered             4      2      0      0      0
       degraded              1      3      5      3      2
       slipped               0      0      0      2      3

   So the sequence decides recovery on every seed at 0.2 and at 0.25: below,
   some seeds recover without it, and above, one slips with it. The gates
   take 0.2, and their control asks that the trial does not recover:
   degraded or slipped. At 0.2 first N over rest is 0.78, 0.75, 0.86,
   0.57 and 1.03 with the sequence, and 1.89, 2.10, 2.91, 2.17 and 1.53
   without it; the gates' seed, 980004, is the second of each. */
#define PBT_POS_RATIO 1.5
/* The recovery verdict's "rest sound" bound: the rest of the TC frames'
   error rate against the BPSK bound PBT_SOUND_DB below the trial's Es/N0
   (the theory floor_n_mapped_pb is read from, moved by that much). The
   certified receiver's data symbols sit 0.76 to 0.87 dB from the bound
   once settled
   (src/doppler/dsss/tests/validation/async_dsss_receiver/results.md,
   section 2.6), so 2 dB clears it with room, and a frame read one symbol
   off scores about 0.5, far over it at every Es/N0 of the plan. */
#define PBT_SOUND_DB 2.0
/* The genie's tolerance, a fraction of its mean sum, for what the truth's
   interpolation may leave: the carrier's phase, linear across a block,
   is off by at most rate h^2 / 8 = 1.9e-7 cycle (1.2e-6 rad) at
   DP_CCSDS_415_R_ENV_HZ_S, which moves the quadrature by that fraction;
   and a sample within the chip count's rounding of a chip edge may land on
   the other chip, moving its symbol's sum by two samples of about 3,667,
   5.5e-4. 1e-3 admits both. What it refuses, the noiseless pin's failing
   cases: the carrier off by 0.01 cycle (0.063), conjugated, or the chip
   read one late (about 1 or more). */
#define PBT_GENIE_TOL 1e-3

/* The chance that a record of random bits holds one false frame opening,
   the search's own number (dp_syncword_max_errors_for()). A wrong repeat of
   a real opening is priced beside it by dp_sync_misplace_pred(). */
#define PBT_FIND_PFA 1e-6

/* The four verdicts of a trial's recovery (plan §3), in precedence order:
   a whole-symbol slip in a scored period wins over everything (a symbol
   the receiver added or dropped misaligns every later one, and a pair that
   nets to zero still loses the symbols between); then a rest of frame over
   the sound bound; then an opening worse than the rest; else recovered. */
static const char *const pbt_verdicts[]
    = { "recovered", "degraded", "destroyed", "slipped" };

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

/* The genie (docs/design/payload-ber-genie.md): receive samples
   [k0, k0 + n) despread by the truth's chip under 1 - 2c, de-rotated by the
   truth's carrier phase and added into their truth symbol's sums, gy (in
   phase) and gq (quadrature). Its decision is dp_mpsk_bpsk_bit() on gy.
   `exact` reads dp_air_truth() at every sample: the genie's definition, at
   twice a trial's cost. Otherwise the truth is read at the block's two ends
   and interpolated between them: the transmitted chip count linearly, the
   carrier by a phasor stepped at the block's mean frequency. Over a block
   the chip count is linear to the channel's dilation, and the carrier's
   curvature, rate dt^2 / 2, is 7.6e-7 cycle at DP_CCSDS_415_R_ENV_HZ_S.
   --genie-check runs both and holds them to one decision on every symbol.
   The symbol is the synth's own clock, dp_air_chip_symbol_from() on the
   whole chip, as dp_air_truth() reads it, started from the last one's. */
static void
pbt_genie_block (const dp_air_t *air, const float complex *x, size_t n,
                 uint64_t k0, const uint8_t *code, long n_sym, double *gy,
                 double *gq, int exact)
{
  const double         cps  = air->syn[0]->chips_per_symbol;
  const double         skip = air->skip_chips[0];
  const dp_air_truth_t a    = dp_air_truth (air, 0, k0);
  const dp_air_truth_t b    = dp_air_truth (air, 0, k0 + n);
  const double         dtx  = (b.tx_chips - a.tx_chips) / (double)n;
  const double complex step
      = cexp (-2.0 * M_PI * I * (b.car_cycles - a.car_cycles) / (double)n);
  double complex lo
      = cexp (-2.0 * M_PI * I * (a.car_cycles - floor (a.car_cycles)));
  int64_t chip = -1, sym = -1;
  size_t  ci = 0; /* chip's place in the code */
  for (size_t i = 0; i < n; i++, lo *= step)
    {
      double         tx  = a.tx_chips + (double)i * dtx;
      double complex rot = lo;
      if (exact)
        {
          const dp_air_truth_t t = dp_air_truth (air, 0, k0 + i);
          tx                     = t.tx_chips;
          rot = cexp (-2.0 * M_PI * I * (t.car_cycles - floor (t.car_cycles)));
        }
      if (!(tx >= skip))
        continue; /* before the first chip */
      const int64_t c = (int64_t)tx;
      if (c != chip)
        {
          /* the place in the code: fmod's, as dp_air_truth()'s code_chips,
             stepped from the last chip's when it is the next one */
          ci  = c == chip + 1 && chip >= 0 ? (ci + 1u == PBT_SF ? 0u : ci + 1u)
                                           : (size_t)fmod (tx, (double)PBT_SF);
          sym = dp_air_chip_symbol_from (
              c, cps, sym >= 0 ? sym : (int64_t)((double)c / cps));
          chip = c;
        }
      if (sym < 0 || sym >= n_sym)
        continue;
      const double complex v  = (double complex)x[i] * rot;
      const double         cv = code[ci] ? -1.0 : 1.0;
      gy[sym] += cv * creal (v);
      gq[sym] += cv * cimag (v);
    }
}

/* The Binomial(n, p) probability of exactly i, in log space (dp_lgamma) so
   a long frame does not overflow the coefficient. The library's binomial
   tails do not fit: dp_det_transition_tail takes p = 1/2 or its gap model
   and at most 4,096 decisions, and a TC frame runs to 8,192 bits. */
static double
pbt_binom_pmf (size_t n, double p, size_t i)
{
  return exp (dp_lgamma ((double)n + 1.0) - dp_lgamma ((double)i + 1.0)
              - dp_lgamma ((double)(n - i) + 1.0) + (double)i * log (p)
              + (double)(n - i) * log1p (-p));
}

/* k(n): the smallest k with P(X > k) < alpha for X ~ Binomial(n, p),
   summed from the top down, so it costs n - k terms. *upper receives that
   tail. PBT_FALSE_LOSS says what it is for. */
static size_t
pbt_loss_bound (size_t n, double p, double alpha, double *upper)
{
  double tail = 0.0;
  size_t k    = n;
  while (k > 0)
    {
      const double t = pbt_binom_pmf (n, p, k);
      if (tail + t >= alpha)
        break;
      tail += t;
      k--;
    }
  *upper = tail;
  return k;
}

/* P(X > k) for X ~ Binomial(n, p), 0 < p < 1: the opening's miss rate. */
static double
pbt_binom_upper (size_t n, double p, size_t k)
{
  double acc = 0.0;
  for (size_t i = n; i > k; i--)
    acc += pbt_binom_pmf (n, p, i);
  return acc;
}

/* P(X <= k) for X ~ Binomial(n, 1/2): the missed-loss tail of a frame read
   off its place. */
static double
pbt_binom_lower_half (size_t n, size_t k)
{
  double acc = 0.0;
  for (size_t i = 0; i <= k && i <= n; i++)
    acc += pbt_binom_pmf (n, 0.5, i);
  return acc;
}

/* The trial's outputs with the truth they are aligned to (doppler#3978). An
   output's time already says which symbol it is, to about a push and the
   receiver's delay, so the lag is DETECTED around that prediction
   (dp_ber_align_at()) and then held to it: a peak on the span's edge, a peak
   that does not stand out, or a lag the prediction does not allow is a
   refusal. No lag is ever chosen. */
typedef struct
{
  const float complex *out;
  const long          *t_out; /* the truth symbol at each output's push end */
  size_t               n_out;
  const uint8_t       *truth; /* the transmitted bits */
  long                 off;   /* added to the prediction: --pred-off */
} pbt_rx_t;

enum
{
  PBT_REFUSED,
  PBT_DETECTED, /* on the frame's own symbols           */
  PBT_BETWEEN,  /* from the detected frames either side */
  PBT_FOUND     /* where the finder put its opening     */
};

typedef struct
{
  int         ok;   /* one of the four above */
  long        lag;  /* output j carries truth symbol j + lag */
  long        late; /* symbols the output is behind its prediction */
  int         inverted;
  const char *why;
} pbt_align_t;

/* The first output delivered once the truth had reached symbol n. */
static size_t
pbt_output_at (const pbt_rx_t *r, long n)
{
  size_t lo = 0, hi = r->n_out;
  while (lo < hi)
    {
      const size_t mid = lo + (hi - lo) / 2;
      if (r->t_out[mid] >= n)
        hi = mid;
      else
        lo = mid + 1;
    }
  return lo;
}

/* The alignment on a marker inside truth symbols [n0, n1): the earliest that
   gives one with dir +1, the latest with -1. */
static pbt_align_t
pbt_align (const pbt_rx_t *r, long n0, long n1, int dir)
{
  pbt_align_t a = { 0, 0, 0, 0, "no output" };
  /* From the end, the prediction is made where the markers can lie, so a
     slip earlier in the frame is not in it. */
  const long reach = (long)DP_BER_SYNC_SYMS * (DP_BER_ALIGN_TRIES + 1) / 2;
  if (dir < 0 && n1 - n0 > reach)
    n0 = n1 - reach;
  const size_t j = pbt_output_at (r, n0);
  if (j == r->n_out || n1 <= n0)
    return a;
  const long base = n0 - (long)j + r->off;
  if (base < 0 || base > n0)
    {
      a.why = "the prediction is outside the record";
      return a;
    }
  const size_t        len = (size_t)(n1 - n0);
  const size_t        n   = len < DP_BER_SYNC_SYMS ? len : DP_BER_SYNC_SYMS;
  dp_ber_marker_t     mk;
  const dp_ber_sync_t sy = dp_ber_align_at (
      r->out, r->n_out, r->truth + base, (size_t)(n1 - base),
      (size_t)((dir < 0 ? n1 - (long)n : n0) - base), n, PBT_ALIGN_SPAN, dir,
      &mk, NULL);
  a.lag      = base + sy.lag;
  a.inverted = cos (sy.phase) < 0.0;
  a.why      = sy.why;
  if (!sy.ok)
    return a;
  const long at = base + (long)mk.t0;
  a.late        = at - (long)pbt_output_at (r, at) + r->off - a.lag;
  a.ok = a.late >= PBT_LATE_MIN && a.late <= PBT_LATE_MAX ? PBT_DETECTED
                                                          : PBT_REFUSED;
  if (!a.ok)
    a.why = "a lag its outputs' times do not allow";
  return a;
}

/* Period k's alignment on its start sequence and TC frame. */
static pbt_align_t
pbt_align_period (const pbt_rx_t *r, const dp_s415_draw_t *pd,
                  const uint8_t *cls, size_t k, int dir)
{
  const long p1 = (long)(pd->period_at[k] + pd->period_len[k]);
  long       a  = (long)pd->period_at[k];
  while (a < p1 && cls[a] < PBT_START)
    a++;
  return pbt_align (r, a, p1, dir);
}

/* Every period's alignment. One too short to be detected on its own symbols
   is read between its neighbors: at the lag detected nearest before it, at
   that frame's end, when the nearest detected after it, at that frame's
   start, has the same lag. The lag then comes from them and never from this
   frame's errors, which are scored whatever they are. Where they differ,
   the lag moved somewhere between and the frame stays refused. Their
   polarity may differ, across the declaration: it moves no symbol, and the
   scoring has its own rule for it. */
static void
pbt_align_all (const pbt_rx_t *r, const dp_s415_draw_t *pd, const uint8_t *cls,
               pbt_align_t *al)
{
  for (size_t k = 0; k < pd->n_periods; k++)
    al[k] = pbt_align_period (r, pd, cls, k, 1);
  for (size_t k = 1; k + 1 < pd->n_periods; k++)
    {
      if (al[k].ok || pbt_output_at (r, (long)pd->period_at[k]) == r->n_out)
        continue;
      pbt_align_t before = { 0 };
      for (size_t a = k; a > 0 && !before.ok; a--)
        before = pbt_align_period (r, pd, cls, a - 1, -1);
      size_t b = k + 1;
      while (b + 1 < pd->n_periods && al[b].ok != PBT_DETECTED)
        b++;
      if (before.ok && al[b].ok == PBT_DETECTED && before.lag == al[b].lag)
        {
          al[k]    = before;
          al[k].ok = PBT_BETWEEN;
        }
    }
}

/* The strobe trace, placed on the truth: one rx.sym.t record becomes one
   strobe (time, symbol, phase within it, step). The per-block read and the
   end-of-run read of a --tlm-trace capture both feed this one function, so
   the two paths cannot drift. */
typedef struct
{
  const dp_air_t *air;
  int             id_t;
  double          cps;
  long           *sym;
  int            *dq;
  double         *ph;
  size_t          n;
  size_t          cap;
  long            q_prev;
  FILE           *trace;
} pbt_strobes_t;

static void
pbt_strobes_take (pbt_strobes_t *s, const dp_tlm_rec_t *recs, size_t ng)
{
  for (size_t j = 0; j < ng && s->n < s->cap; j++)
    {
      if ((int)recs[j].probe != s->id_t)
        continue;
      const double T = (double)recs[j].n + (double)recs[j].value;
      if (!isfinite (T) || T < 0.0)
        continue; /* no chain to place it on: before the first seed */
      /* tx_chips at a fractional sample: the line between the samples
         either side, as _test_sym_t_on_the_truth reads it. */
      const uint64_t k  = (uint64_t)floor (T);
      const double   c0 = dp_air_truth (s->air, 0, k).tx_chips;
      const double   c1 = dp_air_truth (s->air, 0, k + 1).tx_chips;
      const double   ph = (c0 + (T - (double)k) * (c1 - c0)) / s->cps;
      const long     q  = (long)floor (ph);
      s->sym[s->n]      = truth_sym (s->air, k);
      s->dq[s->n]       = s->q_prev == LONG_MIN ? 1 : (int)(q - s->q_prev);
      s->ph[s->n]       = ph;
      s->q_prev         = q;
      if (s->trace)
        fprintf (s->trace, "%.6f %ld %.4f %d\n", T / DP_CCSDS_415_FS,
                 s->sym[s->n], ph - (double)q, s->dq[s->n]);
      s->n++;
    }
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
  /* The caller says what the machine is (LT_HOST): its type, such as its CPU
     model, never its hostname, since the rows are tracked (#3776).  Not
     derived here: gethostname() is POSIX, the Windows build compiles this
     file too, and a CPU model alone does not say WSL2 or native. */
  const char *host = getenv ("LT_HOST");
  if (!host)
    {
      fprintf (stderr, "refused: set LT_HOST to the machine's type, "
                       "such as its CPU model, not its hostname "
                       "(a row must say what ran it)\n");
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
  const long     slip_len  = (long)arg_or (argc, argv, "--slip-len", 1.0);
  const double   kick_syms = arg_or (argc, argv, "--gap-kick", 0.0);
  /* The integrator is a fractional rate (ctrl = integ * R, ratesync_core.c),
     so an offset d held over the window drifts the timing by d symbols per
     symbol: D symbols over the window is d = D / window. */
  const double kick = kick_syms / (double)(PBT_KICK_OFF - PBT_KICK_ON);
  /* --kick-periods N: kick only the first N post-T0 periods (0: every
     one). One period at a whole symbol is the slip count's forced case. */
  const size_t kick_periods
      = (size_t)arg_or (argc, argv, "--kick-periods", 0.0);
  size_t kicked = 0;
  /* N: one decay time of the demodulator's timing loop, from the library's
     settle time at a 1/e tolerance (symbols, since the bn is
     symbol-normalized). The full 2 % settle (778.5 symbols) outlasts the
     725-symbol payload, so it cannot split a frame; a residual left by the
     gap is largest inside the first decay time. */
  const size_t first_n = (size_t)ceil (
      dp_loop_filter_settle_time (DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING,
                                  DP_ASYNC_DSSS_RX_DEMOD_ZETA, exp (-1.0)));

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
          free (cls);
          dp_s415_draw_free (&pd);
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
  dp_air_emitter_t e   = dp_s415_emitter (
      code, fc, f0, rate, cn0,
      has_flag (argc, argv, "--start-on-edge") ? DP_S415_START_ON_EDGE
                                               : DP_S415_START_DRAWN,
      100u + seed);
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
  /* --no-reference: the code-only reference off, as a receiver nobody
     configured has it. It never declares its polarity, so every frame is
     read before the declaration: the pin on that rule. */
  if (has_flag (argc, argv, "--no-reference"))
    DP_REQUIRE (dp_async_dsss_receiver_configure_reference (rx, 0) == DP_OK);

  const uint64_t n_samp = (uint64_t)(secs * DP_CCSDS_415_FS);
  const size_t   n_blk  = (size_t)(n_samp / PBT_PUSH);
  const size_t   cap    = (size_t)(secs * DP_CCSDS_415_SYM) + 4096;

  /* The strobe trace, the slip count's source: the receiver's "rx.sym.t"
     probe places each emitted symbol's strobe on the input clock (pinned to
     the truth by test_async_dsss_receiver_core.c, _test_sym_t_on_the_truth,
     and changing nothing it reports beside, _test_sym_t_changes_nothing).
     Through the truth's transmitted chip count that is a position in
     transmitted symbols: on time, the strobe sits mid-symbol. Consecutive
     strobes land in consecutive symbols; a step of 0 is a symbol emitted
     twice, a step of 2 a symbol skipped, and either is a slip. Each strobe
     keeps its step and its symbol in the trial's numbering, which assigns
     it to a period. --tau-trace FILE writes the trace: time, symbol,
     position within it (0.5 on time) and step. */
  dp_tlm_t *tlm = dp_tlm_create (1u << 16);
  DP_REQUIRE (
      tlm && dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1) == DP_OK);
  const int id_t = dp_tlm_probe_id (tlm, "rx.sym.t");
  DP_REQUIRE (id_t >= 0);
  /* --tlm-trace: every record the receiver delivers, filed by the
     capture (scripts/plot_capture.py reads it). The trial's own
     get_locked is an emitted probe, so the plot shows it on the same
     axis. The ring is drained at each block boundary, so the strobes
     are placed from the filed records at the end of the run. */
  const char *tlm_path = NULL;
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--tlm-trace") == 0)
      tlm_path = argv[i + 1];
  const int id_gl = tlm_path ? dp_tlm_probe (tlm, "trial.get_locked", 1) : -1;
  DP_REQUIRE (!tlm_path || id_gl >= 0);
  dp_sample_clock_t clk;
  dp_sample_clock_init (&clk, DP_CCSDS_415_FS, 0);
  dp_tlm_capture_t *tcap
      = tlm_path ? dp_tlm_capture_open (tlm, PBT_PUSH, tlm_path, &clk) : NULL;
  DP_REQUIRE (!tlm_path || tcap != NULL);
  dp_tlm_rec_t *recs   = dp_xmalloc ((1u << 16) * sizeof *recs);
  const double  cps    = dp_ccsds_415_chip_rate (fc) / DP_CCSDS_415_SYM;
  long         *st_sym = dp_xmalloc (cap * sizeof *st_sym);
  int          *st_dq  = dp_xmalloc (cap * sizeof *st_dq);
  double       *st_ph  = dp_xmalloc (cap * sizeof *st_ph);
  const char   *tpath  = NULL;
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--tau-trace") == 0)
      tpath = argv[i + 1];
  FILE *trace = tpath ? fopen (tpath, "w") : NULL;
  DP_REQUIRE (!tpath || trace);
  pbt_strobes_t sb
      = { &air, id_t, cps, st_sym, st_dq, st_ph, 0, cap, LONG_MIN, trace };
  float complex *x      = dp_xmalloc (PBT_PUSH * sizeof *x);
  float complex *out    = dp_xmalloc (cap * sizeof *out);
  uint8_t       *lock_j = dp_xmalloc (cap); /* the lock flag at each output */
  long          *t_out  = dp_xmalloc (cap * sizeof *t_out);
  size_t         n_out  = 0;
  long           sync_blk = -1;
  /* The polarity declaration (the code-only reference): the first output
     index after the steps call in which the receiver's polarity became
     known, and that call's block. SIZE_MAX / -1: it never declared. */
  size_t pol_j   = SIZE_MAX;
  long   pol_blk = -1;
  /* The genie's sums per truth symbol (pbt_genie_block), and with
     --genie-check the per-sample form's beside them. */
  const int genie_check = has_flag (argc, argv, "--genie-check");
  double   *gy          = calloc ((size_t)n_sym, sizeof *gy);
  double   *gq          = calloc ((size_t)n_sym, sizeof *gq);
  double   *gy_x = genie_check ? calloc ((size_t)n_sym, sizeof *gy_x) : NULL;
  double   *gq_x = genie_check ? calloc ((size_t)n_sym, sizeof *gq_x) : NULL;
  DP_REQUIRE (gy && gq && (!genie_check || (gy_x && gq_x)));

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
              && (double)on / DP_CCSDS_415_FS >= t0
              && (!kick_periods || kicked < kick_periods))
            {
              rx->rx->l.timing.lf.integ += kick;
              kick_in = 1;
              kicked++;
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
      dp_tlm_set_now (tlm, air.n_out);
      DP_REQUIRE (dp_air_next (&air, x, PBT_PUSH));
      pbt_genie_block (&air, x, PBT_PUSH, air.n_out - PBT_PUSH, code, n_sym,
                       gy, gq, 0);
      if (genie_check)
        pbt_genie_block (&air, x, PBT_PUSH, air.n_out - PBT_PUSH, code, n_sym,
                         gy_x, gq_x, 1);
      const size_t got = dp_async_dsss_receiver_steps (
          rx, x, PBT_PUSH, out + n_out, cap - n_out);
      if (!tcap)
        pbt_strobes_take (&sb, recs,
                          dp_tlm_read (tlm, 1u << 16, recs, 1u << 16));
      const int locked = dp_async_dsss_receiver_get_symbol_locked (rx) != 0;
      if (tlm_path)
        dp_tlm_emit (tlm, id_gl, (double)locked);
      if (locked && sync_blk < 0)
        sync_blk = (long)b;
      if (rx_note_declaration (rx, &pol_j, n_out))
        pol_blk = (long)b;
      const long at_end = truth_sym (&air, air.n_out);
      for (size_t k = 0; k < got; k++)
        {
          lock_j[n_out + k] = (uint8_t)locked;
          t_out[n_out + k]  = at_end;
        }
      n_out += got;
    }
  if (tcap)
    {
      DP_REQUIRE (rx_tlm_capture_finish (tcap, rx, tlm_path, NULL) == 0);
      tcap     = NULL;
      FILE *tf = fopen (tlm_path, "rb");
      DP_REQUIRE (tf != NULL);
      size_t got_r;
      while ((got_r = fread (recs, sizeof *recs, 1u << 16, tf)) > 0)
        pbt_strobes_take (&sb, recs, got_r);
      DP_REQUIRE (fclose (tf) == 0);
    }
  const double t_sync
      = sync_blk < 0 ? NAN
                     : (double)(sync_blk + 1) * PBT_PUSH / DP_CCSDS_415_FS;
  const double t_decl
      = pol_blk < 0 ? NAN : (double)(pol_blk + 1) * PBT_PUSH / DP_CCSDS_415_FS;

  /* The slip proof drops `slip_len` outputs from output `slip` on, so every
     later output moves up by that many. */
  if (slip >= 0 && slip_len > 0 && (size_t)(slip + slip_len) < n_out)
    {
      const size_t to = (size_t)slip, from = to + (size_t)slip_len;
      memmove (out + to, out + from, (n_out - from) * sizeof *out);
      memmove (lock_j + to, lock_j + from, n_out - from);
      memmove (t_out + to, t_out + from, (n_out - from) * sizeof *t_out);
      n_out -= (size_t)slip_len;
      if (pol_j != SIZE_MAX && to < pol_j)
        pol_j = pol_j > from ? pol_j - (size_t)slip_len : to;
    }
  /* --random-out: decisions that carry no signal. Nothing may be read. */
  if (has_flag (argc, argv, "--random-out"))
    {
      uint32_t coin = 415u + seed;
      for (size_t j = 0; j < n_out; j++)
        out[j] = dp_uni (&coin) < 0.5 ? -1.0f : 1.0f;
    }
  /* The outputs as signs of the BPSK real part, scored as delivered (plan
     §6). */
  float *sgn = dp_xmalloc (n_out * sizeof *sgn);
  for (size_t j = 0; j < n_out; j++)
    sgn[j] = crealf (out[j]) >= 0.0f ? 1.0f : -1.0f;

  /* The truth the outputs are aligned to. --other-data replaces it with bits
     nobody sent: the failing case of the alignment, which must refuse. */
  uint8_t *truth = dp_xmalloc ((size_t)n_sym);
  uint32_t other = 3978u + seed;
  for (long n = 0; n < n_sym; n++)
    truth[n] = has_flag (argc, argv, "--other-data")
                   ? (uint8_t)(dp_uni (&other) < 0.5)
                   : (uint8_t)(dp_air_symbol_bit (&air, 0, n) > 0);
  const pbt_rx_t rec = { out, t_out, n_out, truth,
                         (long)arg_or (argc, argv, "--pred-off", 0.0) };

  /* The lag at lock, from the first TC frame that gives one: the clean
     mapping's reference (lag_flag). Each frame is then read at its own. */
  size_t j_lock = 0;
  while (j_lock < n_out && !lock_j[j_lock])
    j_lock++;
  const long  n_lock   = j_lock < n_out ? t_out[j_lock] : n_sym;
  pbt_align_t at_lock  = { 0, 0, 0, 0, "never locked" };
  int         inv_lock = -1; /* the sense read before the declaration */
  for (size_t k = 0; k < pd.n_periods; k++)
    {
      const long p1 = (long)(pd.period_at[k] + pd.period_len[k]);
      long       a  = (long)pd.period_at[k];
      while (a < p1 && (a < n_lock || cls[a] < PBT_START))
        a++;
      if (a >= p1)
        continue;
      if (inv_lock < 0)
        {
          const long  decl = pol_j < n_out ? t_out[pol_j] : n_sym;
          pbt_align_t pre  = pbt_align (&rec, a, p1 < decl ? p1 : decl, 1);
          if (pre.ok)
            inv_lock = pre.inverted;
        }
      at_lock = pbt_align (&rec, a, p1, 1);
      if (at_lock.ok)
        break;
    }
  pbt_align_t *al = dp_xmalloc (pd.n_periods * sizeof *al);
  pbt_align_all (&rec, &pd, cls, al);

  /* The frames a receiver finds in its own decisions from the lock on, the
     first in each period by the outputs' times. A second one in a period, or
     one in none, is a false frame. */
  dp_s415_frame_hit_t *fnd     = dp_xmalloc (pd.n_periods * sizeof *fnd);
  uint8_t             *has_fnd = calloc (pd.n_periods, 1);
  uint8_t             *dec     = dp_xmalloc (n_out + 1);
  dp_syncword_state_t *opening = dp_s415_opening ();
  DP_REQUIRE (has_fnd != NULL && opening != NULL);
  for (size_t j = 0; j < n_out; j++)
    dec[j] = sgn[j] < 0.0f;
  const int find_t
      = dp_syncword_max_errors_for (opening, n_out - j_lock + 1, PBT_FIND_PFA);
  DP_REQUIRE (find_t >= 0);
  size_t n_false = 0;
  for (size_t j = j_lock, k = 0; j < n_out;)
    {
      dp_s415_frame_hit_t h;
      if (!dp_s415_find_frame (opening, dec + j, n_out - j, (uint32_t)find_t,
                               &h))
        break;
      h.at += j;
      while (k + 1 < pd.n_periods && (long)pd.period_at[k + 1] <= t_out[h.at])
        k++;
      if (has_fnd[k] || t_out[h.at] < (long)pd.period_at[k])
        n_false++;
      else
        {
          fnd[k]     = h;
          has_fnd[k] = 1;
        }
      /* A length is believed only where the check passed. */
      j = h.at
          + (h.fecf == 1 ? DP_CCSDS_415_ACQ_BITS + DP_CCSDS_415_START_BITS
                               + 8u * h.octets
                         : DP_S415_KNOWN_BITS);
    }
  /* A frame neither its own symbols nor its neighbors gave a lag is read
     where the finder put it. That place rests on the bits known beforehand,
     at PBT_FIND_PFA, and never on the check or the truth. One the finder did
     not place stays refused. */
  for (size_t k = 0; k < pd.n_periods; k++)
    if (al[k].ok == PBT_REFUSED && has_fnd[k])
      {
        long open = (long)pd.period_at[k];
        while (open < n_sym && cls[open] < PBT_ACQ)
          open++;
        al[k].ok  = PBT_FOUND;
        al[k].lag = open - (long)fnd[k].at;
      }
  const long L     = at_lock.lag;
  const int  has_L = at_lock.ok;

  const double chip_rate = dp_ccsds_415_chip_rate (fc);
  const double drift_chips
      = chip_rate * (f0 * secs + rate * secs * secs / 2.0) / fc;
  const double Pb = dp_ber_theory_ser (2, pow (10.0, esn0 / 10.0));
  const double p_sound
      = dp_ber_theory_ser (2, pow (10.0, (esn0 - PBT_SOUND_DB) / 10.0));

  /* The finder's own rates at this Es/N0, from the opening's bits: more
     errors in it than the search allows, and a repeat of it that fits
     better. The summary allows the misses these predict and no more. */
  const double find_miss
      = noiseless ? 0.0
                  : pbt_binom_upper (DP_S415_KNOWN_BITS, Pb, (size_t)find_t);
  const double find_repeat
      = dp_sync_misplace_pred (opening->marker, DP_S415_KNOWN_BITS,
                               noiseless ? 0.0 : Pb, DP_CCSDS_415_ACQ_BITS, 1);

  printf ("# harness=%s build=%s host=%s argv=\"", h_sha, b_sha, host);
  for (int i = 0; i < argc; i++)
    printf ("%s%s", i ? " " : "", argv[i]);
  printf (
      "\" fc_ghz=%.1f esn0_db=%.1f seed=%u "
      "f0_hz=%.3f rate_hz_s=%.4f frame_off=%zu start_us=%.3f noise_seed=%u "
      "noiseless=%d slip=%ld t0_s=%.6f secs=%.1f drift_chips=%.3f "
      "lag_lock=%ld has_lag=%d t_sync_s=%.4f first_n=%zu "
      "gap_kick_syms=%.4f kick_periods=%zu frame=builder n_periods=%zu "
      "no_acq=%d t_decl_s=%.4f inv_lock=%d find_false=%zu find_p_miss=%.6g\n",
      fc / 1e9, esn0, seed, f0, rate, frame_off, 1e6 * e.lag_s, 8807u + seed,
      noiseless, slip, t0, secs, drift_chips, L, has_L, t_sync, first_n,
      kick_syms, kick_periods, pd.n_periods, has_flag (argc, argv, "--no-acq"),
      t_decl, inv_lock, n_false, find_miss + find_repeat);
  printf ("frame,t_start_s,scored,reason,n_payload_bits,n_errors,"
          "n_err_complement,longest_error_run,floor_n_mapped_pb,"
          "sync_flag_frac,"
          "lag_frame,lag_flag,n_mapped,n_first_bits,n_first_errors,"
          "n_first_mapped,octets,period_len,n_acq_bits,n_acq_errors,"
          "n_acq_mapped,n_slips,slip_net,gap_drift,delivered,payload_errors,"
          "loss_bound,start_errors,pre_decl,inverted,genie_errors,tau_n,"
          "tau_sum,tau_ss,aligned,late,findable,found,found_lag,found_right,"
          "fecf\n");

  /* Accumulators for the clean mapping's assertion (--assert-clean).
   */
  size_t a_err = 0, a_flag = 0;
  /* The recovery verdicts' sums over scored frames: all delivered bits and
     errors, and the first-N subset of each. */
  size_t r_map = 0, r_err = 0, r_fmap = 0, r_ferr = 0;
  /* Slips in scored periods: the count of strobe steps other than 1, and
     their net (each step of 0 adds a symbol, each step of 2 drops one). */
  size_t r_slips = 0;
  long   r_net   = 0;
  /* Frames: scored, delivered, the delivered frames' payload bits and
     errors (as delivered, undelivered bits errors), and the
     start sequence read at each scored frame's lag: exact, within 2. */
  size_t d_sent = 0, d_deliv = 0, d_bits = 0, d_err = 0;
  size_t d_st0 = 0, d_st2 = 0;
  /* Scored frames read before the declaration, those delivered, and those
     after it that read inverted (the receiver's fault: must be 0). */
  size_t d_pre = 0, d_pre_deliv = 0, d_inv = 0;
  long   L_prev    = L;     /* the last aligned frame's lag, */
  int    L_known   = has_L; /* once there is one          */
  size_t d_unal    = 0;     /* scored frames whose alignment was refused */
  size_t d_between = 0;     /* and those read at their neighbors' lag */
  size_t d_byfind  = 0;     /* and those read where the finder put them */
  size_t d_early   = 0;     /* frames that open before the lock */
  long   late_lo = LONG_MAX, late_hi = LONG_MIN;
  size_t r_gd_n  = 0; /* scored gaps with a drift, its sum of squares, */
  double r_gd_ss = 0.0, r_gd_max = 0.0; /* and its largest magnitude */
  /* The genie over every complete frame from T0, the band pin's set: its
     errors and bits, and the moments of its in-phase sum, sign-corrected
     by the truth (v), and of its quadrature sum. */
  size_t ge_err = 0, ge_n = 0;
  /* The finder's frames, over those whose opening comes after the lock:
     found at their own place, missed, found elsewhere, and of those at
     their own place the ones whose FECF failed. Then, over the frames read
     at their neighbors' lag, those it found and those it found there. */
  size_t                  w_right = 0, w_miss = 0, w_off = 0, w_fecf = 0;
  size_t                  w_btw = 0, w_btw_same = 0;
  dp_frame_meter_state_t *fer = dp_frame_meter_create (0, 0.0);
  DP_REQUIRE (fer != NULL);
  /* The timing-error meter over the trial (docs/design/payload-ber-genie.md
     section 3): strobes, their sum and sum of squares. */
  size_t tm_n  = 0;
  double tm_s1 = 0.0, tm_s2 = 0.0;
  double ge_s1 = 0.0, ge_s2 = 0.0, ge_q2 = 0.0;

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

      /* The outputs delivered while the frame was on the air, and the lock
         flag's fraction over them. */
      const size_t lf_j0  = pbt_output_at (&rec, p0);
      const size_t lf_j1  = pbt_output_at (&rec, p1);
      const size_t out_n  = lf_j1 - lf_j0;
      size_t       lock_n = 0;
      for (size_t j = lf_j0; j < lf_j1; j++)
        lock_n += lock_j[j];
      const pbt_align_t fa        = al[k];
      const long        lag_frame = fa.lag;
      const int         lag_flag  = fa.ok && L_known && lag_frame != L_prev;
      /* The output sign for truth symbol n at the frame's lag; 0: none. */
/* The bit an output's sign decides, under the library's 1 - 2b (the
   convention of dp_bin_to_nrz): negative is bit 1. Every
   sequence the trial scores reads its bits through this one mapping. */
#define PBT_BIT_OF(x) ((x) < 0.0f)
#define PBT_SIGN(n)                                                           \
  (fa.ok && (n) - lag_frame >= 0 && (size_t)((n) - lag_frame) < n_out         \
       ? sgn[(n) - lag_frame]                                                 \
       : 0.0f)
      /* The period's TC-frame symbols, and what the receiver mapped to them;
         its acquisition sequence's beside them. */
      size_t n_pb = 0, n_err = 0, n_map = 0, run = 0, run_max = 0;
      size_t f_pb = 0, f_err = 0, f_map = 0; /* the first N TC symbols */
      size_t q_pb = 0, q_err = 0, q_map = 0; /* the acquisition sequence */
      size_t g_pb = 0, g_err = 0, g_map = 0; /* the start sequence */
      size_t g_j0 = SIZE_MAX; /* the start sequence's first output */
      /* The genie's errors over the TC frame: every symbol, delivered or
         not, decided by dp_mpsk_bpsk_bit() on its in-phase sum. */
      size_t genie_e = 0;
      for (long n = p0; n < p1 && n < n_sym; n++)
        if (cls[n] == PBT_TC)
          genie_e += dp_mpsk_bpsk_bit (gy[n])
                     != (dp_air_symbol_bit (&air, 0, n) > 0);
      for (long n = p0; n < p1 && n < n_sym; n++)
        {
          if (cls[n] == PBT_ACQ)
            {
              q_pb++;
              if (PBT_SIGN (n) != 0.0f)
                {
                  q_map++;
                  q_err += (dp_air_symbol_bit (&air, 0, n) > 0)
                           != PBT_BIT_OF (PBT_SIGN (n));
                }
            }
          if (cls[n] == PBT_START)
            {
              g_pb++;
              if (PBT_SIGN (n) != 0.0f)
                {
                  if (g_j0 == SIZE_MAX)
                    g_j0 = (size_t)(n - lag_frame);
                  g_map++;
                  g_err += (dp_air_symbol_bit (&air, 0, n) > 0)
                           != PBT_BIT_OF (PBT_SIGN (n));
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
          if (PBT_SIGN (n) == 0.0f)
            {
              run = 0; /* no output for this symbol */
              continue;
            }
          n_map++;
          f_map += first;
          const int bit = dp_air_symbol_bit (&air, 0, n) > 0;
          const int got = PBT_BIT_OF (PBT_SIGN (n));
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
      else if (out_n == 0)
        {
          scored = 0;
          reason = "no_output";
        }
      else if (!fa.ok)
        reason = "unaligned";

#undef PBT_SIGN
#undef PBT_BIT_OF
      /* Placed: the payload, its undelivered bits errors, within its own
         k(n). The receiver resolves its own polarity (the code-only
         reference, which declares in a period's gap), so a frame whose
         start sequence is read after the declaration is read as delivered:
         inverted, it is lost, and `inverted` says so. One whose start
         sequence is read before it (or in a trial that never declares) is
         read in either polarity, as a deframer searching for its marker in
         both until polarity is known would: `pre_decl`. With no start
         sequence delivered, the frame's first output decides. */
      const size_t j_dec    = g_j0 != SIZE_MAX ? g_j0 : lf_j0;
      const int    pre_decl = out_n > 0 && j_dec < pol_j;
      const size_t e_up     = n_err + (n_pb - n_map);
      const size_t e_inv    = (n_map - n_err) + (n_pb - n_map);
      const size_t e_o      = pre_decl && e_inv < e_up ? e_inv : e_up;
      double       ub_n;
      const size_t k_n
          = n_pb ? pbt_loss_bound (n_pb, p_sound, PBT_FALSE_LOSS, &ub_n) : 0;
      const int    placed   = n_pb > 0 && e_o <= k_n;
      const int    inverted = scored && !pre_decl && !placed && e_inv <= k_n;
      const size_t g_o      = pre_decl && e_inv < e_up
                                  ? (g_map - g_err) + (g_pb - g_map)
                                  : g_err + (g_pb - g_map);
      if (fa.ok)
        {
          L_prev  = lag_frame;
          L_known = 1;
          if (fa.ok == PBT_DETECTED && fa.late < late_lo)
            late_lo = fa.late;
          if (fa.ok == PBT_DETECTED && fa.late > late_hi)
            late_hi = fa.late;
        }
      /* The finder's place against the truth: this frame's own lag where it
         was detected, and otherwise the frame's bits, which read about one
         half wrong anywhere else. */
      long open = p0;
      while (open < p1 && open < n_sym && cls[open] < PBT_ACQ)
        open++;
      /* A receiver finds a frame by its opening. One that opens before the
         lock can never be delivered, however well the rest of it reads: it
         is lost, and lost before sync, since it starts before it too. */
      const int  early       = scored && open < n_lock;
      const int  findable    = scored && out_n > 0 && !early;
      const int  found       = findable && has_fnd[k];
      const long found_lag   = found ? open - (long)fnd[k].at : 0;
      int        found_right = 0;
      if (found && fa.ok == PBT_DETECTED)
        found_right = found_lag == lag_frame;
      else if (found)
        {
          size_t wrong = 0;
          for (long n = open; n < p1 && n < n_sym; n++)
            if (cls[n] == PBT_TC)
              {
                const long j = n - found_lag;
                wrong += j < 0 || (size_t)j >= n_out
                         || (dec[j] ^ fnd[k].inverted) != truth[n];
              }
          found_right = n_pb > 0 && wrong <= k_n;
        }
      /* A frame no receiver would have found is lost, however well its bits
         read at the place the truth gives. */
      const int deliv
          = scored && placed && !early && !(findable && !found_right);
      const int fecf = found ? fnd[k].fecf == 1 : 0;
      if (findable)
        {
          /* A frame at the wrong place is an error whatever its check says. */
          dp_frame_meter_add (fer, found, found_right && fecf);
          w_right += found_right;
          w_miss += !found;
          w_off += found && !found_right;
          w_fecf += found_right && !fecf;
          if (fa.ok == PBT_BETWEEN)
            {
              w_btw++;
              w_btw_same += found && found_lag == lag_frame;
            }
          if (!found || !found_right)
            fprintf (stderr,
                     "%s: seed %u period %ld t_start %.3f s, %zu bits, "
                     "found lag %ld, detected lag %ld (%d)\n",
                     found ? "misplaced" : "missed", seed, k, t_start, n_pb,
                     found_lag, lag_frame, fa.ok);
        }
      const double frac    = out_n ? (double)lock_n / (double)out_n : NAN;
      size_t       n_slips = 0;
      long         net     = 0;
      for (size_t j = 0; j < sb.n; j++)
        if (st_sym[j] >= p0 && st_sym[j] < p1 && st_dq[j] != 1)
          {
            n_slips++;
            net += 1 - st_dq[j];
          }
      /* The gap's drift: how far the strobe moves against the symbols
         across the period's code-only gap, in symbols, from its first
         gap strobe to its last: the truth phase's advance less the strobes
         emitted between. The gap has no transition, so this is what the
         loop carries across it: its rate estimate's error and the symbol
         clock's own motion over the gap, plus the kick when there is one.
         A slip inside the gap adds its whole symbol. */
      long j_gs = -1, j_ge = -1;
      for (size_t j = 0; j < sb.n; j++)
        if (st_sym[j] >= p0 && st_sym[j] < p1 && st_sym[j] < n_sym
            && cls[st_sym[j]] == PBT_GAP)
          {
            if (j_gs < 0)
              j_gs = (long)j;
            j_ge = (long)j;
          }
      const double gap_drift
          = j_gs < 0 ? NAN : st_ph[j_ge] - st_ph[j_gs] - (double)(j_ge - j_gs);
      /* The timing error (docs/design/payload-ber-genie.md section 3): each
         strobe's place within its transmitted symbol less one half, in
         symbols, read in the TC frame's and the acquisition sequence's
         symbols, where the data turns, of a scored frame that starts after
         the trial's sync. The gap has no transition to steer on, and
         gap_drift reads it. */
      size_t tau_n  = 0;
      double tau_s1 = 0.0, tau_s2 = 0.0;
      if (scored && !(t_start < t_sync))
        for (size_t j = 0; j < sb.n; j++)
          if (st_sym[j] >= p0 && st_sym[j] < p1 && st_sym[j] < n_sym
              && (cls[st_sym[j]] == PBT_TC || cls[st_sym[j]] == PBT_ACQ))
            {
              const double tau = st_ph[j] - floor (st_ph[j]) - 0.5;
              tau_n++;
              tau_s1 += tau;
              tau_s2 += tau * tau;
            }
      if (scored && !fa.ok)
        fprintf (stderr,
                 "unaligned: seed %u period %ld t_start %.3f s, %zu bits: "
                 "%s\n",
                 seed, k, t_start, n_pb, fa.why);
      else if (scored && !placed)
        fprintf (
            stderr,
            "lost: seed %u period %ld t_start %.3f s, lag %ld (moved %d), "
            "%zu errors of %zu bits (bound %zu), slips %zu (net %+ld)\n",
            seed, k, t_start, lag_frame, lag_flag, e_o, n_pb, k_n, n_slips,
            net);
      if (isfinite (t_end) && t_end <= secs + 1e-9 && t_start >= t0)
        for (long n = p0; n < p1 && n < n_sym; n++)
          if (cls[n] == PBT_TC)
            {
              const int    bit = dp_air_symbol_bit (&air, 0, n) > 0;
              const double v   = bit ? -gy[n] : gy[n];
              ge_err += dp_mpsk_bpsk_bit (gy[n]) != bit;
              ge_n++;
              ge_s1 += v;
              ge_s2 += v * v;
              ge_q2 += gq[n] * gq[n];
            }
      if (scored)
        {
          if (isfinite (gap_drift))
            {
              r_gd_n++;
              r_gd_ss += gap_drift * gap_drift;
              if (fabs (gap_drift) > r_gd_max)
                r_gd_max = fabs (gap_drift);
            }
          d_sent++;
          d_unal += !fa.ok;
          d_between += fa.ok == PBT_BETWEEN;
          d_byfind += fa.ok == PBT_FOUND;
          d_early += early;
          d_deliv += deliv;
          tm_n += tau_n;
          tm_s1 += tau_s1;
          tm_s2 += tau_s2;
          d_pre += pre_decl;
          d_pre_deliv += pre_decl && deliv;
          d_inv += inverted;
          if (deliv)
            {
              d_bits += n_pb;
              d_err += e_o;
            }
          d_st0 += fa.ok && g_o == 0;
          d_st2 += fa.ok && g_o <= 2;
          r_slips += n_slips;
          r_net += net;
          a_err += n_err;
          a_flag += lag_flag;
          r_map += n_map;
          r_err += n_err;
          r_fmap += f_map;
          r_ferr += f_err;
        }
      printf (
          "%ld,%.6f,%d,%s,%zu,%zu,%zu,%zu,%.6g,%.4f,%ld,%d,%zu,%zu,%zu,"
          "%zu,%zu,%zu,%zu,%zu,%zu,%zu,%ld,%.4f,%d,%zu,%zu,%zu,%d,%d,%zu,%zu,"
          "%.9g,%.9g,%d,%ld,%d,%d,%ld,%d,%d\n",
          k, t_start, scored, reason, n_pb, n_err, n_map - n_err, run_max,
          (double)n_map * Pb, frac, lag_frame, lag_flag, n_map, f_pb, f_err,
          f_map, pd.octets[k], pd.period_len[k], q_pb, q_err, q_map, n_slips,
          net, gap_drift, deliv, e_o, k_n, g_o, pre_decl, inverted, genie_e,
          tau_n, tau_s1, tau_s2, fa.ok, fa.late, findable, found, found_lag,
          found_right, fecf);
      if (s1 == UINT64_MAX)
        break;
    }

  /* The clean mapping's gate (plan §4): zero errors and no scored frame's
     lag moved. A slip's gate is --assert-lost, below. */
  int fail = 0;
  if (has_flag (argc, argv, "--assert-clean") && (a_err || a_flag || d_unal))
    {
      fprintf (stderr,
               "ASSERT clean: errors=%zu flagged=%zu "
               "unaligned=%zu\n",
               a_err, a_flag, d_unal);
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
  const int verdict = r_slips                                ? 3
                      : !(p_rest <= p_sound)                 ? 2
                      : !(p_first <= PBT_POS_RATIO * p_rest) ? 1
                                                             : 0;
  fprintf (stderr,
           "verdict %s: slips %zu (net %+ld), first-%zu %.4g, rest %.4g "
           "(sound under %.4g)\n",
           pbt_verdicts[verdict], r_slips, r_net, first_n, p_first, p_rest,
           p_sound);
  /* The frames delivered (plan §3): the owner's "sync word found, payload
     extracted", at the frame's own lag. The start sequence read there is
     set beside what its 16 bits give at the delivered frames' own error
     rate p: exact on (1 - p)^16 of frames, within 2 on the binomial's
     first three terms. A shortfall against that is the receiver's. */
  const double p_d = d_bits ? (double)d_err / (double)d_bits : NAN;
  double       b2 = 0.0, b0 = 0.0, c = 1.0;
  for (unsigned e = 0; e <= 2u; e++)
    {
      const double t
          = c * pow (p_d, (double)e)
            * pow (1.0 - p_d, (double)(DP_CCSDS_415_START_BITS - e));
      b0 += e == 0 ? t : 0.0;
      b2 += t;
      c = c * (double)(DP_CCSDS_415_START_BITS - e) / (double)(e + 1u);
    }
  fprintf (stderr,
           "frames: sent %zu, delivered %zu, lost %zu (%zu opened before the "
           "lock), ber over delivered %.4g; start sequence exact %zu (expect "
           "%.1f), within 2 %zu "
           "(expect %.1f)\n",
           d_sent, d_deliv, d_sent - d_deliv, d_early, p_d, d_st0,
           b0 * (double)d_sent, d_st2, b2 * (double)d_sent);
  fprintf (stderr,
           "alignment: %zu of %zu frames unaligned, %zu read at their "
           "neighbors' lag, %zu where the finder put them; the rest %ld to "
           "%ld symbols behind their outputs' times\n",
           d_unal, d_sent, d_between, d_byfind,
           late_lo > late_hi ? 0L : late_lo, late_lo > late_hi ? 0L : late_hi);
  fprintf (stderr,
           "polarity: declared at %.3f s (T0 %.3f s); pre-declaration frames "
           "%zu, %zu delivered; inverted after the declaration %zu\n",
           t_decl, t0, d_pre, d_pre_deliv, d_inv);
  {
    const dp_ber_interval_t r = dp_frame_meter_fer (fer);
    fprintf (stderr,
             "finder: %zu frames after the lock, %zu found in place, %zu "
             "missed, %zu misplaced, %zu false; FECF failed on %zu of those "
             "in place; frame error rate %.4g (%.4g to %.4g); %zu of %zu "
             "read at their neighbors' lag found there; %d errors of %u bits "
             "allowed, a false opening %.0e a record, a wrong repeat %.1e a "
             "frame\n",
             fer->frames, w_right, w_miss, w_off, n_false, w_fecf, r.p_hat,
             r.lo, r.hi, w_btw_same, w_btw, find_t, DP_S415_KNOWN_BITS,
             PBT_FIND_PFA, find_repeat);
  }
  {
    const struct
    {
      const char *name;
      size_t      n;
    } want[] = { { "--assert-found", w_right },
                 { "--assert-missed", w_miss },
                 { "--assert-misplaced", w_off + n_false },
                 { "--assert-fecf-failed", w_fecf },
                 { "--assert-by-finder", d_byfind },
                 { "--assert-early", d_early } };
    for (size_t w = 0; w < sizeof want / sizeof want[0]; w++)
      for (int i = 1; i + 1 < argc; i++)
        if (strcmp (argv[i], want[w].name) == 0
            && strtoul (argv[i + 1], NULL, 10) != want[w].n)
          {
            fprintf (stderr, "ASSERT %s: %s, read %zu\n", want[w].name + 9,
                     argv[i + 1], want[w].n);
            fail = 1;
          }
  }
  /* The per-frame bound at this trial's Es/N0 for the shortest and the
     longest TC frame: n, k(n) and both tails (PBT_FALSE_LOSS says why). */
  for (int e = 0; e < 2; e++)
    {
      const size_t n_tc
          = DP_CCSDS_415_HEADER_BITS
            + 8u * (e ? DP_CCSDS_415_DATA_MAX : DP_CCSDS_415_DATA_MIN)
            + 16u; /* the FECF */
      double       up;
      const size_t kb = pbt_loss_bound (n_tc, p_sound, PBT_FALSE_LOSS, &up);
      fprintf (stderr,
               "frame bound: n %zu, k(n) %zu; false loss %.2g at %.4g, "
               "missed loss %.2g at 0.5\n",
               n_tc, kb, up, p_sound, pbt_binom_lower_half (n_tc, kb));
    }
  /* --assert-lost N: scored frames not delivered. Its pins are a slip in
     the gap (every frame delivered) and a slip mid-payload (that frame
     lost, the rest delivered). */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-lost") == 0
        && d_sent - d_deliv != (size_t)strtoul (argv[i + 1], NULL, 10))
      {
        fprintf (stderr, "ASSERT lost: %s, read %zu of %zu\n", argv[i + 1],
                 d_sent - d_deliv, d_sent);
        fail = 1;
      }
  /* --assert-unaligned N: scored frames whose alignment was refused. They
     are among the lost and in no error rate. */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-unaligned") == 0
        && d_unal != (size_t)strtoul (argv[i + 1], NULL, 10))
      {
        fprintf (stderr, "ASSERT unaligned: %s, read %zu\n", argv[i + 1],
                 d_unal);
        fail = 1;
      }
  /* --assert-between N: scored frames read at their neighbors' lag, the
     premise of the pin on that rule. */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-between") == 0
        && d_between != (size_t)strtoul (argv[i + 1], NULL, 10))
      {
        fprintf (stderr, "ASSERT between: %s, read %zu\n", argv[i + 1],
                 d_between);
        fail = 1;
      }
  /* --assert-pre-decl N: scored frames read before the declaration, the
     premise of the pin on a trial that declares after T0. */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-pre-decl") == 0
        && d_pre != (size_t)strtoul (argv[i + 1], NULL, 10))
      {
        fprintf (stderr, "ASSERT pre-decl: %s, read %zu\n", argv[i + 1],
                 d_pre);
        fail = 1;
      }
  /* --assert-inverted-at-lock: the premise of the pin on a trial whose
     outputs start inverted, so the pin cannot pass on a trial that no
     longer does. */
  if (has_flag (argc, argv, "--assert-inverted-at-lock") && inv_lock != 1)
    {
      fprintf (stderr, "ASSERT inverted at lock: read %d\n", inv_lock);
      fail = 1;
    }
  fprintf (stderr, "gap drift: rms %.4g, max %.4g symbol over %zu gaps\n",
           r_gd_n ? sqrt (r_gd_ss / (double)r_gd_n) : NAN, r_gd_max, r_gd_n);
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-verdict") == 0
        && strcmp (argv[i + 1], pbt_verdicts[verdict]) != 0)
      {
        fprintf (stderr, "ASSERT verdict: %s, read %s\n", argv[i + 1],
                 pbt_verdicts[verdict]);
        fail = 1;
      }
  /* --assert-not-recovered: the recovery gate's failing case, degraded or
     slipped. Destroyed is refused: it is what a trial that scored nothing
     reads, or a link gone for another reason. */
  if (has_flag (argc, argv, "--assert-not-recovered") && verdict != 1
      && verdict != 3)
    {
      fprintf (stderr, "ASSERT not recovered: read %s\n",
               pbt_verdicts[verdict]);
      fail = 1;
    }
  /* --assert-slips N: the trace's slip count in scored periods. Its pin is
     a forced slip (--gap-kick 1 --kick-periods 1) reading as one, and the
     same trial undisturbed reading none. */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-slips") == 0
        && r_slips != (size_t)strtoul (argv[i + 1], NULL, 10))
      {
        fprintf (stderr, "ASSERT slips: %s, read %zu\n", argv[i + 1], r_slips);
        fail = 1;
      }
  fprintf (stderr, "first-%zu %.4g rest %.4g\n", first_n, p_first, p_rest);
  /* The meter's report: the bias (the mean) and the spread about it. */
  {
    const double m = tm_n ? tm_s1 / (double)tm_n : NAN;
    fprintf (stderr,
             "timing: %zu strobes after sync, bias %.5f symbol, sd %.5f "
             "symbol\n",
             tm_n, m, tm_n ? sqrt (tm_s2 / (double)tm_n - m * m) : NAN);
    /* --assert-timing-rms R: the strobes' rms about mid-symbol under R
       symbol, the meter's zero. Noiseless, the loop's own jitter is
       0.0005 symbol and its bias under 0.0007 (seeds 980000-980007, 5 s),
       so 0.002 holds it. What it refuses: an on-time reference off by one
       bank sample, 1/8 symbol, or the half not taken off (0.5). */
    for (int i = 1; i + 1 < argc; i++)
      if (strcmp (argv[i], "--assert-timing-rms") == 0)
        {
          const double r   = strtod (argv[i + 1], NULL);
          const double rms = tm_n ? sqrt (tm_s2 / (double)tm_n) : NAN;
          if (!(rms < r))
            {
              fprintf (stderr,
                       "ASSERT timing rms: under %g, read %.5f over "
                       "%zu strobes\n",
                       r, rms, tm_n);
              fail = 1;
            }
        }
  }
  /* The genie's report (docs/design/payload-ber-genie.md), over every
     complete frame from T0: its errors against theory; rho, the band's
     correlation, its mean sum over the ideal one (amplitude times samples
     a symbol); the quadrature's rms over the mean; and the loss its mean
     and spread imply, mean^2 / (2 sd^2) against Es/N0, with sigma by the
     delta method on its own n and R = mean^2 / sd^2:
     (10 / ln 10) sqrt (4 / (n R) + 2 / n). */
  const double ge_m    = ge_n ? ge_s1 / (double)ge_n : NAN;
  const double ge_var  = ge_n ? ge_s2 / (double)ge_n - ge_m * ge_m : NAN;
  const double ge_R    = ge_m * ge_m / ge_var;
  const double ge_loss = esn0 - 10.0 * log10 (ge_R / 2.0);
  const double ge_sigma
      = 10.0 / log (10.0)
        * sqrt (4.0 / ((double)ge_n * ge_R) + 2.0 / (double)ge_n);
  const double ge_rho
      = ge_m / ((double)air.amp[0] * DP_CCSDS_415_FS / DP_CCSDS_415_SYM);
  const double ge_qr = ge_n ? sqrt (ge_q2 / (double)ge_n) / ge_m : NAN;
  fprintf (stderr,
           "genie: %zu errors of %zu bits (theory %.4g); rho %.6f, "
           "quadrature %.3g of the mean; loss %.3f dB, sigma %.3f dB "
           "(n %zu, R %.4g)\n",
           ge_err, ge_n, Pb, ge_rho, ge_qr, ge_loss, ge_sigma, ge_n, ge_R);
  /* --assert-genie-clean: noiseless, every decision right and the
     quadrature's rms under PBT_GENIE_TOL of the mean: the truth's chip and
     carrier are the air's. */
  if (has_flag (argc, argv, "--assert-genie-clean")
      && !(ge_n > 0 && ge_err == 0 && ge_qr < PBT_GENIE_TOL))
    {
      fprintf (stderr,
               "ASSERT genie clean: %zu errors of %zu, quadrature "
               "%.3g\n",
               ge_err, ge_n, ge_qr);
      fail = 1;
    }
  /* --assert-genie-loss L: the loss within 3 sigma of L, the band's own,
     20 log10 (1 / rho) from the seed's noiseless run: the air's noise is at
     its stated Es/N0 behind the band. Sigma is the statistic's spread if
     that holds, at the R it predicts, R0 = 2 10^((Es/N0 - L) / 10), not at
     the R read: a broken genie reads R near 0, where the delta method's
     sigma grows without bound and would pass anything. */
  for (int i = 1; i + 1 < argc; i++)
    if (strcmp (argv[i], "--assert-genie-loss") == 0)
      {
        const double L  = strtod (argv[i + 1], NULL);
        const double R0 = 2.0 * pow (10.0, (esn0 - L) / 10.0);
        const double s0
            = 10.0 / log (10.0)
              * sqrt (4.0 / ((double)ge_n * R0) + 2.0 / (double)ge_n);
        fprintf (stderr,
                 "genie loss: %.3f dB against %.3f, 3 sigma %.3f "
                 "(n %zu, R0 %.4g)\n",
                 ge_loss, L, 3.0 * s0, ge_n, R0);
        if (!(ge_n > 0 && fabs (ge_loss - L) <= 3.0 * s0))
          {
            fprintf (stderr, "ASSERT genie loss\n");
            fail = 1;
          }
      }
  /* --genie-check: the interpolated genie against the per-sample one, on
     every symbol the run sent: one decision, and the sums within
     PBT_GENIE_TOL of the mean sum. */
  if (genie_check)
    {
      size_t diff = 0, nn = 0;
      double dmax = 0.0;
      for (long n = 0; n < n_sym; n++)
        if (gy_x[n] != 0.0)
          {
            nn++;
            diff += dp_mpsk_bpsk_bit (gy[n]) != dp_mpsk_bpsk_bit (gy_x[n]);
            const double d
                = fmax (fabs (gy[n] - gy_x[n]), fabs (gq[n] - gq_x[n]));
            dmax = fmax (dmax, d);
          }
      fprintf (stderr,
               "genie check: %zu symbols, %zu decisions differ, "
               "largest sum difference %.3g of the mean\n",
               nn, diff, dmax / ge_m);
      if (!(nn > 0 && diff == 0 && dmax / ge_m < PBT_GENIE_TOL))
        {
          fprintf (stderr, "ASSERT genie check\n");
          fail = 1;
        }
    }
  fprintf (stderr,
           "trial seed=%u fc=%.1f esn0=%.1f lag=%ld sync=%.3f "
           "outputs=%zu\n",
           seed, fc / 1e9, esn0, L, t_sync, n_out);
  if (trace)
    fclose (trace);
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (tlm);
  free (recs);
  free (st_sym);
  free (st_dq);
  free (st_ph);
  free (al);
  free (fnd);
  free (has_fnd);
  free (dec);
  dp_syncword_destroy (opening);
  dp_frame_meter_destroy (fer);
  dp_air_free (&air);
  dp_s415_draw_free (&pd);
  free (cls);
  free (gy);
  free (gq);
  free (gy_x);
  free (gq_x);
  free (x);
  free (out);
  free (lock_j);
  free (t_out);
  free (truth);
  free (sgn);
  return fail;
}
