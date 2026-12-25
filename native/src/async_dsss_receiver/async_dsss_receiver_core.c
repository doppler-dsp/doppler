#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/correlation/correlation_core.h"
#include "doppler/correlator/correlator_private.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dp_parallel.h"
#include "doppler/dsss_receiver/sym_hold_private.h"
#include "doppler/lock_combine/lock_combine_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_private.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/util/util_core.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static size_t adr_chain_bound (const dp_async_dsss_receiver_state_t *s,
                               size_t                                x_len);

/* Defined below, beside the refine chain that uses it. */
static dp_carrier_acq_state_t *
adr_new_carrier_acq (const dp_async_dsss_receiver_state_t *s,
                     double                                target_rate);

/* The tracker's symbol period in Dll partials: `segments` partials a code
   period, chip_rate / code_len periods a second, symbol_rate symbols. One
   formula for the build site that sets the period and the checks that
   vouch for it. */
static double
adr_partials_per_symbol (size_t segments, double chip_rate, size_t code_len,
                         double symbol_rate)
{
  return (double)segments * chip_rate / ((double)code_len * symbol_rate);
}

/* Whether a tracker chain at `segments` partials and `sps` samples a symbol
   can be built. Its Dll's arguments are inside dp_dll_params_ok(). sps >= 2,
   since sps = 1 carries no m_out (dsss_receiver_core.c, gh-782). The symbol
   is no faster than a chip, and at most 2^20 partials long at ANY segments:
   that keeps the chain's resampling ratio, sps over the partials, in
   [sps / 2^20, sps * code_len / segments], where a tiny symbol rate had
   underflowed it to 0 and a huge one sized the scratch at ~4e12 samples, both
   aborting. Under 2 partials the tracker keeps per-partial looks; any longer
   period the Dll's aid takes. create() and configure_chain_raw() both refuse
   outside it, so the chain built mid-stream under dp_xnn never meets a
   refusal (doppler#2103). */
static int
adr_track_chain_ok (size_t code_len, double chip_rate, double symbol_rate,
                    size_t segments, size_t sps, double spc)
{
  const double partials
      = adr_partials_per_symbol (segments, chip_rate, code_len, symbol_rate);
  return sps >= 2
         /* the Dll's samples a chip, not the SymbolSync's sps a symbol */
         && dp_dll_params_ok (code_len, spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
                              DP_ASYNC_DSSS_RX_DLL_ZETA,
                              DP_ASYNC_DSSS_RX_DLL_SPACING, segments)
         && symbol_rate <= chip_rate && partials <= DP_DLL_AID_MAX_PERIOD
         && (segments < 2 || partials < 2.0
             || (dp_dll_symbol_period_ok (segments, partials)
                 /* set_symbol_period() also refuses a bandwidth whose gains
                    overflow at the period's interval: the same check here,
                    so the hand-off's set can never be refused (#2103). */
                 && dp_loop_filter_params_ok (DP_ASYNC_DSSS_RX_DLL_BN,
                                              DP_ASYNC_DSSS_RX_DLL_ZETA,
                                              partials / (double)segments)));
}

/* MpskReceiver's terminal outputs per symbol (`m_out`) for a chain at
   `sps`: the one rule, dp_mpsk_rx_derive_m_out() (mpsk_rx_loops.h), on the
   complex face's inclusive bound, as DsssReceiver and MpskReceiver itself
   derive it. Even, in [2, 8], since create() refuses sps < 2. */
static int
adr_m_out (size_t sps)
{
  return (int)dp_mpsk_rx_derive_m_out ((double)sps, 0);
}

/* Samples the release clock may reach: the confirm interval, and before the
 * track's first lock the symbols the symbol lock needs to declare as well.
 * Until then a flag that is down says nothing: a confirm interval shorter
 * than that would release every signal before it could lock. */
static uint64_t
adr_release_limit (const dp_async_dsss_receiver_state_t *s)
{
  const double rise = s->had_lock
                          ? 0.0
                          : (double)(s->sym_up * s->sym_blk) * s->chip_rate
                                * s->spc / s->symbol_rate;
  return s->lost_confirm_samples + (uint64_t)ceil (rise);
}

/* Start the timing rate's hold again, with every fresh track chain. */
static void
adr_reset_lock (dp_async_dsss_receiver_state_t *s)
{
  s->settle_run  = 0;
  s->settle_sign = 0;
  s->settled     = 0;
}

int
dp_async_dsss_receiver_settle_rule (double bn, double zeta, size_t window,
                                    double *max_rate, uint32_t *transitions)
{
  if (!(bn > 0.0 && isfinite (bn)) || !(zeta > 0.0 && isfinite (zeta)))
    return DP_ERR_INVALID;
  /* The four measured numbers are DP_ADR_SETTLE_* (private header), which says
     what prints them. 3.72 is the one-sided normal quantile of 1e-4: one
     window in 10,000 slips at the rate returned. */
  const double room = 0.5
                      - 3.72
                            * sqrt (DP_ADR_SETTLE_JITTER * bn
                                    + DP_ADR_SETTLE_SCATTER * DP_ADR_SETTLE_SCATTER);
  if (!(room > 0.0))
    return DP_ERR_INVALID;
  const double r
      = room / ((double)window + (DP_ADR_SETTLE_OPEN + DP_ADR_SETTLE_SHIFT) / bn);
  const double wn = 2.0 * bn / (zeta + 1.0 / (4.0 * zeta));
  /* From half a symbol off to the error a rate of r has made by itself;
     half the symbols of random data carry a transition. */
  const double k = 0.5 * log (0.5 * bn / (DP_ADR_SETTLE_OPEN * r)) / (zeta * wn);
  *max_rate      = r;
  *transitions   = k > 1.0 ? (uint32_t)ceil (k) : 1u;
  return DP_OK;
}

/* Size the hold for the window configured, and start it again. */
static void
adr_size_settle (dp_async_dsss_receiver_state_t *s)
{
  if (dp_async_dsss_receiver_settle_rule (DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING,
                                          DP_ASYNC_DSSS_RX_DEMOD_ZETA, s->ref_win,
                                          &s->settle_rate, &s->settle_need)
      != DP_OK)
    abort (); /* two constants the rule accepts */
  s->settle_run = 0;
  s->settled    = 0;
}

/* Has the timing loop's rate settled, over the symbols one code period gave.
 * A symbol with no transition corrects nothing, so it does not count; a rate
 * out of bounds starts the count again. Once settled it stays so until the
 * timing lock drops or a coast begins. In a coast the timing loop runs on
 * noise, which moves its rate, and its lock takes longer to say so than the
 * flags that start the coast: so nothing counts there, and a signal that
 * returns settles anew. */
static void
adr_settle (dp_async_dsss_receiver_state_t *s, const float _Complex *y,
            size_t n)
{
  const dp_ratesync_loop_t *t  = &s->rx->l.timing;
  const int              ok = fabs (t->lf.integ) <= s->settle_rate;
  const int              on = t->lock.locked && !s->car_coasting;
  if (!on)
    s->settle_run = 0, s->settled = 0;
  else if (!ok)
    s->settle_run = 0;
  for (size_t i = 0; i < n; i++)
    {
      const int sign = crealf (y[i]) < 0.0f ? -1 : 1;
      if (on && ok && s->settle_sign && sign != s->settle_sign
          && s->settle_run < s->settle_need)
        s->settle_run++;
      s->settle_sign = sign;
    }
  if (s->settle_run >= s->settle_need)
    s->settled = 1;
}

/* The five flags' one answer: four tests, because `symbol_locked` and
 * `demod_carrier_locked` are the demodulator's one. */
static int
adr_all_locked (const dp_async_dsss_receiver_state_t *s)
{
  if (s->state != DP_ASYNC_DSSS_RX_TRACKING || !s->rx || !s->settled)
    return 0;
  const dp_lock_flag_t f[] = { { &s->dll->lock, 0.0 },
                               { (dp_lockdet_state_t *)&s->car.lockdet, 0.0 },
                               { &s->rx->l.car_lock, 0.0 },
                               { &s->rx->l.timing.lock, 0.0 } };
  return dp_lock_combine (f, sizeof f / sizeof f[0], NULL);
}

/* The code phase the live chain starts from: the seed's, advanced by the
 * clock dilation the Doppler implies over the refine (samples_consumed_refine
 * samples). Off when carrier_freq_hz == 0: no carrier, no dilation. The one
 * formula the hand-off uses, for the refined value and the seed fallback. */
static double
adr_handover_phase (const dp_async_dsss_receiver_state_t *state,
                    double doppler_hz_est, uint64_t samples_consumed_refine)
{
  /* The nominal advance over the refine first: zero mod code_len when the
     refine consumed whole periods of a whole-sample period (the integer
     case, exactly as before), and the leftover fraction of a period when a
     period is not a whole number of samples. */
  const double chips_elapsed = (double)samples_consumed_refine / state->spc;
  /* Reduced first, so whole periods give exactly 0.0 and the seed passes
     through bit for bit. */
  double phase = dp_fmod_pos (
      state->seed_chip_phase
          + dp_fmod_pos (chips_elapsed, (double)state->code_len),
      (double)state->code_len);
  if (state->carrier_freq_hz > 0.0)
    {
      double dilation = doppler_hz_est / state->carrier_freq_hz;
      phase           = dp_fmod_pos (phase + dilation * chips_elapsed,
                                     (double)state->code_len);
    }
  return phase;
}

/* A tracking receiver's code phase at the stream's next sample. The Dll's
 * own phase is at the next sample IT runs, and the live chain runs whole
 * tsamps-sample periods, carrying the rest (car_carry_buf), so the stream's
 * next sample is car_carry_len past it. Fed whole periods (as the pool
 * feeds it) at a whole-sample period the carry is 0; at a fractional period
 * it is a constant remainder, up to a whole period -- at 2.2 samples a chip,
 * 2,140 samples, which read ~50 chips off and let the pool's search re-seed
 * every held signal (#3063) -- and fed arbitrary blocks it is anything.
 * Carried at the rate the code NCO runs, the loop's rate plus the carrier
 * aid (dll_core.h: code_rate excludes the aid). */
static double
adr_live_chip_phase (const dp_async_dsss_receiver_state_t *s)
{
  const double ahead = (double)s->car_carry_len / s->spc
                       * (dp_dll_get_code_rate (s->dll) + s->dll->rate_aid);
  return dp_fmod_pos (dp_dll_get_code_phase (s->dll) + ahead,
                      (double)s->code_len);
}

/* Every state transition goes through here so the two running clocks stay
 * honest: `state_samples` counts from the entry, and the release clock
 * (`both_down_samples`) only ever runs inside tracking. */
static void
adr_enter (dp_async_dsss_receiver_state_t *s, int state)
{
  s->state         = state;
  s->state_samples = 0;
  /* Lost KEEPS the release clock and goes on counting it (the status
   * record's both_down_samples: "in lost it keeps counting -- samples since
   * the flags dropped"); every other entry restarts it. */
  if (state != DP_ASYNC_DSSS_RX_LOST)
    s->both_down_samples = 0;
}

/* The carrier loop's design point and block lock, from the design C/N0.
 * gamma is the update's SNR, C/N0 over a code period. The loop's jitter is
 * the unit denominator's: its error, divided by the slope, has variance
 * (1 + 1/(2 gamma)) / (2 gamma) an update, and the closed loop passes 2 B
 * of it, B the bandwidth it delivers (pin 18 of test_carrier_nda_core.c
 * measures that law), so phase_var = B (1 + 1/(2 gamma)) / gamma. B is the
 * rule's bn through the loop filter's gains at the loop's detector delay
 * (DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY) and unit slope: 1.059 / 1.044 times the
 * rule's at 2.2 / 2.8 GHz and 4 segments, where the rule's bn alone gives
 * 1/200 rad^2.
 * The count is the least whose ratio of sums detects at Pd
 * DP_ASYNC_DSSS_RX_CAR_LOCK_PD against the exact threshold at Pfa
 * DP_ASYNC_DSSS_RX_CAR_LOCK_PFA. */
static double
adr_carrier_gamma (double cn0_dbhz, double chip_rate, size_t code_len)
{
  return pow (10.0, cn0_dbhz / 10.0) * (double)code_len / chip_rate;
}

double
dp_async_dsss_receiver_carrier_phase_var (double cn0_dbhz, double chip_rate,
                                          size_t code_len, size_t segments)
{
  const double g = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  if (!(isfinite (g) && g > 0.0) || segments == 0)
    return NAN;
  const double bn
      = dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len);
  dp_loop_filter_state_t lf;
  dp_loop_filter_init (&lf, bn, 0.707, 1.0);
  const double bd = dp_state_filter_loop_bandwidth (
      2, lf.kp, lf.ki, 0.0, DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (segments), 1.0);
  return bd * (1.0 + 1.0 / (2.0 * g)) / g; /* NaN: not stable there */
}

uint32_t
dp_async_dsss_receiver_carrier_lock_n_noncoh (double cn0_dbhz,
                                              double chip_rate,
                                              size_t code_len, size_t segments)
{
  const double g   = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  const double var = dp_async_dsss_receiver_carrier_phase_var (
      cn0_dbhz, chip_rate, code_len, segments);
  if (!(isfinite (var) && var > 0.0))
    return 0u;
  const int b = dp_det_ratio_block_len (g, var, DP_ASYNC_DSSS_RX_CAR_LOCK_PFA,
                                        DP_ASYNC_DSSS_RX_CAR_LOCK_PD,
                                        (int)DP_CARRIER_NDA_BLOCK_MAX_LEN);
  if (b <= 0)
    return 0u;
  /* A block sized for detection alone is two looks on a strong signal, whose
     threshold is 0.998: a ramp's few degrees of steady lag never pass it.
     Long enough, then, that the level asked for is no higher than the symbol
     lock's. */
  int n = b;
  while (dp_det_ratio_threshold (DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, n)
         > DP_ASYNC_DSSS_RX_LOCK_UP)
    n++;
  return (uint32_t)n;
}

/* The share of a rectangular chip's power inside a band of @p spc chip rates:
 * the integral of sinc^2 over +/- spc / 2. C/N0 counts the power that arrived;
 * the samples hold this much of it. */
static double
adr_chip_in_band (double spc)
{
  const int    n = 1000;
  const double h = 0.5 * spc / n;
  double       p = 0.0;
  for (int i = 0; i < n; i++)
    {
      const double x = M_PI * h * (i + 0.5);
      p += 2.0 * h * (sin (x) / x) * (sin (x) / x);
    }
  return p;
}

/* The symbol lock's block and counts at the design C/N0: the shortest block
 * whose misses, two in a row, keep false drops to the budget. A lost signal
 * is then reported within three blocks, the one it ends in being able to
 * pass. 0 when no block will do. */
static int
adr_size_sym_lock (double cn0_dbhz, double symbol_rate, double spc,
                   uint32_t *blk, uint32_t *up, uint32_t *down)
{
  const double g = pow (10.0, (cn0_dbhz - DP_ASYNC_DSSS_RX_DEMOD_LOSS_DB) / 10.0)
                   / symbol_rate * adr_chip_in_band (spc);
  const double var = DP_ASYNC_DSSS_RX_DEMOD_BN_CARRIER / g * (1.0 + 0.5 / g);
  const double pfa = DP_ASYNC_DSSS_RX_SYM_LOCK_PFA;
  if (!(isfinite (g) && g > 0.0))
    return 0;
  /* Never so short that the level asked for passes DP_ASYNC_DSSS_RX_LOCK_UP:
     carrier_lock_n_noncoh()'s floor, for its reason. */
  int least = 2;
  while (dp_det_ratio_threshold (pfa, least) > DP_ASYNC_DSSS_RX_LOCK_UP)
    least++;
  /* Two misses in a row: the run DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS was counted for.
     The looks in the span depend on the length; it settles at once. */
  int len = 64;
  for (int it = 0; it < 3; it++)
    {
      const double looks = DP_ASYNC_DSSS_RX_LOCK_SPAN_S * symbol_rate / len;
      const double miss
          = sqrt (DP_ASYNC_DSSS_RX_LOCK_DROP / DP_ASYNC_DSSS_RX_LOCK_TESTS
                  / DP_ASYNC_DSSS_RX_SYM_LOCK_RUNS / looks);
      len = dp_det_ratio_block_len (g, var, pfa, 1.0 - miss,
                                    (int)DP_CARRIER_NDA_BLOCK_MAX_LEN);
      if (len <= 0)
        return 0;
    }
  len   = len < least ? least : len;
  *blk  = (uint32_t)len;
  *down = 2;
  *up   = (uint32_t)dp_det_verify_count (
      pfa, DP_ASYNC_DSSS_RX_LOCK_DECLARE * len
               / (DP_ASYNC_DSSS_RX_LOCK_SPAN_S * symbol_rate));
  return 1;
}

/* The Kaiser window PolynomialPhaseEstimator applies (50 dB), at n points:
   its peak-bin share p = (sum w)^2 / (n sum w^2) and the frequency
   estimate's variance over the rectangular bound, eta = sum w^2 m^2 (n^3 /
   12) / (sum w m^2)^2, with m the centred index. */
static void
adr_fine_window (size_t n, double *p, double *eta)
{
  float *w = dp_xmallocn (n, sizeof *w);
  dp_kaiser_window (w, n, (float)dp_kaiser_beta_for_sidelobe (50.0));
  double sw = 0.0, sw2 = 0.0, sw2m2 = 0.0, swm2 = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double m = (double)i - 0.5 * (double)(n - 1), wi = (double)w[i];
      sw += wi;
      sw2 += wi * wi;
      sw2m2 += wi * wi * m * m;
      swm2 += wi * m * m;
    }
  free (w);
  *p   = sw * sw / ((double)n * sw2);
  *eta = sw2m2 * ((double)n * (double)n * (double)n / 12.0) / (swm2 * swm2);
}

/* The window's coherent loss for a tone chirping at r cycles a sample
   squared over n samples, dB: |sum w e^{j pi r m^2}|^2 / (sum w)^2 with m
   centred, where the even phase puts the peak at the centre frequency. */
static double
adr_fine_chirp_loss_db (size_t n, double r)
{
  float *w = dp_xmallocn (n, sizeof *w);
  dp_kaiser_window (w, n, (float)dp_kaiser_beta_for_sidelobe (50.0));
  double re = 0.0, im = 0.0, sw = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double m = (double)i - 0.5 * (double)(n - 1);
      re += (double)w[i] * cos (M_PI * r * m * m);
      im += (double)w[i] * sin (M_PI * r * m * m);
      sw += (double)w[i];
    }
  free (w);
  return -10.0 * log10 ((re * re + im * im) / (sw * sw));
}

/* How far a tone lifts the mean of a bin's log over the noise's own, nats,
   for x the tone's power over the noise's in that bin: ln x + E1(x) + gamma,
   as exp(-x) sum H_k x^k / k!, whose terms are all positive. E1 is under
   1e-15 from 32 up. */
static double
adr_fine_log_lift (double x)
{
  if (x >= 32.0)
    return log (x) + 0.57721566490153286;
  double term = exp (-x), h = 0.0, sum = 0.0;
  for (int k = 1; k <= 120; k++)
    {
      term *= x / k;
      h += 1.0 / k;
      sum += term * h;
    }
  return sum;
}

/* How far the tone lifts the level the check divides by, nats: snr_db is the
   peak over the mean of the dB of EVERY bin, the tone's own main lobe
   included. The lobe is a few 1/n wide whatever n is, so its share of the
   mean goes as 1/n: 0.03 dB at 1,342 sums, 4 dB at 12, more than the design's
   whole margin (doppler#4006). Integrated over the lobe, or the whole band
   where that is narrower; past four bins the window is 50 dB down. Its shape
   in bins is the window's at any length, so a longer one is read at 64
   points. */
static double
adr_fine_level_lift (size_t n, double rho)
{
  enum
  {
    NW    = 64,
    STEPS = 8
  };
  const size_t nw = n < NW ? n : NW;
  float        w[NW];
  dp_kaiser_window (w, nw, (float)dp_kaiser_beta_for_sidelobe (50.0));
  double sw2 = 0.0;
  for (size_t i = 0; i < nw; i++)
    sw2 += (double)w[i] * (double)w[i];
  const double half = fmin (4.0, 0.5 * (double)n), dx = half / (4 * STEPS);
  double       sum = 0.0;
  for (int j = 0; j < 4 * STEPS; j++)
    {
      const double x = ((double)j + 0.5) * dx; /* bins from the tone */
      double       a = 0.0;                    /* even window, so real */
      for (size_t i = 0; i < nw; i++)
        a += (double)w[i]
             * cos (2.0 * M_PI * x * ((double)i - 0.5 * (double)(nw - 1))
                    / (double)nw);
      sum += adr_fine_log_lift (rho * a * a / ((double)nw * sw2));
    }
  return 2.0 * dx * sum / (double)n;
}

/* The variance of that level over noise, times n, nats squared: n times the
   integral over the band of Li2(|R(f)|^2), the covariance of two bins' logs
   where R is the correlation of the windowed bins f apart (the transform of
   the squared window over its sum). For the 50 dB Kaiser window. */
#define ADR_FINE_LEVEL_VAR 2.83

/* The sums the receiver buffers for a dwell of d blocks, and the length its
   estimator is built at: the dwell's and one spare period's. */
static size_t
adr_fine_cap (size_t d, int k, double T, double block_s)
{
  return (size_t)ceil ((double)d * block_s / T + 1.0) * (size_t)k;
}

/* Is an estimate over a dwell of d blocks within
   DP_ASYNC_DSSS_RX_FINE_MAX_POINTS grid points?
   Counted, so a design no machine can hold costs nothing to refuse
   (doppler#3785). The points never fall as the dwell grows, so a dwell that
   fails this fails it at every longer one. More sums than points are refused
   before the count is cast. Fewer than an estimate needs have no grid and
   count as none: too short, not too costly. */
static int
adr_fine_affordable (size_t d, int k, double T, double max_rate,
                     double block_s)
{
  if (!(((double)d * block_s / T + 2.0) * (double)k
        <= (double)DP_ASYNC_DSSS_RX_FINE_MAX_POINTS))
    return 0;
  size_t nfft = 0, n_rate = 0;
  (void)dp_ppe_grid (adr_fine_cap (d, k, T, block_s), max_rate, &nfft,
                     &n_rate);
  return (double)nfft * (double)n_rate
         <= (double)DP_ASYNC_DSSS_RX_FINE_MAX_POINTS;
}

/* A dwell's estimate, at one squared sum's SNR gs. With the rate axis off
   (max_rate 0) a tone chirping at r loses the window's chirp loss at that
   length; with it on the estimator searches max_rate and its rows join the
   union and the check. */
typedef struct
{
  size_t n_s;      /* sums in the dwell                                    */
  size_t n_rate;   /* the estimator's rate rows at this length             */
  double max_rate; /* its rate half-span                                  */
  double thr_db;   /* the check's threshold on snr_db                      */
  double pw;       /* the window's peak-bin share                          */
  double eta;      /* the window's variance over the rectangular bound     */
  double loss_db;  /* the chirp's loss under it, dB                       */
  int    capped;   /* that loss is less than the dwell's own              */
  double rho;      /* n_s gs less the chirp loss                           */
  double p_w;      /* another cell reads higher, the union bound           */
  double p_miss;   /* the peak misses the check's threshold                */
} adr_fine_est_t;

/* Read e's window terms from one of nw points standing for one of e->n_s.
   The chirp's loss is a function of r n^2. A shorter window holds it only to
   half its own length, where the phase still steps under half a turn a point:
   past that the loss read is a lower bound on the dwell's, and `capped` says
   so. */
static void
adr_fine_read (adr_fine_est_t *e, size_t nw, double r, double max_rate)
{
  adr_fine_window (nw, &e->pw, &e->eta);
  e->loss_db = 0.0;
  e->capped  = 0;
  if (max_rate == 0.0 && r > 0.0)
    {
      const double n = (double)e->n_s, w = (double)nw;
      e->capped  = nw != e->n_s && r * n * n > 0.5 * w;
      e->loss_db = adr_fine_chirp_loss_db (
          nw, nw == e->n_s ? r : fmin (r * n * n, 0.5 * w) / (w * w));
    }
}

/* Fill e's rho and rates from the terms read, given db over them. Returns
   whether they meet p_ho. */
static int
adr_fine_rates (adr_fine_est_t *e, int k, double db, double gs, double pfa,
                double p_ho)
{
  /* The check's threshold; and another cell reads higher: the noise's
     expected crossings of the peak's own level y, half of exp(-p rho / 2)
     times the mean of the cells at y given a crossing. The cells go as
     sqrt(y), whose mean there is sqrt(p rho) / 2 + 1 / (4 sqrt(p rho)).
     The rate term goes as y and is read at the same level, 1/4 under its
     own mean: about 3% low in that term where the rates are searched. */
  double t  = 0.0;
  e->thr_db = dp_ppe_noise_design (e->n_s, e->max_rate, pfa, &t);
  if (isnan (e->thr_db)) /* too short for a check at this pfa */
    return 0;
  e->rho         = (double)e->n_s * gs * pow (10.0, (db - e->loss_db) / 10.0);
  const double a = sqrt (e->pw * e->rho), y = 0.5 * a + 0.25 / a;
  e->p_w = 0.5 * dp_ppe_noise_cells (e->n_s, e->max_rate, fmax (1.0, y * y))
           * exp (-0.5 * a * a);
  /* The peak under the check's level. That level is the segment's own mean:
     the tone lifts it, and it scatters, taken as normal and averaged at five
     Gauss-Hermite points. The refine Dll's first dump can fall outside the
     dwell, so the miss is a dwell's one period of sums short. */
  static const double gh_x[5] = { -2.8569700138728, -1.3556261799743, 0.0,
                                  1.3556261799743, 2.8569700138728 };
  static const double gh_w[5]
      = { 0.0112574113277, 0.2220759220056, 0.5333333333333, 0.2220759220056,
          0.0112574113277 };
  const size_t n   = e->n_s - (size_t)k;
  const double rho = e->rho * (double)n / (double)e->n_s;
  const double t1  = t * exp (adr_fine_level_lift (n, rho));
  const double sd  = sqrt (ADR_FINE_LEVEL_VAR / (double)n);
  e->p_miss        = 0.0;
  for (int i = 0; i < 5; i++)
    e->p_miss += gh_w[i]
                 * (1.0
                    - dp_marcum_q (1, sqrt (2.0 * e->pw * rho),
                                   sqrt (2.0 * t1 * exp (sd * gh_x[i]))));
  return e->p_w + e->p_miss <= 1.0 - p_ho;
}

/* The stand-in window's length, and the most its answer is off, dB. A Kaiser
   window's peak-bin share and chirp loss depend on its shape and on r n^2,
   and on its length only to order 1/n: at this length both are within
   0.005 dB of any longer window's. */
#define ADR_FINE_PROXY_N 4096u
#define ADR_FINE_PROXY_DB 0.01

/* The estimate of a dwell of d blocks, and whether it meets p_ho.

   With `exact`, e is the dwell's own window's. Without, only the answer is
   asked for, and a dwell longer than the stand-in is answered by the
   stand-in given ADR_FINE_PROXY_DB either way: where both agree the full
   window agrees too, and is built only where they do not. A capped chirp loss
   is less than the dwell's own, so there the stand-in may only refuse. A
   length costs its window, and a design refused for its cost tries lengths of
   millions of sums, hundreds of them on a drifting carrier (doppler#3997). */
static int
adr_fine_meets (size_t d, int k, double T, double gs, double r,
                double max_rate, double block_s, double pfa, double p_ho,
                int exact, adr_fine_est_t *e)
{
  e->n_s = (size_t)llround ((double)k * (double)d * block_s / T);
  if (e->n_s < 4 + (size_t)k) /* the shortest estimate, a period short */
    return 0;
  /* The estimator's own grid at this length, which it takes: adr_fine_dwell()
     tries none past twice an affordable one. */
  size_t nfft = 0;
  e->n_rate   = 1;
  (void)dp_ppe_grid (e->n_s, max_rate, &nfft, &e->n_rate);
  e->max_rate = max_rate;
  if (!exact && e->n_s > ADR_FINE_PROXY_N)
    {
      adr_fine_read (e, ADR_FINE_PROXY_N, r, max_rate);
      if (!adr_fine_rates (e, k, ADR_FINE_PROXY_DB, gs, pfa, p_ho))
        return 0;
      if (!e->capped
          && adr_fine_rates (e, k, -ADR_FINE_PROXY_DB, gs, pfa, p_ho))
        return 1;
    }
  adr_fine_read (e, e->n_s, r, max_rate);
  return adr_fine_rates (e, k, 0.0, gs, pfa, p_ho);
}

/* Fill out's dwell fields for a dwell of d blocks. */
static void
adr_fine_fill (size_t d, int k, double T, double gs, double r, double max_rate,
               double block_s, double pfa, double p_ho, int m,
               dp_async_dsss_receiver_fine_t *out)
{
  adr_fine_est_t e;
  (void)adr_fine_meets (d, k, T, gs, r, max_rate, block_s, pfa, p_ho, 1, &e);
  const double dur = (double)e.n_s * T / (double)k;
  out->blocks      = d;
  out->n_s         = e.n_s;
  out->n_rate      = e.n_rate;
  out->rho         = e.rho;
  out->p_w         = e.p_w;
  out->p_miss      = e.p_miss;
  out->thr_db      = e.thr_db;
  out->sd_hz
      = sqrt (6.0 * e.eta) / (2.0 * M_PI * dur * sqrt (e.rho)) / (double)m;
}

/* The least dwell that meets p_ho, up to max_blocks; 0 if none. Without a
   chirp loss the rates fall as the dwell grows, so the search doubles to a
   dwell that meets and bisects for the least. With one (the axis off at a
   nonzero rate) the loss can outgrow the gain, so it scans, and only up
   to max_blocks, which its caller has taken from a search that counted
   more points at every length. The doubling ends at a dwell whose estimate
   is not affordable, with that dwell in *over (0 otherwise) and 0 returned:
   so no length past twice an affordable one is ever tried, or allocated
   for. */
static size_t
adr_fine_dwell (int k, double T, double gs, double r, double max_rate,
                double block_s, double pfa, double p_ho, size_t max_blocks,
                int m, dp_async_dsss_receiver_fine_t *out, size_t *over)
{
  adr_fine_est_t e;
  *over = 0;
  if (max_rate == 0.0 && r > 0.0)
    {
      for (size_t d = 1; d <= max_blocks; d++)
        if (adr_fine_meets (d, k, T, gs, r, max_rate, block_s, pfa, p_ho, 0,
                            &e))
          {
            adr_fine_fill (d, k, T, gs, r, max_rate, block_s, pfa, p_ho, m,
                           out);
            return d;
          }
      return 0;
    }
  size_t hi = 1;
  if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
    {
      *over = hi;
      return 0;
    }
  while (
      !adr_fine_meets (hi, k, T, gs, r, max_rate, block_s, pfa, p_ho, 0, &e))
    {
      if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
        {
          *over = hi;
          return 0;
        }
      if (hi >= max_blocks)
        return 0;
      hi = hi > max_blocks / 2 ? max_blocks : 2 * hi;
    }
  size_t lo = hi / 2; /* fails, or 0 */
  while (hi - lo > 1)
    {
      const size_t mid = lo + (hi - lo) / 2;
      if (adr_fine_meets (mid, k, T, gs, r, max_rate, block_s, pfa, p_ho, 0,
                          &e))
        hi = mid;
      else
        lo = mid;
    }
  if (!adr_fine_affordable (hi, k, T, max_rate, block_s))
    {
      *over = hi;
      return 0;
    }
  adr_fine_fill (hi, k, T, gs, r, max_rate, block_s, pfa, p_ho, m, out);
  return hi;
}

int
dp_async_dsss_receiver_fine_design (
    double cn0_dbhz, double chip_rate, size_t code_len, double p_flip,
    double symbol_rate, int m, size_t refine_segments, double e_hz,
    double rate_hz_s, double eps_chip, double block_s, double pfa, double p_ho,
    size_t max_blocks, dp_async_dsss_receiver_fine_t *out)
{
  if (m != 2 || !isfinite (cn0_dbhz) || !(chip_rate > 0.0) || code_len == 0
      || !(p_flip >= 0.0 && p_flip <= 1.0) || !(symbol_rate > 0.0)
      || refine_segments == 0 || !(e_hz >= 0.0) || !isfinite (e_hz)
      || !(rate_hz_s >= 0.0) || !isfinite (rate_hz_s)
      || !(eps_chip >= 0.0 && eps_chip < 1.0) || !(block_s > 0.0)
      || !(pfa > 0.0 && pfa < 1.0) || !(p_ho > 0.0 && p_ho < 1.0))
    return DP_ERR_INVALID;
  const double T = (double)code_len / chip_rate;
  int          k = 0;
  for (size_t d = 1; d <= refine_segments; d++)
    if (refine_segments % d == 0 && (double)d / (2.0 * m * T) > e_hz)
      {
        k = (int)d;
        break;
      }
  if (!k)
    return DP_ERR_INVALID;
  const double gamma = pow (10.0, cn0_dbhz / 10.0) * T;
  const double rho_r = 1.0 - p_flip / 4.0, kap = 1.0 - p_flip / 3.0;
  const double x    = e_hz * T / (double)k;
  const double sinc = x == 0.0 ? 1.0 : sin (M_PI * x) / (M_PI * x);
  const double g = gamma / (double)k * rho_r * rho_r / kap * (1.0 - eps_chip)
                   * (1.0 - eps_chip) * sinc * sinc;
  const double q = T * symbol_rate / (double)k;
  const double c = 1.0 - q / 3.0, v = (1.0 - 0.4 * q) - c * c;
  const double gs = c * c * g * g / (4.0 * g + 2.0 + v * g * g);
  out->k          = k;
  out->g          = g;
  out->gamma_sq   = gs;
  out->too_costly = 0;
  /* The rate-free dwell's chirp loss, reported; then the two ways to
     meet p_ho under the rate: the axis off, the loss taken at each length
     (A), or the axis on with its rows (B). The shorter dwell is the
     design; a tie keeps the axis off. */
  const double               r = (double)m * rate_hz_s * (T / k) * (T / k);
  dp_async_dsss_receiver_fine_t a = *out, bb = *out; /* k, g, gamma_sq */
  size_t                     over;
  if (!adr_fine_dwell (k, T, gs, 0.0, 0.0, block_s, pfa, p_ho, max_blocks, m,
                       out, &over))
    {
      out->too_costly = over > 0;
      return DP_ERR_INVALID;
    }
  out->chirp_loss_db = r > 0.0 ? adr_fine_chirp_loss_db (out->n_s, r) : 0.0;
  out->max_rate      = 0.0;
  if (r == 0.0)
    return DP_OK;
  /* B first: past its dwell A cannot win, so A scans only that far; nor
     past the dwell whose rows B cannot afford, where the chirp B needs them
     for has already cost A its gain. */
  const size_t db = adr_fine_dwell (k, T, gs, r, r, block_s, pfa, p_ho,
                                    max_blocks, m, &bb, &over);
  /* Affordable all the way: A has one row where B has three or more, so it
     affords the dwell twice B's last; and at one block, the rate-free
     search above did. */
  size_t       none;
  const size_t da = adr_fine_dwell (k, T, gs, r, 0.0, block_s, pfa, p_ho,
                                    db     ? db
                                    : over ? over
                                           : max_blocks,
                                    m, &a, &none);
  if (!da && !db)
    {
      out->too_costly = over > 0;
      return DP_ERR_INVALID;
    }
  const double chirp = out->chirp_loss_db;
  if (da && (!db || da <= db))
    {
      *out          = a;
      out->max_rate = 0.0;
      out->n_rate   = 1;
    }
  else
    {
      *out          = bb;
      out->max_rate = r;
    }
  out->chirp_loss_db = chirp;
  return DP_OK;
}

double
dp_async_dsss_receiver_carrier_bn (double cn0_dbhz, double chip_rate,
                                   size_t code_len)
{
  /* rho = C/N0 T, T one code period: the update's coherent SNR. The rule's
     loop SNR rho S_L / (2 bn) at DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB is the
     ceiling, counting the squaring loss S_L = 1 / (1 + 1/(2 rho)) of the
     M = 2 detector (the owner's ruling, 2026-11-22); the release's
     bandwidth is the widest taken. */
  const double rho
      = pow (10.0, cn0_dbhz / 10.0) * (double)code_len / chip_rate;
  const double bn
      = rho / (1.0 + 1.0 / (2.0 * rho))
        / (2.0 * pow (10.0, DP_ASYNC_DSSS_RX_CARRIER_LOOP_SNR_DB / 10.0));
  return bn < DP_ASYNC_DSSS_RX_BN_CARRIER ? bn : DP_ASYNC_DSSS_RX_BN_CARRIER;
}

/* Size a converter's cascade buffers now, for the most one period's Dll
 * call can hand it (two epoch ends, `segments` dumps each), so that its
 * first execute, which is inside a push, allocates nothing (doppler#2504).
 * The converter sizes them on use, so this runs it once on zeros; the seed
 * that follows every build resets it. `in` and `out` are the chain's own
 * scratch. */
static void
adr_prime_rc (dp_RateConverter_state_t *rc, size_t segments,
              float _Complex *in, size_t in_cap, float _Complex *out,
              size_t out_cap)
{
  const size_t n = 2 * segments < in_cap ? 2 * segments : in_cap;
  memset (in, 0, n * sizeof *in);
  (void)dp_RateConverter_execute (rc, in, n, out, out_cap);
}

/* The refine's dwell, in blocks: the floor in effect now
 * (set_refine_min_blocks() may have moved it since the last seed), over the
 * fine hand-over's dwell, or where that is off over the detection sizing
 * CarrierAcquisition's create() found; under the cap. */
static size_t
adr_refine_dwell (const dp_async_dsss_receiver_state_t *s)
{
  size_t n = s->fine_on ? s->fine.blocks : s->refine_det_blocks;
  if (n < s->refine_min_blocks)
    n = s->refine_min_blocks;
  /* CarrierAcquisition's own cap where it runs: it takes 0 as 1. */
  const size_t cap = s->ca ? s->ca->max_n_blocks : s->refine_max_n_blocks;
  return n > cap ? cap : n;
}

/* A dwell of n blocks in whole code periods, rounded up: what the fine
 * hand-over's refine counts. A block is a time, refine_n_fft samples at
 * refine_samples_per_symbol a symbol. Capped where a double still counts by
 * ones, which no stream reaches. */
static uint64_t
adr_dwell_periods (const dp_async_dsss_receiver_state_t *s, size_t n)
{
  const double block_s
      = (double)s->refine_n_fft
        / ((double)s->refine_samples_per_symbol * s->symbol_rate);
  const double samples
      = round ((double)n * block_s * s->chip_rate * (double)s->spc);
  const double periods
      = ceil (samples / ((double)s->code_len * s->spc) - 1e-9);
  return periods < 0x1p53 ? (uint64_t)periods : (uint64_t)1 << 53;
}

/* Set the refine stage's LO to a hit's Doppler, phase 0. The one place its
 * frequency is made: a seed's and a restored blob's must be the same bits. */
static void
adr_set_refine_lo (dp_async_dsss_receiver_state_t *s, double doppler_hz_est)
{
  dp_lo_init (&s->refine_lo, doppler_hz_est / (s->chip_rate * (double)s->spc));
}

/* Start the refine chain (the LO, the collection Dll and, where the fine
 * hand-over is off, the RateConverter and CarrierAcquisition) from a hand-off
 * phase and frequency, in place: every object is reset, and what depends on
 * the seed is set again. create(), reset() and every seed run this one
 * function, so a chain that has run before starts as a new one does. Allocates
 * nothing. */
static void
adr_seed_refine_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                       double doppler_hz_est)
{
  adr_set_refine_lo (s, doppler_hz_est);

  s->refine_dll->seed_chip = chip_phase;
  dp_dll_reset (s->refine_dll);
  /* Carrier->code aiding on the collection Dll too: without it the coupled
     code-rate Doppler drifts the code phase over the refine
     (~55 chips at a 50 kHz offset / 2.5 GHz over ~0.9 s), degrading the very
     despread stream the carrier is estimated from. Seeded off the coarse
     handoff Doppler (the refined value isn't known yet); the ~1 kHz coarse
     residual leaves only a small aiding error. Off when carrier_freq_hz==0. */
  dp_dll_set_rate_aid (s->refine_dll, s->carrier_freq_hz > 0.0
                                          ? doppler_hz_est / s->carrier_freq_hz
                                          : 0.0);

  if (s->ca)
    {
      dp_RateConverter_reset (s->refine_rc);
      dp_carrier_acq_reset (s->ca);
      s->ca->dwell_target = adr_refine_dwell (s);
    }
  s->refine_dwell_periods
      = s->fine_on ? adr_dwell_periods (s, adr_refine_dwell (s)) : 0;

  s->refine_samples_fed = 0;
  s->refine_periods     = 0;
  s->car_carry_len      = 0;
  s->refine_hist_len    = 0;
  s->refine_hist_head   = 0;
  s->fine_n             = 0;
  s->ho_src             = DP_ASYNC_DSSS_RX_HO_NONE;
  s->ep_free            = 1; /* a seed moves the epoch grid */
}

/* Allocate the refine chain and its scratch, once, at create(): its shape
 * depends only on the configuration, never on a seed. `s->refine_segments`
 * and the fine hand-over's design are assumed already set. The sub-object
 * allocations are small and internal, so they are trusted (the house "no error
 * handling for impossible scenarios" rule) -- this build cannot fail. */
static void
adr_build_refine_chain (dp_async_dsss_receiver_state_t *s)
{
  s->refine_dll = dp_xnn (
      dp_dll_create (s->code, s->code_len, s->spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
                     DP_ASYNC_DSSS_RX_DLL_ZETA, DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING,
                     s->refine_segments));

  /* The refine Dll's output, sized at the most one call can emit:
     adr_refine_period() feeds a code period's samples a call, and such a
     call holds two epoch ends whenever the boundary sits on its edge, so
     two periods' dumps. dp_dll_steps() stops emitting at max_out and drops
     the rest silently (#3282), so one period's capacity lost a whole period
     of partials there (#3281). Sized as the tracking path's is
     (adr_size_track_scratch()): tsamps, at most one dump a sample. */
  s->refine_dll_out_cap = s->tsamps;
  s->refine_dll_out_buf
      = dp_xmallocn (s->refine_dll_out_cap, sizeof (*s->refine_dll_out_buf));

  /* The fine hand-over estimates from the dumps themselves (doppler#4006).
     Without it CarrierAcquisition does, at its own rate. */
  if (s->fine_on)
    return;
  const double partial_rate
      = s->chip_rate * (double)s->refine_segments / (double)s->code_len;
  const double target_rate
      = (double)s->refine_samples_per_symbol * s->symbol_rate;
  s->refine_rc
      = dp_xnn (dp_RateConverter_create (target_rate / partial_rate, 0));
  s->ca                = adr_new_carrier_acq (s, target_rate);
  s->refine_det_blocks = s->ca->dwell_target;

  /* The converter's output for that many dumps in one call, its rate times
     the input plus its own margin, as the tracking path's. */
  s->refine_rc_out_cap = (size_t)((double)s->tsamps * s->refine_rc->rate) + 64;
  s->refine_rc_out_buf
      = dp_xmallocn (s->refine_rc_out_cap, sizeof (*s->refine_rc_out_buf));
  adr_prime_rc (s->refine_rc, s->refine_segments, s->refine_dll_out_buf,
                s->refine_dll_out_cap, s->refine_rc_out_buf,
                s->refine_rc_out_cap);
}

static void
adr_free_refine_chain (dp_async_dsss_receiver_state_t *s)
{
  dp_carrier_acq_destroy (s->ca);
  dp_RateConverter_destroy (s->refine_rc);
  dp_dll_destroy (s->refine_dll);
  free (s->refine_dll_out_buf);
  free (s->refine_rc_out_buf);
  s->ca                 = NULL;
  s->refine_rc          = NULL;
  s->refine_dll         = NULL;
  s->refine_dll_out_buf = NULL;
  s->refine_rc_out_buf  = NULL;
}

static int adr_tlm_attach (dp_async_dsss_receiver_state_t *s);

/* The verify counts of the code, carrier and timing locks: the three tests of
 * `locked` beside the symbol lock, at three quarters of its false-drop budget.
 * dp_lock_combine_size() sets them from how often each flag decides and how
 * often a decision misses (DP_ASYNC_DSSS_RX_*_LOCK_MISS). The carrier's are kept
 * for adr_seed_track_chain(), which builds that loop. @p code_s is seconds a
 * decision of the code lock, 0 where it keeps the DLL's own rule. */
static void
adr_size_loop_locks (dp_async_dsss_receiver_state_t *s, double code_s,
                     dp_dll_state_t *dll, dp_mpsk_receiver_state_t *rx)
{
  dp_lockdet_state_t  car  = { 0 };
  dp_lockdet_state_t *sync = &rx->l.timing.lock;
  /* BPSK's looks at transitions only, half of random data's symbols. */
  const double per_look
      = rx->l.timing.ted == DP_RATESYNC_TED_DTTL_INPHASE ? 2 : 1;
  const double sync_s = per_look * (double)rx->l.timing.avgs / s->symbol_rate;
  const double car_s = (double)s->car_blk * (double)s->code_len / s->chip_rate;
  dp_lockdet_init (&car, 0.0, 0.0, 1, 1); /* its thresholds are not read */
  if (dp_lockdet_set_rates (&car, car_s, DP_ASYNC_DSSS_RX_CAR_LOCK_MISS,
                            DP_ASYNC_DSSS_RX_CAR_LOCK_PFA)
          != DP_OK
      || dp_lockdet_set_rates (sync, sync_s, DP_ASYNC_DSSS_RX_SYNC_LOCK_MISS,
                               DP_RATESYNC_LOCK_PFA)
             != DP_OK
      || (code_s > 0.0
          && dp_lockdet_set_rates (&dll->lock, code_s,
                                   DP_ASYNC_DSSS_RX_CODE_LOCK_MISS,
                                   DP_ASYNC_DSSS_RX_CODE_LOCK_PFA)
                 != DP_OK))
    abort (); /* three constants, over times create() vouched for */
  const dp_lock_flag_t flags[]
      = { { &car, 1.0 }, { sync, 1.0 }, { &dll->lock, 1.0 } };
  const size_t           n      = code_s > 0.0 ? 3 : 2;
  const dp_lock_budget_t budget = { .span = DP_ASYNC_DSSS_RX_LOCK_SPAN_S,
                                    .drop = DP_ASYNC_DSSS_RX_LOCK_DROP * (double)n
                                            / DP_ASYNC_DSSS_RX_LOCK_TESTS,
                                    .declare = DP_ASYNC_DSSS_RX_LOCK_DECLARE };
  if (dp_lock_combine_size (flags, n, &budget).status != DP_OK)
    abort (); /* no miss rate here is one a run cannot beat */
  s->car_up   = car.n_up;
  s->car_down = car.n_down;
}

/* Allocate a live-tracking chain (Dll/RateConverter/MpskReceiver) for a
 * grid, without touching the one `s` holds. Its shape depends on the grid
 * and the configuration, never on a seed: adr_seed_track_chain() starts it.
 */
static void
adr_build_track_chain (dp_async_dsss_receiver_state_t *s, size_t segments,
                       size_t sps, int n, dp_dll_state_t **dll_out,
                       dp_RateConverter_state_t **rc_out,
                       dp_mpsk_receiver_state_t **rx_out)
{
  double partial_rate = s->chip_rate * (double)segments / (double)s->code_len;
  double target_rate  = (double)sps * s->symbol_rate;

  dp_dll_state_t *dll = dp_xnn (dp_dll_create (
      s->code, s->code_len, s->spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
      DP_ASYNC_DSSS_RX_DLL_ZETA, DP_ASYNC_DSSS_RX_DLL_SPACING, segments));
  /* The lock detector's looks, sized for THIS operating point rather than
     left at the DLL's default 20 partials: the symbol period in partials is
     known from configuration, so the detector's looks are the symbol-scale
     max-power windows (dp_dll_set_symbol_period, docs/design/
     async-dsss-receiver.md §3.7), and n_looks is det_n_noncoh over the
     window's coherent length at the design C/N0. Measured before this: at
     Es/N0 5.7 dB the default detector read "unlocked" 96% of the time on a
     loop that never lost the code (§12.3). A period under 2 partials (a
     very fast data clock) keeps per-partial looks and only sizes them. */
  double code_s = 0.0; /* seconds a decision of the code lock */
  if (segments > 1)
    {
      double partials_per_symbol = adr_partials_per_symbol (
          segments, s->chip_rate, s->code_len, s->symbol_rate);
      /* Under 2 partials the tracker keeps per-partial looks; any longer
         period adr_track_chain_ok() vouched for, at create() and in
         configure_chain_raw(), so a refusal here is a defect, not a
         configuration. */
      if (partials_per_symbol >= 2.0
          && dp_dll_set_symbol_period (dll, partials_per_symbol) != DP_OK)
        abort ();
      size_t win  = dp_dll_get_symbol_window (dll);
      size_t look = (win ? win : 1) * (s->tsamps / segments);
      double amp
          = dp_det_cn0_to_snr (s->cn0_dbhz, s->chip_rate * (double)s->spc);
      int nl = dp_det_n_noncoh (amp, (int)look, 0.99, 1e-3, 4000);
      if (nl >= 1)
        {
          /* The verify counts are adr_size_loop_locks()'s, below. */
          (void)dp_dll_configure_lock (dll, DP_ASYNC_DSSS_RX_CODE_LOCK_PFA,
                                       (size_t)nl, 0.0);
          code_s = (double)nl * (double)look / (s->chip_rate * s->spc);
        }
    }

  dp_RateConverter_state_t *rc
      = dp_xnn (dp_RateConverter_create (target_rate / partial_rate, 0));

  /* MpskReceiver's own carrier loop is seeded at 0, NOT doppler_hz_est
   * again -- same reasoning as dsss_receiver_core.c's own
   * dsss_rx_build_chain(): the pre-despread carrier loop below already removes
   * the FULL physical Doppler, so only a small residual should reach
   * MpskReceiver. Re-seeding it with the full doppler_hz_est (evaluated at
   * target_rate=sps*symbol_rate, a much smaller rate than the front end)
   * double-counts and can alias past Nyquist at large offsets, far
   * outside MpskReceiver's own carrier_nda pull-in range. */
  /* DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING: 0.005 was chosen with Gardner
     (dsss_receiver_core.c's own dsss_rx_build_chain). What the in-phase
     DTTL does at it over the 415.1-B-1 frame is measured by
     validate_mpsk_receiver_dttl --frames
     (docs/design/async-dsss-receiver.md, "The demodulator's loops"). */
  /* `n` is inside dp_ratesync_m_ok(): create() derives it
     (dp_mpsk_rx_derive_m_out) and configure_chain_raw() refuses outside it, so
     this create is never refused on `n` (doppler#2421). */
  /* Decision-directed timing (DTTL, on the in-phase rail alone at m = 2)
     from create, no handover
     (async-dsss-receiver-measurements.md D9 §3): this loop runs after the
     despread, behind the pre-despread carrier loop, so its decisions are
     good from its first symbols. m = 8 never reaches here: create()
     refuses it, since DTTL's per-rail sign is not the 8PSK decision. */
  dp_mpsk_receiver_state_t *rx = dp_xnn (dp__mpsk_receiver_create_ted (
      s->m, (double)sps, (size_t)n, DP_MPSK_RX_PULSE_IANDD,
      DP_ASYNC_DSSS_RX_DEMOD_RRC_BETA, DP_ASYNC_DSSS_RX_DEMOD_RRC_SPAN,
      DP_ASYNC_DSSS_RX_DEMOD_BN_CARRIER, DP_ASYNC_DSSS_RX_DEMOD_ZETA,
      DP_ASYNC_DSSS_RX_DEMOD_BN_TIMING, DP_ASYNC_DSSS_RX_DEMOD_LOCK_THRESH, 0.0,
      s->differential, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
      DP_RATESYNC_TED_DTTL));
  /* The block test is of cos(2 phi), so BPSK's; at m = 4 the demodulator's
     own M-th power average decides. */
  if (s->m == 2
      && dp__mpsk_receiver_set_block_lock (rx, s->sym_blk,
                                           DP_ASYNC_DSSS_RX_SYM_LOCK_PFA,
                                           s->sym_up, s->sym_down)
             != DP_OK)
    abort (); /* sized by create() */

  adr_size_loop_locks (s, code_s, dll, rx);

  *dll_out = dll;
  *rc_out  = rc;
  *rx_out  = rx;
}

static void
adr_free_track_chain (dp_async_dsss_receiver_state_t *s)
{
  dp_mpsk_receiver_destroy (s->rx);
  dp_RateConverter_destroy (s->rc);
  dp_dll_destroy (s->dll);
  s->rx  = NULL;
  s->rc  = NULL;
  s->dll = NULL;
}

/* Attach the stored telemetry request (tlm, tlm_prefix, tlm_decim) to every
 * loop the receiver holds right now. set_telemetry calls it, and so does
 * each track-chain rebuild: a seed destroys the Dll, the resampler and the
 * symbol receiver and builds new ones, which would otherwise come up
 * detached. Every name is joined before the first registration, so an
 * overlong prefix is refused with the registry untouched; a child that
 * cannot register fails the whole attach. car_held is attached beside car
 * under the same names, so the same ids: the hold restores car from
 * car_held on entering a coast, and refreshes car_held only while both
 * flags are up, so an attach made with one flag down would otherwise be
 * undone by the next coast -- and the detach clears both, or that restore
 * would hand the carrier a context the caller may have destroyed. The
 * refine's Dll is not attached: what it collects is reported as the fine
 * estimate's sums, where they are formed (adr_refine_period()). */
static int
adr_tlm_attach (dp_async_dsss_receiver_state_t *s)
{
  dp_tlm_t   *t = s->tlm;
  const char *p = s->tlm_prefix;
  uint32_t    d = s->tlm_decim;
  char        car[DP_TLM_NAME_MAX], code[DP_TLM_NAME_MAX], rc[DP_TLM_NAME_MAX],
      demod[DP_TLM_NAME_MAX], acq[DP_TLM_NAME_MAX], sym_lock[DP_TLM_NAME_MAX],
      sym_locked[DP_TLM_NAME_MAX], st[DP_TLM_NAME_MAX],
      sym_num[DP_TLM_NAME_MAX], sym_den[DP_TLM_NAME_MAX],
      code_steer[DP_TLM_NAME_MAX], sync[DP_TLM_NAME_MAX],
      handover[DP_TLM_NAME_MAX], refused[DP_TLM_NAME_MAX],
      ref[DP_TLM_NAME_MAX], ph_car[DP_TLM_NAME_MAX], ph_code[DP_TLM_NAME_MAX],
      cn0[DP_TLM_NAME_MAX], ho_src[DP_TLM_NAME_MAX], had_lock[DP_TLM_NAME_MAX],
      coast[DP_TLM_NAME_MAX], hold[DP_TLM_NAME_MAX], release[DP_TLM_NAME_MAX],
      fine_hz[DP_TLM_NAME_MAX], fine_snr[DP_TLM_NAME_MAX],
      fine_n[DP_TLM_NAME_MAX], fine_i[DP_TLM_NAME_MAX],
      fine_q[DP_TLM_NAME_MAX], fine_fill[DP_TLM_NAME_MAX],
      fine_thr[DP_TLM_NAME_MAX], epoch_n[DP_TLM_NAME_MAX],
      epoch_t[DP_TLM_NAME_MAX], acq_fill[DP_TLM_NAME_MAX],
      sym_t[DP_TLM_NAME_MAX];
  if (dp_tlm_name_join (car, p, "car") != DP_OK
      || dp_tlm_name_join (code, p, "code") != DP_OK
      || dp_tlm_name_join (rc, p, "rc") != DP_OK
      || dp_tlm_name_join (demod, p, "demod") != DP_OK
      || dp_tlm_name_join (acq, p, "acq") != DP_OK
      || dp_tlm_name_join (sym_lock, p, "sym.lock") != DP_OK
      || dp_tlm_name_join (sym_locked, p, "sym.locked") != DP_OK
      || dp_tlm_name_join (sym_num, p, "sym.num") != DP_OK
      || dp_tlm_name_join (sym_den, p, "sym.den") != DP_OK
      || dp_tlm_name_join (code_steer, p, "code.steer") != DP_OK
      || dp_tlm_name_join (sync, p, "demod.sync") != DP_OK
      || dp_tlm_name_join (st, p, "state") != DP_OK
      || dp_tlm_name_join (handover, p, "handover_hz") != DP_OK
      || dp_tlm_name_join (refused, p, "refused") != DP_OK
      || dp_tlm_name_join (ref, p, "ref") != DP_OK
      || dp_tlm_name_join (ph_car, p, "phase.car") != DP_OK
      || dp_tlm_name_join (ph_code, p, "phase.code") != DP_OK
      || dp_tlm_name_join (cn0, p, "cn0") != DP_OK
      || dp_tlm_name_join (ho_src, p, "ho_src") != DP_OK
      || dp_tlm_name_join (had_lock, p, "had_lock") != DP_OK
      || dp_tlm_name_join (coast, p, "coast") != DP_OK
      || dp_tlm_name_join (hold, p, "hold") != DP_OK
      || dp_tlm_name_join (release, p, "release") != DP_OK
      || dp_tlm_name_join (fine_hz, p, "ref_fine.hz") != DP_OK
      || dp_tlm_name_join (fine_snr, p, "ref_fine.snr_db") != DP_OK
      || dp_tlm_name_join (fine_n, p, "ref_fine.n") != DP_OK
      || dp_tlm_name_join (fine_i, p, "ref_fine.i") != DP_OK
      || dp_tlm_name_join (fine_q, p, "ref_fine.q") != DP_OK
      || dp_tlm_name_join (fine_fill, p, "ref_fine.fill") != DP_OK
      || dp_tlm_name_join (fine_thr, p, "ref_fine.thr_db") != DP_OK
      || dp_tlm_name_join (epoch_n, p, "epoch.n") != DP_OK
      || dp_tlm_name_join (epoch_t, p, "epoch.t") != DP_OK
      || dp_tlm_name_join (acq_fill, p, "acq.fill") != DP_OK
      || dp_tlm_name_join (sym_t, p, "sym.t") != DP_OK)
    return DP_ERR_INVALID;
  /* The searcher first: it is the one child whose attach allocates (a
     scratch context of its own, checked before it registers anything), so
     an out-of-memory refusal comes before any loop has put a name on the
     caller's table (#2846). The loops after it only register. */
  int r
      = s->acq ? dp_correlator_set_telemetry (s->acq, t, acq, d, NULL) : DP_OK;
  if (r == DP_OK)
    r = dp_carrier_nda_set_telemetry (&s->car, t, car, d);
  if (r == DP_OK)
    r = dp_carrier_nda_set_telemetry (&s->car_held, t, car, d);
  if (r == DP_OK)
    r = dp_dll_set_telemetry (s->dll, t, code, d);
  /* The code loop's filter at its own cadence, each steer of the symbol
     aid (async-dsss-receiver-measurements.md §4.11 (as planned), B). */
  if (r == DP_OK)
    r = dp_dll_set_steer_telemetry (s->dll, t, code_steer, d);
  if (r == DP_OK)
    r = dp_RateConverter_set_telemetry (s->rc, t, rc, d);
  if (r == DP_OK)
    r = dp_mpsk_receiver_set_telemetry (s->rx, t, demod, d);
  /* The timing loop's two filter terms, beside its six probes. */
  if (r == DP_OK)
    r = dp_ratesync_loop_set_filter_telemetry (&s->rx->l.timing, t, sync, d);
  /* CarrierAcquisition, where the refine runs it (the fine hand-over off):
     each test beside its threshold, while refining
     (dp_carrier_acq_set_telemetry()). */
  if (r == DP_OK && s->ca)
    r = dp_carrier_acq_set_telemetry (s->ca, t, ref, d);
  /* The receiver's own decision, the one its users act on: the symbol-lock
     metric and the lockdet's flag, once per emitted symbol. */
  if (r == DP_OK)
    {
      s->tlm_sym_lock   = dp_tlm_probe (t, sym_lock, d);
      s->tlm_sym_locked = dp_tlm_probe (t, sym_locked, d);
      s->tlm_sym_num    = dp_tlm_probe (t, sym_num, d);
      s->tlm_sym_den    = dp_tlm_probe (t, sym_den, d);
      if (s->tlm_sym_lock < 0 || s->tlm_sym_locked < 0 || s->tlm_sym_num < 0
          || s->tlm_sym_den < 0)
        r = DP_ERR_INVALID;
    }
  /* Where the receiver is in its lifecycle, the Doppler its chain was built
     from, and its refused hits: once per steps() call, after it
     (dp_async_dsss_receiver_steps()). The rebuilds re-run this attach, and a
     registered name returns its own id, so these stay one series each. */
  if (r == DP_OK)
    {
      s->tlm_state    = dp_tlm_probe (t, st, d);
      s->tlm_handover = dp_tlm_probe (t, handover, d);
      s->tlm_refused  = dp_tlm_probe (t, refused, d);
      if (s->tlm_state < 0 || s->tlm_handover < 0 || s->tlm_refused < 0)
        r = DP_ERR_INVALID;
    }
  /* With them, once a call: the hand-over's source, the seed's C/N0, and
     the loops' NCO phases at the call's first sample. */
  if (r == DP_OK)
    {
      s->tlm_ho_src     = dp_tlm_probe (t, ho_src, d);
      s->tlm_cn0        = dp_tlm_probe (t, cn0, d);
      s->tlm_phase_car  = dp_tlm_probe (t, ph_car, d);
      s->tlm_phase_code = dp_tlm_probe (t, ph_code, d);
      if (s->tlm_ho_src < 0 || s->tlm_cn0 < 0 || s->tlm_phase_car < 0
          || s->tlm_phase_code < 0)
        r = DP_ERR_INVALID;
    }
  /* The loop control the two flags drive: had_lock, the coast and the
     hold point's re-mark, once a code period where it is decided; and the
     release clock against its confirm interval, once a call. */
  if (r == DP_OK)
    {
      s->tlm_had_lock = dp_tlm_probe (t, had_lock, d);
      s->tlm_coast    = dp_tlm_probe (t, coast, d);
      s->tlm_hold     = dp_tlm_probe (t, hold, d);
      s->tlm_release  = dp_tlm_probe (t, release, d);
      if (s->tlm_had_lock < 0 || s->tlm_coast < 0 || s->tlm_hold < 0
          || s->tlm_release < 0)
        r = DP_ERR_INVALID;
    }
  /* The fine hand-over's estimate, its snr_db and its sums, once at the
     refine's decision. */
  if (r == DP_OK)
    {
      s->tlm_fine_hz  = dp_tlm_probe (t, fine_hz, d);
      s->tlm_fine_snr = dp_tlm_probe (t, fine_snr, d);
      s->tlm_fine_n   = dp_tlm_probe (t, fine_n, d);
      if (s->tlm_fine_hz < 0 || s->tlm_fine_snr < 0 || s->tlm_fine_n < 0)
        r = DP_ERR_INVALID;
    }
  /* Each emitted symbol's strobe on the input clock (doppler#3177).
     Registered last, so every probe before it keeps the id it had. */
  if (r == DP_OK)
    {
      s->tlm_sym_t = dp_tlm_probe (t, sym_t, d);
      if (s->tlm_sym_t < 0)
        r = DP_ERR_INVALID;
    }
  /* The refine as it collects, and the epoch every record above belongs to
     (doppler#4079). */
  if (r == DP_OK)
    {
      s->tlm_fine_i    = dp_tlm_probe (t, fine_i, d);
      s->tlm_fine_q    = dp_tlm_probe (t, fine_q, d);
      s->tlm_fine_fill = dp_tlm_probe (t, fine_fill, d);
      s->tlm_fine_thr  = dp_tlm_probe (t, fine_thr, d);
      s->tlm_epoch_n   = dp_tlm_probe (t, epoch_n, d);
      s->tlm_epoch_t   = dp_tlm_probe (t, epoch_t, d);
      if (s->tlm_fine_i < 0 || s->tlm_fine_q < 0 || s->tlm_fine_fill < 0
          || s->tlm_fine_thr < 0 || s->tlm_epoch_n < 0 || s->tlm_epoch_t < 0)
        r = DP_ERR_INVALID;
      if (r == DP_OK && s->acq)
        {
          s->tlm_acq_fill = dp_tlm_probe (t, acq_fill, d);
          if (s->tlm_acq_fill < 0)
            r = DP_ERR_INVALID;
        }
    }
  return r;
}

/* Detach every loop. The request itself is the caller's to clear. */
static void
adr_tlm_detach (dp_async_dsss_receiver_state_t *s)
{
  const char *p = s->tlm_prefix;
  (void)dp_carrier_nda_set_telemetry (&s->car, NULL, p, 1);
  (void)dp_carrier_nda_set_telemetry (&s->car_held, NULL, p, 1);
  (void)dp_dll_set_telemetry (s->dll, NULL, p, 1);
  (void)dp_dll_set_steer_telemetry (s->dll, NULL, p, 1);
  (void)dp_RateConverter_set_telemetry (s->rc, NULL, p, 1);
  (void)dp_mpsk_receiver_set_telemetry (s->rx, NULL, p, 1);
  (void)dp_ratesync_loop_set_filter_telemetry (&s->rx->l.timing, NULL, p, 1);
  if (s->acq)
    (void)dp_correlator_set_telemetry (s->acq, NULL, p, 1, NULL);
  if (s->ca)
    (void)dp_carrier_acq_set_telemetry (s->ca, NULL, p, 1);
  s->tlm_sym_lock = s->tlm_sym_locked = -1;
  s->tlm_sym_num = s->tlm_sym_den = -1;
  s->tlm_state = s->tlm_handover = s->tlm_refused = -1;
  s->tlm_ho_src = s->tlm_cn0 = s->tlm_phase_car = s->tlm_phase_code = -1;
  s->tlm_had_lock = s->tlm_coast = s->tlm_hold = s->tlm_release = -1;
  s->tlm_fine_hz = s->tlm_fine_snr = s->tlm_fine_n = -1;
  s->tlm_fine_i = s->tlm_fine_q = s->tlm_fine_fill = s->tlm_fine_thr = -1;
  s->tlm_epoch_n = s->tlm_epoch_t = s->tlm_acq_fill = -1;
  s->tlm_sym_t                                      = -1;
}

/* ── The epoch count, "<prefix>.epoch.n" and ".epoch.t" (doppler#4079) ──
 *
 * One number for every code period since the count began, whichever
 * despreader closed it, so records of the search, the refine and the
 * tracking loops share one axis. Runs only while attached, reads the
 * despreaders and writes nothing they read. */

/* The epochs one block of a despreader's input closed. */
typedef struct
{
  double wraps[3]; /* where the code NCO wrapped, input-sample times     */
  size_t n_wraps;  /* how many times it did                              */
  size_t n_closed; /* epochs the Dll closed, from what it emitted        */
  int    placed;   /* the two agree, so each close is one of the wraps   */
} adr_epochs_t;

/* The count starts over: number 0 is the next sample the receiver sees. */
static void
adr_epoch_restart (dp_async_dsss_receiver_state_t *s)
{
  s->ep_n = s->ep_last = 0;
  s->ep_t              = (double)s->samples_in;
  s->ep_free           = 1;
}

/* Report one close. @p t is where, an input-sample time, NaN when it cannot
   be placed. A placed epoch is numbered by its distance from the last placed
   one, in nominal periods, not by adding one: a despreader that starts over
   (the hand-over) may close the epoch its predecessor closed, or begin just
   after a boundary neither of them closed, and the count must say so. The
   one exception is a seed, which moves the grid by any fraction of a period:
   its first epoch is always a new one. */
static void
adr_epoch_close (dp_async_dsss_receiver_state_t *s, double t)
{
  if (isfinite (t))
    {
      const double period = (double)s->code_len * s->spc;
      int64_t      step   = (int64_t)llround ((t - s->ep_t) / period);
      if (s->ep_free && step < 1)
        step = 1;
      s->ep_n += step;
      s->ep_t    = t;
      s->ep_last = s->ep_n;
      s->ep_free = 0;
    }
  else
    s->ep_last++;
  dp_tlm_emit (s->tlm, s->tlm_epoch_n, (double)s->ep_last);
  dp_tlm_emit (s->tlm, s->tlm_epoch_t, t - (double)s->call_in0);
}

/* With no despreader running the count goes on by the nominal period, up to
   input sample @p upto. */
static void
adr_epoch_idle (dp_async_dsss_receiver_state_t *s, double upto)
{
  const double period = (double)s->code_len * s->spc;
  while (s->ep_t + period <= upto)
    adr_epoch_close (s, s->ep_t + period);
  s->ep_free = 1;
}

/* A despreader's block starts at @p t0: if it is its first, the count first
   runs up to there. */
static void
adr_epoch_begin (dp_async_dsss_receiver_state_t *s, double t0)
{
  if (s->ep_free != 1)
    return;
  adr_epoch_idle (s, t0);
  s->ep_free = 2;
}

/* Report the @p e-th epoch the block closed. */
static void
adr_epoch_report (dp_async_dsss_receiver_state_t *s, const adr_epochs_t *ep,
                  size_t e)
{
  adr_epoch_close (s, ep->placed ? ep->wraps[e] : NAN);
}

/* Size the track chain's per-period scratch for the chain just built. One
 * output per input sample bounds the Dll; the resampler's output is that
 * times its rate plus its own margin. Grow-only, so a regrid to a lower
 * rate leaves the larger buffer in place rather than churning. */
static void
adr_size_track_scratch (dp_async_dsss_receiver_state_t *s)
{
  size_t need_dll = s->tsamps;
  size_t need_rc  = (size_t)((double)s->tsamps * s->rc->rate) + 64;
  if (s->track_dll_out_cap < need_dll)
    {
      free (s->track_dll_out_buf);
      s->track_dll_out_buf
          = dp_xmallocn (need_dll, sizeof *s->track_dll_out_buf);
      s->track_dll_out_cap = need_dll;
    }
  if (s->track_rc_out_cap < need_rc)
    {
      free (s->track_rc_out_buf);
      s->track_rc_out_buf = dp_xmallocn (need_rc, sizeof *s->track_rc_out_buf);
      s->track_rc_out_cap = need_rc;
    }
}

/* ── The strobe-time probe (doppler#3177) ──────────────────────────────────
 *
 * "<prefix>.sym.t" is each emitted symbol's strobe on the receiver's INPUT
 * clock: where in the pushed samples the decided symbol's energy sits. The
 * demodulator's own probes place its strobe only on its terminal stage's
 * clock, which leaves out the code loop and the stream between them, so
 * three maps are composed here, each the one its stage owns:
 *
 * 1. MpskReceiver's strobe on ITS input (dp__mpsk_receiver_steps_at()):
 *    the terminal resampler's tick, less its cascade's group delay;
 * 2. the rate converter between the Dll and the demodulator, which nothing
 *    steers, so its output k carries partial k / rate - G (its own
 *    contract, dp_RateConverter_get_group_delay());
 * 3. the Dll's partials on the input clock. Partial j of an epoch spans
 *    chips j to j + 1 segments of the code period that ends at the code
 *    NCO's wrap, so its centre sits (j + 0.5) / w of the way from the wrap
 *    before to that wrap. A wrap's time is read off the NCO's phase before
 *    and after each period, linear in between: the loop steers the rate by
 *    parts per million a period, so the line is good to far under a sample.
 *    This is the map that carries the code loop's own error onto the input
 *    clock -- the reason the probe exists.
 *
 * Every map only reads. Nothing here steers, and the symbols are the
 * chain's either way (test_async_dsss_receiver_core.c holds both). */

/* Size the ring and start the maps for the chain just built. The ring must
   reach back as far as a strobe's content can lie behind the newest
   partial: the converter's group delay and count lag, the demodulator's
   group delay carried back through the converter's rate, two of its
   symbols, and two epochs of batching (an epoch's partials arrive at once,
   at its close). */
static void
adr_strobe_build (dp_async_dsss_receiver_state_t *s)
{
  const double rate  = s->rc->rate;
  const double rc_gd = dp_RateConverter_get_group_delay (s->rc);
  const double rx_gd = dp_RateConverter_get_group_delay (s->rx->fe.c->rc);
  const double need  = rc_gd + dp_RateConverter_get_count_lag (s->rc)
                       + (rx_gd + 2.0 * (double)s->sps) / rate
                       + 2.0 * (double)s->segments + 16.0;
  size_t       cap   = 64;
  while ((double)cap < need)
    cap <<= 1;
  if (s->pt_cap != cap)
    {
      free (s->pt_ring);
      s->pt_ring = dp_xmallocn (cap, sizeof *s->pt_ring);
      s->pt_cap  = cap;
    }
  s->pt_n      = 0;
  s->pt_rc_out = 0;
  s->pt_wrap_t = NAN;
  s->pt_rc_gd  = rc_gd;
  s->pt_valid  = 1;
}

/* Where one period's Dll call closed its epochs. @p t0 is the
   period's first sample on the input clock, @p ph0 and @p ph1 the code
   NCO's phase there and at the sample after the period, @p n_out the
   partials it emitted, @p w to an epoch. A period holds
   one wrap, or none or two as the code clock slides past the period grid;
   each epoch the call closed ends at one of them, in order. A count that
   does not match (a move across the wrap, which re-times an epoch) leaves
   them unplaced. */
static adr_epochs_t
adr_epochs (const dp_async_dsss_receiver_state_t *s, double t0, double ph0,
            double ph1, size_t n_out, size_t w)
{
  const double L = (double)s->code_len;
  /* The advance over the period, unwrapped: about one code length, so a
     difference within half a code of it is the one that happened. */
  const double d   = dp_fmod_pos (ph1 - ph0, L);
  const double adv = d < 0.5 * L ? d + L : d;
  adr_epochs_t ep;
  ep.n_wraps = 0;
  for (double c = L; c <= ph0 + adv && ep.n_wraps < 3; c += L)
    if (c > ph0)
      ep.wraps[ep.n_wraps++] = t0 + (double)s->tsamps * (c - ph0) / adv;
  ep.n_closed = n_out / w;
  ep.placed   = n_out % w == 0 && ep.n_closed == ep.n_wraps;
  return ep;
}

/* Place the partials one period's Dll call emitted (map 3), each epoch's
   between the wraps that bound it. Epochs that are not placed place their
   partials as NaN, never as a guess. */
static void
adr_strobe_partials (dp_async_dsss_receiver_state_t *s, const adr_epochs_t *ep,
                     size_t n_out)
{
  const size_t w = s->segments;
  if (ep->placed)
    for (size_t e = 0; e < ep->n_wraps; e++)
      {
        const double start = s->pt_wrap_t, end = ep->wraps[e];
        for (size_t j = 0; j < w; j++)
          s->pt_ring[s->pt_n++ & (s->pt_cap - 1)]
              = start + ((double)j + 0.5) / (double)w * (end - start);
        s->pt_wrap_t = end;
      }
  else
    {
      for (size_t k = 0; k < n_out; k++)
        s->pt_ring[s->pt_n++ & (s->pt_cap - 1)] = NAN;
      if (ep->n_wraps)
        s->pt_wrap_t = ep->wraps[ep->n_wraps - 1];
    }
}

/* The input-sample time of a strobe whose content sits at @p m on the
   demodulator's input (the converter's output count since the build,
   fractional): back through the converter (map 2), then between the
   partials (map 3). NaN when the partials it falls between are not in the
   ring, or were placed as NaN. */
static double
adr_strobe_time (const dp_async_dsss_receiver_state_t *s, double m)
{
  if (!s->pt_valid || !isfinite (m))
    return NAN;
  const double p = m / s->rc->rate - s->pt_rc_gd;
  if (!(p >= 0.0))
    return NAN;
  const double   f  = floor (p);
  const uint64_t j0 = (uint64_t)f;
  if (j0 + 1 >= s->pt_n || s->pt_n - j0 > s->pt_cap)
    return NAN;
  const double a = s->pt_ring[j0 & (s->pt_cap - 1)];
  const double b = s->pt_ring[(j0 + 1) & (s->pt_cap - 1)];
  return a + (p - f) * (b - a);
}

/* Whether this call does the probe's per-symbol work: attached, and not
   silenced by the test hook. */
static int
adr_strobe_on (const dp_async_dsss_receiver_state_t *s)
{
  return s->tlm && s->tlm_sym_t >= 0 && !s->sym_t_off;
}

/* Start the live chain from a hand-over's phase and Doppler, in place:
 * every loop is reset, and what depends on the seed is set again. create(),
 * reset(), a seed, the hand-over and a new grid all run this one function,
 * so a chain that has tracked before starts as a new one does. The loops
 * keep their telemetry attachment. Allocates nothing. */
static void
adr_seed_track_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                      double doppler_hz_est)
{
  s->dll->seed_chip = chip_phase;
  dp_dll_reset (s->dll);
  /* The rule adr_rebuild_track_chain() sized: configure_lock_raw() retunes
     the pass it is called in, not the ones after it. */
  dp_dll_configure_lock_raw (s->dll, s->code_rule.up_thresh,
                             s->code_rule.down_thresh, s->code_n_looks,
                             s->code_lock_alpha, s->code_rule.n_up,
                             s->code_rule.n_down);
  /* Carrier->code aiding: the code-rate Doppler is coupled to the carrier
     offset through the same v/c, so feed the refined carrier estimate into
     the code NCO's rate. The discriminator alone cannot pull in that
     constant rate offset at low SNR (~24.6 chips/s at 20 kHz / 2.5 GHz), so
     unaided the code loop walks off even with a correct carrier. Off when
     carrier_freq_hz == 0 (a pure baseband offset with no clock dilation). */
  dp_dll_set_rate_aid (s->dll, s->carrier_freq_hz > 0.0
                                   ? doppler_hz_est / s->carrier_freq_hz
                                   : 0.0);

  /* The first hold point is the seed: no rate of the loop's own, and the
     aid (adr_track_period()). */
  dp_dll_hold_here (s->dll);

  dp_RateConverter_reset (s->rc);
  dp_mpsk_receiver_reset (s->rx);

  /* Per-CODE-PERIOD cadence (tsamps = one whole period), matching
   * dsss_receiver_core.c's own mechanism -- NOT once per dp_dll_steps()
   * partial. The carrier discriminator combines the whole period's coherent-
   * I&D partials (a non-data-aided squaring combine, adr_track_period()) into
   * one full-period error; a per-partial cadence would shrink each update's
   * integration by `segments`, too weak/noisy to steer a clean carrier
   * estimate. Pure PLL, no FLL (bn_fll = 0 below). */
  double front_end_rate = s->chip_rate * (double)s->spc;
  /* carrier_nda at M = 2 through its composition API: the receiver wipes
     each period (dp_lo_mix_down) and hands it the Dll's window sum
     once a period (dp_carrier_nda_update), so its update period is the
     period's samples, and its arm (sps 8, n 1) is never stepped. The unit
     denominator divides the error by the window sum's signal power,
     averaged at DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA less the Dll's window noise,
     clamped below at the design point's share (car_gamma). The lock is the
     ratio of sums of I^2 - Q^2 over I^2 + Q^2 on blocks of car_blk
     updates (never 0: create() refuses a design it cannot size), at Pfa
     DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, with adr_size_loop_locks()'s counts. Every
     option is a valid configuration create() vouched for, so a refusal
     here is a defect. */
  /* Zeroed first, padding included: the loop is copied into car_held whole,
     and both blobs are whole-struct snapshots. */
  const dp_carrier_nda_tlm_t tlm = s->car.tlm;
  memset (&s->car, 0, sizeof s->car);
  dp_carrier_nda_init (&s->car, s->bn_carrier, 0.707,
                       doppler_hz_est / front_end_rate, 8, 1, 2);
  if (dp_carrier_nda_set_update_period (&s->car, (double)s->tsamps) != DP_OK
      || dp_carrier_nda_set_denominator (&s->car, DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA,
                                         s->car_gamma)
             != DP_OK
      || dp_carrier_nda_set_block_lock (&s->car, s->car_blk,
                                        DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, s->car_up,
                                        s->car_down)
             != DP_OK)
    abort ();
  s->car.tlm  = tlm;
  s->car_held = s->car;

  s->had_lock      = 0; /* a fresh chain pulls in before it may coast */
  s->car_coasting  = 0;
  s->car_carry_len = 0;
  adr_strobe_build (s);
  adr_reset_lock (s); /* fresh symbol-lock per pass */
}

/* Put a live chain of a new grid in place of the one held, and start it.
 * create() and configure_chain_raw() only: a seed keeps the grid, so it
 * restarts the chain it has (adr_seed_track_chain()). */
static void
adr_rebuild_track_chain (dp_async_dsss_receiver_state_t *s, double chip_phase,
                         double doppler_hz_est, size_t segments, size_t sps,
                         int n)
{
  dp_dll_state_t           *dll = NULL;
  dp_RateConverter_state_t *rc  = NULL;
  dp_mpsk_receiver_state_t *rx  = NULL;
  adr_build_track_chain (s, segments, sps, n, &dll, &rc, &rx);
  adr_free_track_chain (s);
  s->dll             = dll;
  s->rc              = rc;
  s->rx              = rx;
  s->segments        = segments;
  s->sps             = sps;
  s->n               = n;
  s->code_rule       = dp_dll_get_lock_rule (dll);
  s->code_n_looks    = dll->n_looks;
  s->code_lock_alpha = dll->lock_alpha;
  adr_size_track_scratch (s);
  adr_prime_rc (s->rc, segments, s->track_dll_out_buf, s->track_dll_out_cap,
                s->track_rc_out_buf, s->track_rc_out_cap);
  adr_seed_track_chain (s, chip_phase, doppler_hz_est);
  /* The new loops report under the names the old ones did, so the
     attachment -- and every probe id -- survives. Same names, so nothing new
     registers and this cannot fill the table. */
  if (s->tlm)
    (void)adr_tlm_attach (s);
}

/* The residual-carrier estimator on a despread stream at `target_rate`
 * samples per second -- the refine chain's. The resolution is
 * refine_samples_per_symbol * symbol_rate / refine_n_fft, the design SNR the
 * derated C/N0's; adr_refine_dwell() floors its dwell at refine_min_blocks
 * (#1265,
 * docs/design/async-dsss-receiver-measurements.md §12.16: det_n_noncoh sized
 * it for detection at the derated C/N0, two blocks at 45 dB-Hz with the
 * shipped margin, while the estimate's noise the chain must pull in from is
 * 210 Hz there and 77 at seven), bounded by the give-up cap. */
static dp_carrier_acq_state_t *
adr_new_carrier_acq (const dp_async_dsss_receiver_state_t *s,
                     double                                target_rate)
{
  /* design_snr/resolution_hz: freq_refine.refine_seed_carrier_acq()'s own
   * formula, ported verbatim (see objects/async_dsss_receiver.toml's
   * refine_design_margin_db doc comment for why this empirical derating
   * is used as-is rather than re-derived). */
  double effective_cn0_dbhz = s->cn0_dbhz - s->refine_design_margin_db;
  double design_snr    = dp_det_cn0_to_snr (effective_cn0_dbhz, target_rate);
  double resolution_hz = (double)s->refine_samples_per_symbol * s->symbol_rate
                         / (double)s->refine_n_fft;
  dp_carrier_acq_state_t *ca = dp_xnn (dp_carrier_acq_create (
      target_rate, s->symbol_rate, resolution_hz, s->refine_zero_pad,
      DP_PSD_WINDOW_HANN, 0.0f, NULL, 0, s->pfa, s->pd, design_snr,
      s->refine_sequential, s->refine_max_n_blocks));
  return ca;
}

/* One code period, mixed down by the refine's LO, through refine_dll, and its
 * dumps to the estimator: the fine hand-over's sums, or where that is off
 * refine_rc -> CarrierAcquisition. `period` must be exactly s->tsamps samples.
 * dp_carrier_acq_steps() is documented as a no-op once ready (or the
 * give-up cap) is reached, so calling it past that point is harmless.
 *
 * `refine_dll` MUST oversample the epoch: with asynchronous data the
 * residual carrier rides a ~symbol_rate-wide data-modulated spectrum, and
 * CarrierAcquisition's PSDMF can only locate its centre if that spectrum is
 * sampled above its Nyquist. `dp_dll_lookback_segments(refine_max_error_db)`
 * splits each epoch into `refine_segments` coherent integrate-and-dump
 * windows -- each window is phase-coherent internally (what the per-block
 * FFT consumes), and the several windows per epoch raise the despread rate
 * to `refine_segments * epoch_rate`, comfortably above the data bandwidth
 * before refine_rc feeds the estimator. The degenerate `segments=1` (one
 * dump per epoch, ~epoch_rate ~= 1 sample/symbol here) undersamples that
 * spectrum: any nonzero coarse-handoff residual aliases, and the estimate
 * collapses to near-DC. See objects/async_dsss_receiver.toml's
 * refine_max_error_db comment. */
static void
adr_refine_period (dp_async_dsss_receiver_state_t *s,
                   const float _Complex *period, double t0)
{
  if (s->tlm)
    adr_epoch_begin (s, t0);
  dp_lo_mix_down (&s->refine_lo, period, s->tsamps, 0.0, s->car_wiped_buf,
                  s->tsamps);

  const double ph0 = dp_dll_get_code_phase (s->refine_dll);
  size_t n_dll = dp_dll_steps (s->refine_dll, s->car_wiped_buf, s->tsamps,
                               s->refine_dll_out_buf, s->refine_dll_out_cap);
  if (n_dll == 0)
    return;
  const adr_epochs_t ep
      = adr_epochs (s, t0, ph0, dp_dll_get_code_phase (s->refine_dll), n_dll,
                    s->refine_segments);
  /* The fine hand-over's sums: the Dll's dumps (refine_segments an epoch,
     disjoint, adding up to the window) summed in groups to fine.k a
     period, raised to the M-th power (M = 2: squared), buffered. The
     summation is the anti-alias filter and the dump the decimator. */
  if (s->fine_on)
    {
      const size_t grp = s->refine_segments / (size_t)s->fine.k;
      const size_t add = n_dll / grp;
      if (s->fine_n + add > s->fine_cap)
        {
          /* Full: drop the oldest, so the buffer is the latest dwell. */
          const size_t drop = s->fine_n + add - s->fine_cap;
          memmove (s->fine_buf, s->fine_buf + drop,
                   (s->fine_n - drop) * sizeof *s->fine_buf);
          s->fine_n -= drop;
        }
      for (size_t i = 0; i + grp <= n_dll; i += grp)
        {
          float _Complex z = 0.0f;
          for (size_t j = 0; j < grp; j++)
            z += s->refine_dll_out_buf[i + j];
          s->fine_buf[s->fine_n++] = z * z;
          if (s->tlm)
            {
              /* The sum as collected, a mean over its dumps, so on the
                 Dll's own output level; then, with an epoch's last, how
                 much of the dwell is in and the epoch itself. */
              dp_tlm_emit (s->tlm, s->tlm_fine_i,
                           (double)crealf (z) / (double)grp);
              dp_tlm_emit (s->tlm, s->tlm_fine_q,
                           (double)cimagf (z) / (double)grp);
              if ((i + grp) % s->refine_segments == 0)
                {
                  dp_tlm_emit (s->tlm, s->tlm_fine_fill,
                               (double)(s->refine_periods + 1)
                                   / (double)s->refine_dwell_periods);
                  adr_epoch_report (s, &ep, i / s->refine_segments);
                }
            }
        }
      return;
    }

  size_t n_rc
      = dp_RateConverter_execute (s->refine_rc, s->refine_dll_out_buf, n_dll,
                                  s->refine_rc_out_buf, s->refine_rc_out_cap);
  if (n_rc)
    dp_carrier_acq_steps (s->ca, s->refine_rc_out_buf, n_rc);
  if (s->tlm)
    for (size_t e = 0; e < ep.n_closed; e++)
      adr_epoch_report (s, &ep, e);
}

/* The refine has decided: the fine hand-over's dwell is in, counted in code
 * periods; or, where that is off, CarrierAcquisition's estimate is ready or it
 * has given up at its block cap. The one test both the period loop below and
 * steps() ask, so the loop stops exactly where steps() hands over. */
static int
adr_refine_decided (const dp_async_dsss_receiver_state_t *s)
{
  if (s->fine_on)
    return s->refine_periods >= s->refine_dwell_periods;
  const dp_carrier_acq_state_t *ca = s->ca;
  const size_t cap = ca->sequential ? ca->max_n_blocks : ca->dwell_target;
  return ca->ready || ca->n_blocks >= cap;
}

int
dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state)
{
  return adr_refine_decided (state);
}

/* The first sample a live chain can start on at or past @p at: the smallest
 * ceil(k * period), k whole periods from the hand-off, that is >= at. With a
 * fractional period (17.5) the starts are 0, 18, 35, 53 ...; the phase
 * carries each one's fraction (adr_handover_phase()). The same rounding as
 * the hand-over's estimate, `ceil(k * period - 1e-9)`. The first guess is
 * within one of k, so each loop runs at most once or twice. */
static uint64_t
adr_period_start_at (double period, uint64_t at)
{
  uint64_t k = (uint64_t)floor ((double)at / period);
  while (k > 0 && (uint64_t)ceil ((double)(k - 1) * period - 1e-9) >= at)
    k--;
  while ((uint64_t)ceil ((double)k * period - 1e-9) < at)
    k++;
  return (uint64_t)ceil ((double)k * period - 1e-9);
}

/* The live chain's first sample, counted from the hand-off, once the refine
 * has decided: the first at or past the dwell that is a whole number of code
 * periods. A whole period is zero net code phase on the nominal clock, so the
 * phase there is the hand-off's plus the dilation (adr_handover_phase()); any
 * other start is misaligned from its first sample. The period, code_len * spc
 * samples, need not be whole, and the phase carries what its fraction leaves.
 *
 * The fine hand-over counts the dwell in periods. CarrierAcquisition counts
 * blocks behind a RateConverter, which has no exact correspondence to raw
 * samples, so there it is the blocks' time (refine_n_fft samples a block, not
 * `ca->nfft`, the padded transform). */
static uint64_t
adr_refine_start (const dp_async_dsss_receiver_state_t *s)
{
  const double period = (double)s->code_len * s->spc;
  if (s->fine_on)
    return (uint64_t)ceil ((double)s->refine_dwell_periods * period - 1e-9);
  const double elapsed_s
      = (double)s->ca->n_blocks * (double)s->refine_n_fft
        / ((double)s->refine_samples_per_symbol * s->symbol_rate);
  const double dwell
      = (double)llround (elapsed_s * s->chip_rate * (double)s->spc);
  return (uint64_t)ceil (ceil (dwell / period - 1e-9) * period - 1e-9);
}

/* Keep a refine call's input in the hand-over's ring: its last
 * refine_hist_cap samples at most, so one bounded copy a call. */
static void
adr_refine_hist_push (dp_async_dsss_receiver_state_t *s,
                      const float _Complex *x, size_t x_len)
{
  const size_t cap = s->refine_hist_cap;
  if (x_len >= cap)
    {
      memcpy (s->refine_hist, x + x_len - cap, cap * sizeof *x);
      s->refine_hist_head = 0;
      s->refine_hist_len  = cap;
      return;
    }
  const size_t first
      = cap - s->refine_hist_head < x_len ? cap - s->refine_hist_head : x_len;
  memcpy (s->refine_hist + s->refine_hist_head, x, first * sizeof *x);
  memcpy (s->refine_hist, x + first, (x_len - first) * sizeof *x);
  s->refine_hist_head = (s->refine_hist_head + x_len) % cap;
  s->refine_hist_len
      = s->refine_hist_len + x_len < cap ? s->refine_hist_len + x_len : cap;
}

/* The ring's newest @p n samples, oldest first, into @p dst (n <= len). */
static void
adr_refine_hist_tail (const dp_async_dsss_receiver_state_t *s,
                      float _Complex *dst, size_t n)
{
  const size_t cap   = s->refine_hist_cap;
  const size_t start = (s->refine_hist_head + cap - n) % cap;
  const size_t first = cap - start < n ? cap - start : n;
  memcpy (dst, s->refine_hist + start, first * sizeof *dst);
  memcpy (dst + first, s->refine_hist, (n - first) * sizeof *dst);
}

/* Refine-stage entry point: buffer raw samples into whole `tsamps`-sample
 * periods (the shared car_carry_buf -- refine and track never run
 * concurrently) and run adr_refine_period() on each complete one, up to
 * the period the refine decides in. The rest of the call is the tracking
 * chain's: steps() feeds it the tail, so folding it here too would pay for
 * those samples twice (#2395). Returns how many of x the refine took: all
 * of them until it decides, up to the end of the period it decides in on
 * that call, and none after. */
static size_t
adr_process_refine (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
                    size_t x_len)
{
  size_t pos = 0;
  /* x[0] on the input clock, as adr_track_chain() counts it. */
  const double x0 = (double)(s->samples_in - x_len);

  if (s->car_carry_len > 0)
    {
      size_t       need = s->tsamps - s->car_carry_len;
      size_t       take = (need <= x_len) ? need : x_len;
      const double t0   = x0 - (double)s->car_carry_len;
      memcpy (s->car_carry_buf + s->car_carry_len, x, take * sizeof (*x));
      s->car_carry_len += take;
      pos = take;
      if (s->car_carry_len < s->tsamps)
        return pos;
      adr_refine_period (s, s->car_carry_buf, t0);
      s->refine_periods++;
      s->car_carry_len = 0;
    }

  while (pos + s->tsamps <= x_len && !adr_refine_decided (s))
    {
      adr_refine_period (s, x + pos, x0 + (double)pos);
      s->refine_periods++;
      pos += s->tsamps;
    }

  /* Decided: the rest of x is the tracking chain's tail, which steps()
     feeds it, and the track rebuild clears this buffer. Buffering it here
     would also overrun car_carry_buf, which holds at most one period: only
     a loop that consumed every whole period leaves less than one. */
  if (adr_refine_decided (s))
    {
      s->car_carry_len = 0;
      return pos;
    }
  size_t leftover = x_len - pos;
  if (leftover > 0)
    memcpy (s->car_carry_buf, x + pos, leftover * sizeof (*x));
  s->car_carry_len = leftover;
  return x_len;
}

/* One carrier-wiped code period through the Dll -> at most ONE
 * dp_carrier_nda_update() a period, on the period's code-period window (the
 * coherent sum the look-back picked, dp_dll_get_window_sum()): the M = 2
 * error removes the data with no sign decision, and the window does not
 * span a data transition. It runs PRE-despread, so despreading stays coherent:
 * the "unfreeze and track loop 1" step of coarse -> freeze -> refine -> track.
 * The Dll's emitted partials are the despread symbol stream this object
 * hands to RateConverter/MpskReceiver; they go to dll_out (capacity
 * max_out), and the count is returned. */
static size_t
adr_track_period (dp_async_dsss_receiver_state_t *s,
                  const float _Complex *period, double t0,
                  float _Complex *dll_out, size_t max_out, adr_epochs_t *ep)
{
  /* The coast (#1271). Once locked in this stint, BOTH flags down means
     the emitter is gone or faded, and both loops hold what they settled
     on with both flags up, their lock detectors still looking; one flag
     down is a degrade and the loops run. Left running on noise, a
     departed receiver's Dll free-runs at whatever its filter holds
     (measured: up to 90 chips per second), sweeps through every live
     emitter's code phase and can capture one that crosses slowly enough,
     its code flag then flickering on a neighbour and restarting the
     release clock for as long as it follows it. A genuine return lands
     on the held replica, lights a flag, and both loops run again on it;
     a neighbour that lights the code flag as it passes steers the loops
     for the blip and no more -- the hold point is marked with both flags
     up (dp_dll_hold_here, car_held), so what a blip steers is dropped on
     re-entry (measured: a neighbour 2 kHz off crossing at 4 chips per
     second, 8-10 blips, no follow). Holding on ONE flag down was tried
     and measured wrong: two live emitters 475 Hz apart crossing at a chip
     per second degrade both receivers' symbol flags, and a code loop held
     through that cannot re-centre on its own emitter afterwards -- both
     flags then stay down for the rest of the watch, a false loss. Run,
     it rides the crossing out (code lock held in 5 of 6 trials). A
     strong neighbour that crosses slowly enough (at 415.1-B-1 and 10 dB, up
     to 2 kHz off; measurements 12.34) can lock the carrier, and to a
     receiver on its own that IS a return --
     the parallel controller, which knows that emitter is held, is where it
     is told apart (#1275). Before the first lock the loops must run: that is
     the pull-in. */
  const int code_up   = dp_dll_get_locked (s->dll),
            sym_up    = s->rx->l.car_lock.locked;
  int       code_mark = 0;
  if (code_up && sym_up)
    {
      s->had_lock = 1;
      s->car_held = s->car;
      /* With the carrier's aid the mark stays at the seed's, for good: the
         aid is the code's whole Doppler, so what the integrator holds is
         the loop's own swing or noise, and held through a dropout it walks
         the replica off (doppler#4086). A return is then pulled in from
         the seed's filter, with no rate in it.
         Without the aid only the integrator knows the clock, so the mark
         follows it from the first period with both flags up. Early in a lock
         the rate still swings, past a chip a second, and a dropout there is
         often lost; the seed's rate is no better, since it is off by all of
         the clock's offset (doppler#4090). */
      code_mark = s->carrier_freq_hz <= 0.0;
      if (code_mark)
        dp_dll_hold_here (s->dll);
    }
  const int car_coast = s->had_lock && !code_up && !sym_up;
  if (car_coast && !s->car_coasting)
    {
      const uint32_t ph = dp_lo_get_phase (&s->car.nco);
      /* The hold point, run on its integrator: car_held's command still
         carries its last update's proportional step, which the NCO would
         otherwise repeat every update interval of the coast. */
      s->car = s->car_held;
      /* The hold point's frequency, but the oscillator runs on from the
         phase it has: the held one is as old as the last period with both
         flags up, and going back to it would throw the carrier's phase away
         (doppler#4091). */
      dp_lo_set_phase (&s->car.nco, ph);
      dp_carrier_nda_hold (&s->car);
      /* No look reaches the detector in a coast, so it claims nothing. */
      dp_lockdet_reset (&s->car.lockdet);
    }
  s->car_coasting = car_coast;
  dp_dll_set_coast (s->dll, s->had_lock && !code_up && !sym_up);
  if (s->tlm && s->tlm_coast >= 0)
    {
      dp_tlm_emit (s->tlm, s->tlm_had_lock, (double)s->had_lock);
      dp_tlm_emit (s->tlm, s->tlm_coast, (double)car_coast);
      dp_tlm_emit (s->tlm, s->tlm_hold, (double)code_mark);
    }
  /* The period's wipe-off at the loop's last command: what
     dp_carrier_nda_wipeoff() does a sample at a time, nearer exact. */
  dp_lo_mix_down (&s->car.nco, period, s->tsamps, s->car.ctl_cyc,
                  s->car_wiped_buf, s->tsamps);
  const double ph0 = dp_dll_get_code_phase (s->dll);
  size_t       n_out
      = dp_dll_steps (s->dll, s->car_wiped_buf, s->tsamps, dll_out, max_out);
  *ep = adr_epochs (s, t0, ph0, dp_dll_get_code_phase (s->dll), n_out,
                    s->segments);
  adr_strobe_partials (s, ep, n_out);
  /* The Dll emits nothing until an epoch closes, then that epoch's dumps
     (or, with one segment, one output), so n_out > 0 is exactly "a new
     window sum exists" (dll_core.c's epoch close). A block that closes two
     epochs updates once, on the later sum. */
  const int update = n_out > 0 && !car_coast;
  if (update)
    {
      /* The carrier loop's update: the one coherent sum over the
         code-period window the Dll's look-back picked this period
         (dp_dll_get_window_sum()), a transition-free window whenever a
         symbol is at least a code period, which create() requires. Its
         M = 2 error Im(w^2) removes the BPSK data (d^2 = 1) with no sign
         decision, and is divided by the window's signal power: the
         running average of |w|^2 less the Dll's noise on the window
         sum's scale (dp_dll_get_window_noise()). The lock's ratio of sums
         is formed on the same w. */
      dp_carrier_nda_update (&s->car, dp_dll_get_window_sum (s->dll),
                          dp_dll_get_window_noise (s->dll));
      /* dp_carrier_nda_update() emits nothing: the composing caller flushes
         the loop's probes once per update. */
      if (s->car.tlm.ctx)
        dp_carrier_nda_tlm_flush (&s->car);
      /* Continuous carrier->code aiding: the pre-despread loop tracks the
         FULL carrier offset (including the use case's Doppler rate, R_env,
         11 Hz/s), so refresh the code NCO's rate bias from it every period.
         This keeps the initial build-time seed (dp_dll_set_rate_aid in
         adr_build_track_chain) fresh as the ramp drifts, and applies at the
         next period boundary (dll_set_rate_ aid only stores the field, never
         clobbers phase_inc). Off when carrier_freq_hz == 0. */
      if (s->carrier_freq_hz > 0.0)
        dp_dll_set_rate_aid (s->dll, dp_carrier_nda_get_norm_freq (&s->car)
                                         * (s->chip_rate * (double)s->spc)
                                         / s->carrier_freq_hz);
    }
  else
    {
      /* No update this period (a coast, or no epoch closed): the next
         period's wipe runs on the integrator, not on a repeat of the last
         update's proportional step. */
      dp_carrier_nda_hold (&s->car);
      /* A coasting loop still says what it holds, once an epoch as it does
         running. Its error and its lock statistic are not measured, so they
         are not reported. */
      if (n_out > 0 && s->car.tlm.ctx)
        {
          dp_tlm_emit (s->car.tlm.ctx, s->car.tlm.id_freq,
                       dp_carrier_nda_get_norm_freq (&s->car));
          dp_tlm_emit (s->car.tlm.ctx, s->car.tlm.id_locked,
                       (double)s->car.lockdet.locked);
        }
    }
  return n_out;
}

/* The symbol lock's records, one an emitted symbol: the demodulator's carrier
 * lock, which is the same test. Once a code period, not once a call: a symbol
 * is at least a period, so the @p k just emitted are the ones it stands for.
 */
static void
adr_sym_records (const dp_async_dsss_receiver_state_t *s, size_t k)
{
  if (!s->tlm || s->tlm_sym_lock < 0)
    return;
  const dp_mpsk_rx_loops_t *l = &s->rx->l;
  for (size_t i = 0; i < k; i++)
    {
      dp_tlm_emit (s->tlm, s->tlm_sym_lock, l->lock);
      dp_tlm_emit (s->tlm, s->tlm_sym_locked, (double)l->car_lock.locked);
      dp_tlm_emit (s->tlm, s->tlm_sym_num, l->blk_num);
      dp_tlm_emit (s->tlm, s->tlm_sym_den, l->blk_den);
    }
}

/* One carrier-wiped code period through the live chain: the Dll's
 * partials, resampled to MpskReceiver's rate, demodulated into `out`. Every
 * stage streams (state carries across calls), so running the chain a period
 * at a time is the same computation as a block at a time -- and it is what
 * lets the scratch be sized once per build instead of per push (#1192).
 * Returns the symbols written. */
static size_t
adr_track_period_chain (dp_async_dsss_receiver_state_t *s,
                        const float _Complex *period, double t0,
                        float _Complex *out, double *at, size_t max_out)
{
  adr_epochs_t ep;
  if (s->tlm)
    adr_epoch_begin (s, t0);
  size_t n_dll = adr_track_period (s, period, t0, s->track_dll_out_buf,
                                   s->track_dll_out_cap, &ep);
  size_t n_rc
      = dp_RateConverter_execute (s->rc, s->track_dll_out_buf, n_dll,
                                  s->track_rc_out_buf, s->track_rc_out_cap);
  const uint64_t m0 = s->pt_rc_out;
  s->pt_rc_out += n_rc;
  /* With the probe, the same symbols and each strobe's place on the
     demodulator's input (map 1), carried onto the receiver's (maps 2 and
     3). */
  const size_t n = at ? dp__mpsk_receiver_steps_at (s->rx, s->track_rc_out_buf,
                                                    n_rc, out, at, max_out)
                      : dp_mpsk_receiver_steps (s->rx, s->track_rc_out_buf,
                                                n_rc, out, max_out);
  adr_settle (s, out, n);
  adr_sym_records (s, n);
  /* Last, so it closes the group of records the period's stages emitted. */
  if (s->tlm)
    for (size_t e = 0; e < ep.n_closed; e++)
      adr_epoch_report (s, &ep, e);
  if (!at)
    return n;
  for (size_t k = 0; k < n; k++)
    at[k] = adr_strobe_time (s, (double)m0 + at[k]);
  return n;
}

static size_t
adr_track_chain (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
                 size_t x_len, float _Complex *out, size_t max_out)
{
  size_t emitted = 0;
  size_t pos     = 0;
  /* x[0] on the input clock: every tail this runs on ends where the call's
     input does (adr_steps_call()). */
  const double x0 = (double)(s->samples_in - x_len);
  double      *at = NULL;
  if (adr_strobe_on (s))
    {
      if (s->sym_t_cap < max_out)
        {
          free (s->sym_t_buf);
          s->sym_t_buf = dp_xmallocn (max_out, sizeof *s->sym_t_buf);
          s->sym_t_cap = max_out;
        }
      at = s->sym_t_buf;
    }

  if (s->car_carry_len > 0)
    {
      size_t       need = s->tsamps - s->car_carry_len;
      size_t       take = (need <= x_len) ? need : x_len;
      const double t0   = x0 - (double)s->car_carry_len;
      memcpy (s->car_carry_buf + s->car_carry_len, x, take * sizeof (*x));
      s->car_carry_len += take;
      pos = take;
      if (s->car_carry_len < s->tsamps)
        return 0;
      emitted += adr_track_period_chain (
          s, s->car_carry_buf, t0, out + emitted, at ? at + emitted : NULL,
          max_out - emitted);
      s->car_carry_len = 0;
    }

  while (pos + s->tsamps <= x_len)
    {
      emitted += adr_track_period_chain (
          s, x + pos, x0 + (double)pos, out + emitted,
          at ? at + emitted : NULL, max_out - emitted);
      pos += s->tsamps;
    }

  size_t leftover = x_len - pos;
  if (leftover > 0)
    memcpy (s->car_carry_buf, x + pos, leftover * sizeof (*x));
  s->car_carry_len = leftover;

  /* The strobe's time, as an offset from the record's stamp: the stamp
     carries the absolute index, the float only what is left. */
  for (size_t i = 0; at && i < emitted; i++)
    dp_tlm_emit (s->tlm, s->tlm_sym_t, at[i] - (double)s->call_in0);
  return emitted;
}

/* Restart the search: drain the engine, and owe its next dwell a start on
 * the block grid (adr_align_skip()). Every path back to a fresh search
 * comes through here, so no dwell starts off the grid. */
static void
adr_restart_search (dp_async_dsss_receiver_state_t *s, uint64_t at)
{
  dp_correlator_reset (s->acq);
  s->align_pending = true;
  /* The search's resampler restarts with it, at input index @p at (the
     next sample the search will see), so its timebase maps back from
     there. */
  if (s->srch_rs)
    dp_resamp_reset (s->srch_rs);
  s->srch_origin   = at;
  s->srch_n        = 0;
  s->srch_hist_len = 0;
}

/* The last srch_hist_cap input samples, kept across calls while searching
   (the hand-off reaches back into them, adr_steps()). */
static void
adr_hist_push (dp_async_dsss_receiver_state_t *s, const float _Complex *x,
               size_t x_len)
{
  const size_t cap = s->srch_hist_cap;
  if (cap == 0)
    return;
  if (x_len >= cap)
    {
      memcpy (s->srch_hist, x + x_len - cap, cap * sizeof *x);
      s->srch_hist_len = cap;
      return;
    }
  const size_t keep
      = s->srch_hist_len + x_len > cap ? cap - x_len : s->srch_hist_len;
  memmove (s->srch_hist, s->srch_hist + s->srch_hist_len - keep,
           keep * sizeof *x);
  memcpy (s->srch_hist + keep, x, x_len * sizeof *x);
  s->srch_hist_len = keep + x_len;
}

/* The search timebase's index of search sample `n` past the resampler's
   origin: the origin in search samples plus n. The block grid the dwells
   align to is counted in it, so every receiver fed the same stream from
   create shares it. At the search rate already it is the input index. */
static uint64_t
adr_search_index (const dp_async_dsss_receiver_state_t *s, uint64_t n)
{
  return (uint64_t)llround ((double)s->srch_origin * s->srch_ratio) + n;
}

/* The input index (fractional) search sample `n` past the origin carries:
   resamp's own contract, `origin + n / ratio - delay`. */
static double
adr_search_to_input (const dp_async_dsss_receiver_state_t *s, uint64_t n)
{
  if (!s->srch_rs)
    return (double)(s->srch_origin + n);
  return (double)s->srch_origin + (double)n / s->srch_ratio
         - dp_resamp_get_execute_delay (s->srch_rs);
}

/* Of an @p x_len-sample tail ending at samples_in, how many to discard so
 * the engine's next sample is a multiple of one block, `coherent_bins *
 * code_bins` search samples, counted in the search timebase
 * (adr_search_index()). All of them while the boundary is
 * past the tail; the debt is paid when it is reached. */
static size_t
adr_align_skip (dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  const uint64_t block
      = (uint64_t)s->acq->search->coherent_bins * s->acq->search->code_bins;
  const uint64_t pos = adr_search_index (s, s->srch_n);
  /* The first boundary past the resampler's start-up: the search samples
     before srch_warm carry the filter's transient (input before the
     restart is zeros to it), so a dwell starting in them would see a
     weaker signal than every later one. 0 at the search rate, where this
     is the next boundary at or after pos, as it always was. */
  const uint64_t ready  = adr_search_index (s, s->srch_warm);
  const uint64_t from   = ready > pos ? ready : pos;
  const uint64_t target = (from + block - 1) / block * block;
  const uint64_t owed   = target - pos;
  if (owed > (uint64_t)x_len)
    return x_len;
  s->align_pending = false;
  return (size_t)owed;
}

/* One signal's code phase: the one key, dp_correlator_same_code_phase()
 * (correlation_core.h), which the pool's duplicate test calls too; here
 * over the receiver's own code length. */
static int
adr_same_code_phase (double a, double b, size_t code_len)
{
  return dp_correlator_same_code_phase (a, b, (double)code_len);
}

/* A dwell's peak list, strongest first, to the one this receiver takes.
 * Three rules, in order, then the survivors are counted to `rank`:
 *
 * 1. In the zone of a stronger peak (a neighbouring cell, or the same
 *    emitter in a neighbouring tile): that emitter, not a second one.
 * 2. Within reach of the stronger emitters' sidelobes: one emitter's list
 *    also holds its code's Doppler-offset sidelobes, up to dsl below it and
 *    hundreds of chips from its lag, where rule 1 cannot reach (design
 *    acq-surface.md §8). A peak is a second emitter only if its statistic
 *    exceeds what the stronger emitters' sidelobes can read AT ITS CELL by
 *    more than the detector's own gate. Noise riding on a sidelobe lifts
 *    it by no more than the noise's own magnitude, so a sidelobe passes
 *    only when that noise alone would have cleared the gate: the
 *    false-alarm rate the search already runs at. The bound
 *    (adr_sidelobe_bound()) is per cell: each stronger emitter's
 *    statistic on its own lag (dp_correlator_hit_t::test_stat_peak: the
 * straddle between two lag columns put back, since its sidelobes keep their
 *    level) times the code's cross-ambiguity from that emitter to this
 *    cell (dp_correlator_sidelobe_ratio()), which is dsl only at the worst
 * cells. Bounded by dsl everywhere, an emitter at the design floor was never
 *    taken beside any stronger one its sidelobes could reach.
 * 3. In an excluded zone: another receiver's signal. It is still an
 *    emitter, so it still counts in rule 2's bound.
 *
 * 1 and the hand-off in @p pick, or 0 when the list holds no peak at this
 * rank. */
/* Rule 2's bound at the cell of @p cand: what the stronger emitters'
 * sidelobes can read there, as a statistic (doppler#2554), each one its
 * on-lag statistic times its cross-ambiguity to this cell.
 *
 * Combining them: an emitter's Doppler-offset sidelobes land on its own
 * Doppler row in every other tile, f + k f_E: the slow-time transform resolves
 * the same phase advance per epoch in each tile (design acq-surface.md §8). On
 * a deep block (D > 1) over a code-only window those cells are fixed, so two
 * emitters on one row (modulo f_E) can stack their sidelobes on one cell
 * and the bound sums them. "One row" is the candidate's row and both its
 * neighbours: two emitters a few Hz apart quantize to ADJACENT rows, and
 * a cell their sidelobes stack on sits on one parent's row and a row from
 * the other (doppler#2556, review 5630995725), so half a row each side
 * dropped that parent. Summed over every emitter regardless of row, the
 * bound narrowed the near-far range with each emitter on the air. Off the row,
 * an emitter's sidelobe is down by the slow-time leakage as well, so the
 * strongest one bounds it.
 *
 * On a one-epoch search (D = 1) a native row is a whole tile, so rows
 * cannot be told apart, and the sum would read every emitter as stacked.
 * Measured there, two equal emitters on one carrier did not stack past the
 * gate under the strongest alone, while the sum left a true emitter 10 dB
 * below the strongest of six untaken (both on doppler#2554), so the
 * strongest alone bounds it. */
static double
adr_sidelobe_bound (const dp_async_dsss_receiver_state_t *s,
                    const dp_correlator_hit_t            *cand,
                    const dp_correlator_hit_t *const *em, const double *stat,
                    size_t n)
{
  const double fe    = s->acq->search->chip_rate / (double)s->code_len;
  const double reach = 1.5 * s->acq->search->doppler_res_hz;
  const double f_c   = dp_correlator_bin_doppler_hz (s->acq, cand->row);
  /* On a deep block the per-cell ambiguity is not yet the whole story: with
     data inside the block, a strong emitter's own data splatter adds to a
     cell, and a cell was measured at 0.134 of the emitter's peak where its
     ambiguity at that lag tops out at 0.116 over every Doppler offset. The
     code's worst sidelobe (dsl, 0.142 there) covers it, so a deep block
     keeps it as a floor until the splatter is modelled (doppler#2730). */
  const double floor_ratio
      = s->acq->search->coherent_bins > 1
            ? pow (10.0, dp_correlator_dsl_db (s->acq) / 20.0)
            : 0.0;
  double strongest = 0.0, on_row = 0.0;
  for (size_t j = 0; j < n; j++)
    {
      /* what emitter j's sidelobe can read at this cell */
      const double v
          = stat[j]
            * fmax (floor_ratio,
                    dp_correlator_sidelobe_ratio (s->acq, em[j], cand));
      strongest = fmax (strongest, v);
      double d
          = fmod (f_c - dp_correlator_bin_doppler_hz (s->acq, em[j]->row), fe);
      d = d < 0.0 ? d + fe : d;
      if (fmin (d, fe - d) <= reach)
        on_row += v;
    }
  return s->acq->search->coherent_bins > 1 ? fmax (strongest, on_row)
                                           : strongest;
}

static int
adr_pick (const dp_async_dsss_receiver_state_t *s,
          const dp_correlator_hit_t *hits, size_t n_hits, double shift,
          dp_correlator_handoff_t *pick)
{
  const double gate = dp_correlator_gate_stat (s->acq);
  double       seen[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  /* The emitters so far, strongest first: statistic and Doppler. */
  double                     em_stat[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  const dp_correlator_hit_t *em_hit[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  size_t                     n_seen = 0, n_kept = 0, n_em = 0;
  for (size_t i = 0; i < n_hits; i++)
    {
      dp_correlator_handoff_t ho;
      dp_correlator_build_handoff (s->acq, &hits[i], s->code_len, &ho);
      /* Carried to the hand-off sample (adr_steps()): every phase this
         compares -- the others in the dwell, the exclusions a controller
         read off receivers fed the same stream -- is a phase at that
         sample, so the hit's is too. 0 at the search rate. */
      if (shift != 0.0)
        {
          double g = shift;
          if (s->carrier_freq_hz > 0.0)
            g *= 1.0 + ho.doppler_hz_est / s->carrier_freq_hz;
          ho.chip_phase = dp_fmod_pos (ho.chip_phase + g, (double)s->code_len);
        }
      int drop = 0;
      for (size_t j = 0; j < n_seen && !drop; j++)
        drop = adr_same_code_phase (ho.chip_phase, seen[j], s->code_len);
      seen[n_seen++] = ho.chip_phase;
      if (drop
          || (double)hits[i].test_stat
                     - adr_sidelobe_bound (s, &hits[i], em_hit, em_stat, n_em)
                 <= gate)
        continue;
      /* An emitter's sidelobes keep their level when its own peak falls
         between two lag columns, so the bound they set is its statistic
         on its own lag (dp_correlator_hit_t::test_stat_peak), not as read:
         else a strong emitter's straddle lets its sidelobe pass for a second
         emitter, by more the stronger it is. */
      em_stat[n_em]  = (double)hits[i].test_stat_peak;
      em_hit[n_em++] = &hits[i];
      for (size_t j = 0; j < s->n_excl && !drop; j++)
        drop = adr_same_code_phase (ho.chip_phase, s->excl[j], s->code_len);
      if (drop)
        continue;
      if (n_kept++ == s->rank)
        {
          *pick = ho;
          return 1;
        }
    }
  return 0;
}

/* Both creates. `warm` uses the search's memory once before returning
   (dp__search_warm()). */
static dp_async_dsss_receiver_state_t *
adr_create (const uint8_t *code, size_t code_len, double chip_rate,
            double symbol_rate, double sample_rate, int m, double cn0_dbhz,
            double pfa, double pd, double doppler_uncertainty, size_t segments,
            size_t sps, int differential, double refine_max_error_db,
            size_t refine_samples_per_symbol, double refine_design_margin_db,
            size_t refine_n_fft, size_t refine_zero_pad,
            bool refine_sequential, size_t refine_max_n_blocks,
            double carrier_freq_hz, double lost_confirm_s, bool reacquire,
            double code_only_s, double doppler_rate, bool refine, bool warm)
{
  /* symbol_rate becomes the carrier estimator's sample rate, which PSD
     refuses unless finite: refused here, at create, because that estimator
     is built under dp_xnn mid-stream (adr_new_carrier_acq), where a NULL
     aborts.  The negated form also refuses a NaN. */
  /* A carrier the code is coupled to is 0 (none) or above half the sample
     rate: the searcher's hand-off and both chains divide a Doppler by it,
     and a tiny one sent that to inf and a seed phase to NaN, which aborted
     under dp_xnn (doppler#2103). */
  /* Samples a chip at the caller's rate: any value of at least one. The
     search runs at its own, smooth rate (below). */
  if (sample_rate == 0.0 && chip_rate > 0.0 && isfinite (chip_rate))
    sample_rate = 2.0 * chip_rate; /* the default: two samples a chip */
  if (!(sample_rate > 0.0 && isfinite (sample_rate)) || !(chip_rate > 0.0))
    return NULL;
  const double spc = sample_rate / chip_rate;
  if (!code || code_len < 1 || !(chip_rate > 0.0 && isfinite (chip_rate))
      || !(symbol_rate > 0.0 && isfinite (symbol_rate)) || !(spc >= 1.0)
      || (m != 2 && m != 4) || refine_samples_per_symbol < 1
      || refine_n_fft < 1 || refine_zero_pad < 1
      || !dp_correlator_carrier_freq_ok (carrier_freq_hz,
                                         chip_rate * (double)spc)
      || !(lost_confirm_s >= 0.0))
    return NULL;
  /* Reacquire's release is its only way back to searching, so a release
     that never fires would leave it tracking a signal long gone: refused
     rather than accepted as a silent no-op. Checked in the clock's own
     unit, input samples, because a confirm time that rounds to zero of
     them (1e-9 s) IS the disabled clock (adr_release_clock returns at
     lost_confirm_samples == 0). */
  /* The release clock in input samples: the rule is a time, and the input
   * rate is the one clock every state of this object is fed at. Computed
   * once, here, refused on, and stored below. */
  const uint64_t lost_confirm_samples
      = (uint64_t)llround (lost_confirm_s * chip_rate * (double)spc);
  if (reacquire && lost_confirm_samples == 0)
    return NULL;
  /* The carrier estimator built mid-stream under dp_xnn
     (adr_new_carrier_acq) refuses a pfa or pd outside (0, 1), so they are
     refused here, at create (doppler#2103). */
  if (!(pfa > 0.0 && pfa < 1.0) || !(pd > 0.0 && pd < 1.0))
    return NULL;
  /* The carrier error's code-period window holds only while a symbol is at
     least a code period: then some window of one period is free of
     transitions, which the look-back finds (dp_dll_get_window_sum()). */
  if (!(symbol_rate * (double)code_len <= chip_rate))
    return NULL;
  /* The code-only window in whole epochs, design async-dsss-receiver.md §2.3:
     floor(W * chip_rate / sf) - 1 epochs fit at ANY chip phase, and under
     two (no window, or less than two epochs of one) is the epoch-by-epoch
     search. The engine refuses a bad doppler_rate itself; a window too
     long to count in epochs is refused here, before the cast. */
  if (!(code_only_s >= 0.0 && isfinite (code_only_s)))
    return NULL;
  const double window_epochs
      = floor (code_only_s * chip_rate / (double)code_len) - 1.0;
  if (!(window_epochs < 0x1p52))
    return NULL;
  const size_t code_only_epochs
      = window_epochs > 1.0 ? (size_t)window_epochs : 1;
  /* Each Dll this receiver builds -- the refine collector and the tracker,
     both created mid-stream under dp_xnn -- meets the Dll's own domain now,
     so a configuration the Dll refuses (a 1-chip code, whose early and late
     taps would coincide) is refused here rather than aborting the process
     mid-stream, and so is a symbol period its aid would refuse
     (adr_track_chain_ok(), doppler#2103). */
  {
    const size_t refine_segments = dp_dll_lookback_segments (
        (size_t)floor ((double)code_len * spc + 1e-9), refine_max_error_db);
    if (!dp_dll_params_ok (code_len, spc, 0.0, DP_ASYNC_DSSS_RX_DLL_BN,
                           DP_ASYNC_DSSS_RX_DLL_ZETA,
                           DP_ASYNC_DSSS_RX_REFINE_DLL_SPACING, refine_segments)
        || !adr_track_chain_ok (code_len, chip_rate, symbol_rate, segments,
                                sps, spc))
      return NULL;
  }

  /* The carrier loop, from the design C/N0 alone, decided before anything
     is built: its bandwidth by the loop-SNR rule
     (dp_async_dsss_receiver_carrier_bn()), its update SNR and its block
     lock's non-coherent count
     (dp_async_dsss_receiver_carrier_lock_n_noncoh()). A design C/N0 whose
     update SNR is not finite and positive (an absurd finite cn0_dbhz overflows
     or underflows it), whose rule bandwidth the loop filter refuses, or at
     which no block up to DP_CARRIER_NDA_BLOCK_MAX_LEN reaches
     DP_ASYNC_DSSS_RX_CAR_LOCK_PD against DP_ASYNC_DSSS_RX_CAR_LOCK_PFA, builds no
     receiver: the receiver chooses the lock's rates, so it does not accept
     an unsized flag (carrier_nda's own EMA lock stays that object's
     default). Refused here, before the search is sized, so a refused
     design is refused at once. */
  const double car_bn
      = dp_async_dsss_receiver_carrier_bn (cn0_dbhz, chip_rate, code_len);
  const double   car_gamma = adr_carrier_gamma (cn0_dbhz, chip_rate, code_len);
  const uint32_t car_blk   = dp_async_dsss_receiver_carrier_lock_n_noncoh (
      cn0_dbhz, chip_rate, code_len, segments);
  uint32_t sym_blk, sym_up, sym_down;
  if (!(isfinite (car_gamma) && car_gamma > 0.0)
      || !dp_loop_filter_params_ok (car_bn, 0.707, 1.0) || car_blk == 0u
      || !adr_size_sym_lock (cn0_dbhz, symbol_rate, spc, &sym_blk, &sym_up,
                             &sym_down))
    return NULL;

  dp_async_dsss_receiver_state_t *obj = dp_xcalloc (1, sizeof (*obj));
  obj->tlm_sym_lock = obj->tlm_sym_locked = -1; /* detached */
  obj->tlm_sym_t                          = -1;
  obj->tlm_sym_num = obj->tlm_sym_den = -1;
  obj->tlm_state = obj->tlm_handover = obj->tlm_refused = -1;
  obj->tlm_fine_hz = obj->tlm_fine_snr = obj->tlm_fine_n = -1;
  obj->tlm_fine_i = obj->tlm_fine_q = obj->tlm_fine_fill = -1;
  obj->tlm_fine_thr = obj->tlm_epoch_n = obj->tlm_epoch_t = -1;
  obj->tlm_acq_fill                                       = -1;
  obj->tlm_ho_src = obj->tlm_cn0 = obj->tlm_phase_car = obj->tlm_phase_code
      = -1;
  obj->tlm_had_lock = obj->tlm_coast = obj->tlm_hold = obj->tlm_release = -1;

  obj->code = dp_xmalloc (code_len);
  memcpy (obj->code, code, code_len);
  obj->code_len = code_len;

  /* The search runs at the caller's rate when its period is a whole number
     of samples (an awkward length such as 2 * 1,023 = 2 * 3 * 11 * 31 is
     read on a padded lag grid), else where one code period is a power of
     two samples (dp_correlator_search_period()), resampled from the caller's
     rate: 2,048 for 1,023 chips at 11 MSa/s over 5 Mcps. The searcher checks
     its own domain (pfa, pd, C/N0 ...), so its refusal is this create's, not
     an abort under dp_xnn (doppler#2103). */
  const size_t n_period
      = dp_correlator_search_period (code_len, sample_rate, chip_rate);
  const double search_rate = chip_rate * (double)n_period / (double)code_len;
  obj->srch_ratio          = search_rate / sample_rate;
  obj->acq                 = n_period
                                 ? dp_correlator_create_continuous (
                                       obj->code, code_len, search_rate, chip_rate,
                                       symbol_rate, cn0_dbhz, doppler_uncertainty, pfa, pd,
                                       0 /* noise_mode=mean */, code_only_epochs, doppler_rate)
                                 : NULL;
  if (obj->acq && fabs (obj->srch_ratio - 1.0) > 1e-12)
    {
      obj->srch_rs = dp_resamp_create (obj->srch_ratio);
      if (!obj->srch_rs)
        {
          dp_correlator_destroy (obj->acq);
          obj->acq = NULL;
        }
      else
        {
          obj->srch_hist_cap
              = (size_t)ceil (dp_resamp_get_execute_delay (obj->srch_rs)) + 3;
          /* The filter's span, twice its delay, in search samples. */
          obj->srch_warm
              = (size_t)ceil (2.0 * dp_resamp_get_execute_delay (obj->srch_rs)
                              * obj->srch_ratio)
                + 1;
          obj->srch_hist
              = dp_xmallocn (obj->srch_hist_cap, sizeof *obj->srch_hist);
        }
    }
  if (!obj->acq)
    {
      free (obj->code);
      free (obj);
      return NULL;
    }
  /* The default count, planned and not started: a pool sets each of its
     receivers to 1 straight after this, and N receivers must not each
     start and stop workers on the way (#4037). */
  dp__search_plan_threads (
      obj->acq, dp_threads_resolve (0, DP_ASYNC_DSSS_RX_SEARCH_THREADS));
  /* A physically-coupled carrier moves the code too: the searcher's
     hand-off advances its hit's phase by the drift over half its dwell
     (#1254), and a coherent block aligns its epochs (#1256). The same
     carrier the tracking Dll's aid uses. */
  /* The carrier rebuilds the searcher's map, so it can fail: a receiver
     without the carrier it was asked for is not built. */
  if (carrier_freq_hz > 0.0
      && dp_correlator_set_carrier_freq_hz (obj->acq, carrier_freq_hz)
             != DP_OK)
    {
      /* The search resampler and its history may be built by now; destroy
         frees whatever the zeroed object holds. */
      dp_async_dsss_receiver_destroy (obj);
      return NULL;
    }
  /* A dwell's whole peak list, for adr_pick() to rank. Its first entry is
     the one-peak detector's pick, so rank 0 with no exclusions takes what
     max_peaks 1 took. */
  /* The carrier loop, as decided above: the refine rule below and every
     chain this receiver builds read it. */
  obj->bn_carrier = car_bn;
  obj->car_gamma  = car_gamma;
  obj->car_blk    = car_blk;
  obj->sym_blk    = sym_blk;
  obj->sym_up     = sym_up;
  obj->sym_down   = sym_down;
  /* With no refine the search's Doppler is the hand-over, and the carrier
     loop pulls in from it only while half the search's Doppler row is
     inside the loop's acquisition bound (async-dsss-receiver.md §4.4).
     Both are fixed here: the row is chip_rate / (code_len * D) and the
     bound bn * chip_rate / (2 * code_len) (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ),
     so the rule is D >= 1 / bn at any chip rate, compared in whole bins
     because at D = 1 / bn the two are equal. Outside it a seed would hand
     the loop a residual it cannot pull in, so the receiver is not built. */
  if (!refine
      && obj->acq->search->coherent_bins
             < DP_ASYNC_DSSS_RX_NO_REFINE_MIN_BINS (obj->bn_carrier))
    {
      dp_async_dsss_receiver_destroy (obj);
      return NULL;
    }
  (void)dp_correlator_set_max_peaks (obj->acq, DP_ASYNC_DSSS_RX_MAX_PEAKS, NULL);
  /* One emitter, one listed peak: a zone over every Doppler bin of every
     roll, so a strong emitter's own lag -- its slow-time sidelobes, its
     roll aliases, its data's spread inside a coherent dwell -- cannot take
     the list's slots from a weaker one elsewhere (doppler#3067), and the
     zone removes only what the pick drops anyway (doppler#3060). Half the
     pick's key wide, not the whole key: the zone is a lag, and with a
     carrier set the key carries each hit's code phase on by its own
     Doppler's dilation, off the lag grid, so a zone as wide as the key
     masks pairs two lags apart that the key keeps -- for several dwells
     when their Dopplers are close (#3071, measured at +/- 2 kHz). Half the
     key keeps the zone inside it; an emitter off the grid by half a lag
     then shows its shoulder once a dwell, which the bench does not see. */
  (void)dp_correlator_set_peak_zone (
      obj->acq, 1, DP_CORRELATOR_SAME_PHASE_CHIPS / 2.0, NULL);
  /* A deep block bounds rule 2 with the code's worst sidelobe as a floor
     (adr_sidelobe_bound()), which the searcher computes on the first read.
     Read it here, so that sweep is this create's cost and never a stall
     inside push(); a one-epoch search never reads it. */
  if (obj->acq->search->coherent_bins > 1)
    (void)dp_correlator_dsl_db (obj->acq);
  obj->spc          = spc;
  obj->m            = m;
  obj->differential = differential;
  obj->chip_rate    = chip_rate;
  obj->symbol_rate  = symbol_rate;
  obj->cn0_dbhz     = cn0_dbhz;
  obj->pfa          = pfa;
  obj->pd           = pd;
  adr_enter (obj, DP_ASYNC_DSSS_RX_SEARCHING);

  obj->lost_confirm_s       = lost_confirm_s;
  obj->reacquire            = reacquire;
  obj->refine               = refine;
  obj->lost_confirm_samples = lost_confirm_samples;
  obj->code_only_s          = code_only_s;
  obj->doppler_rate         = doppler_rate;
  /* Sample 0 is on every block boundary: at the search rate the first
     dwell owes nothing. A resampled search owes its filter's start-up. */
  obj->samples_in    = 0;
  obj->align_pending = obj->srch_warm > 0;

  obj->refine_max_error_db       = refine_max_error_db;
  obj->refine_samples_per_symbol = refine_samples_per_symbol;
  obj->refine_design_margin_db   = refine_design_margin_db;
  obj->refine_n_fft              = refine_n_fft;
  obj->refine_zero_pad           = refine_zero_pad;
  obj->refine_sequential         = refine_sequential;
  obj->refine_max_n_blocks       = refine_max_n_blocks;
  obj->refine_min_blocks         = DP_ASYNC_DSSS_RX_REFINE_MIN_BLOCKS;
  obj->carrier_freq_hz           = carrier_freq_hz;

  /* tsamps (one code period, samples) is fixed for this object's entire
   * lifetime -- refine_segments is likewise fixed (depends only on
   * tsamps/refine_max_error_db, both construction-time invariants), so
   * both the shared carry scratch and refine_segments are computed ONCE
   * here, never per-rebuild. */
  /* The refine and track stages run in blocks of whole samples; a period
     that is not a whole number of them uses its floor (the partials close
     on the code NCO's phase, so a block need not be exactly a period), and
     the hand-off carries the exact fraction (adr_handover_phase()). */
  obj->tsamps = (size_t)floor ((double)code_len * spc + 1e-9);
  obj->refine_segments
      = dp_dll_lookback_segments (obj->tsamps, refine_max_error_db);
  obj->car_wiped_buf = dp_xmallocn (obj->tsamps, sizeof (*obj->car_wiped_buf));
  obj->car_carry_buf = dp_xmallocn (obj->tsamps, sizeof (*obj->car_carry_buf));
  obj->car_carry_len = 0;

  /* The fine hand-over, designed at the design point: the code's share of
     sign-changing boundaries (the replica's loss), the seed's error bound
     (below: the right emitter's seed error, capped by the span), the
     code error the search's grid leaves (half a search sample), a refine
     block's length, the receiver's pfa and DP_ASYNC_DSSS_RX_FINE_P_HO. Off
     where the design refuses (M other than 2, a bound no divisor of
     refine_segments covers, or no dwell under the cap). One it refuses for
     its cost is refused here too, when there is a refine to run it: the
     receiver would stall its caller at every hand-over (doppler#3785). */
  {
    size_t flips = 0;
    for (size_t i = 0; i < code_len; i++)
      flips += (code[i] & 1u) != (code[(i + 1) % code_len] & 1u);
    const double block_s = (double)refine_n_fft
                           / ((double)refine_samples_per_symbol * symbol_rate);
    /* The seed's error bound, for a hit on the right emitter: the data
       spectrum's main lobe (a dwell partly in data smears the peak to
       anywhere inside +-symbol_rate, its first nulls) plus the search's
       row, capped by the span's worst pair (the seed and the truth each
       inside +-doppler_uncertainty), which bounds any peak. Not the span
       alone: a span bound asks a wide span for a K no divisor of
       refine_segments covers, and turns the fine hand-over off where the
       coarse seed is worst (docs/design/async-dsss-receiver.md, "The
       seed's error bound"). A seed further off than this aliases by
       K / (M T); the tone check passes it, and the carrier loop never
       locks (doppler#3262). */
    double row = 0.0;
    (void)dp_correlator_get_doppler_res_hz (obj->acq, &row);
    const double e_seed = fmin (2.0 * doppler_uncertainty, symbol_rate + row);
    obj->fine_on
        = dp_async_dsss_receiver_fine_design (
              cn0_dbhz, chip_rate, code_len, (double)flips / (double)code_len,
              symbol_rate, m, obj->refine_segments, e_seed, doppler_rate,
              0.5 / (spc * (obj->srch_rs ? obj->srch_ratio : 1.0)), block_s,
              pfa, DP_ASYNC_DSSS_RX_FINE_P_HO, refine_max_n_blocks, &obj->fine)
          == DP_OK;
    obj->fine_hz = obj->fine_snr_db = NAN;
    if (!obj->fine_on && obj->fine.too_costly && refine)
      {
        dp_async_dsss_receiver_destroy (obj);
        return NULL;
      }
    if (obj->fine_on)
      {
        const double T = (double)code_len / chip_rate;
        /* The dwell's sums and a period's spare. A refine that runs
           longer (set_refine_min_blocks()'s floor the longer) slides the
           buffer, so the estimate is the latest dwell's, never older. */
        obj->fine_cap
            = adr_fine_cap (obj->fine.blocks, obj->fine.k, T, block_s);
        obj->fine_buf = dp_xmallocn (obj->fine_cap, sizeof *obj->fine_buf);
        obj->fine_ppe
            = dp_xnn (dp_ppe_create (obj->fine_cap, obj->fine.max_rate));
        /* One estimate on zeros, its result dropped: the estimator's memory
           is first used here and not by the push that starts tracking
           (doppler#4048). In both creates, since a pool's receivers hand over
           too. It keeps no running state, and fine_n is still 0. */
        memset (obj->fine_buf, 0, obj->fine_cap * sizeof *obj->fine_buf);
        (void)dp_ppe_estimate (obj->fine_ppe, obj->fine_buf, obj->fine_cap);
      }
  }
  /* Placeholder chains (phase 0, no Doppler) -- always allocated, seeded
   * for real the moment a hit fires (fixed shape, same rationale
   * dsss_receiver_core.c's own state struct doc comment gives). */
  adr_build_refine_chain (obj);
  adr_seed_refine_chain (obj, 0.0, 0.0);
  adr_rebuild_track_chain (obj, 0.0, 0.0, segments, sps, adr_m_out (sps));

  obj->seed_chip_phase     = 0.0;
  obj->seed_doppler_hz_est = 0.0;
  obj->doppler_hz_est      = 0.0;
  obj->cn0_dbhz_est        = 0.0;

  adr_reset_lock (obj);
  adr_size_settle (obj);
  /* How far past its estimate the refine can decide, from the
     configuration (the field's comment has the terms). The refine's
     RateConverter is the same at every rebuild: its rate is fixed here.
     Allocated last, so everything the search and tracking use is where it
     was before the ring. */
  {
    const double period  = (double)code_len * spc;
    const double partial = period / (double)obj->refine_segments;
    const double lag = obj->refine_rc
                           ? dp_RateConverter_get_count_lag (obj->refine_rc)
                           : 0.0;
    obj->refine_hist_cap = (size_t)ceil (lag * partial + partial + period
                                         + (double)obj->tsamps);
    obj->refine_hist
        = dp_xmallocn (obj->refine_hist_cap, sizeof *obj->refine_hist);
    obj->refine_hist_len  = 0;
    obj->refine_hist_head = 0;
  }
  /* The store holds what one call of a code period can produce, so a call of
     up to a period always consumes, even into one slot (#2469). */
  obj->hold_len = 0;
  obj->hold_cap = adr_chain_bound (obj, obj->tsamps);
  obj->hold_buf = dp_xmallocn (obj->hold_cap, sizeof *obj->hold_buf);
  /* The code-only reference is off until configure_reference() turns it
     on (ref_span 0 means no ring and no flip). */
  obj->ref_win   = 0;
  obj->ref_span  = 0;
  obj->ref_k     = 0;
  obj->ref_buf   = NULL;
  obj->ref_len   = 0;
  obj->ref_head  = 0;
  obj->ref_pol   = 1;
  obj->ref_known = 0;
  obj->ref_trans = 0;
  obj->steps_buf = NULL;
  obj->steps_cap = 0;
  obj->consumed  = 0;
  if (warm)
    dp__search_warm (obj->acq);
  return obj;
}

dp_async_dsss_receiver_state_t *
dp_async_dsss_receiver_create (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double lost_confirm_s, bool reacquire,
    double code_only_s, double doppler_rate, bool refine)
{
  return adr_create (code, code_len, chip_rate, symbol_rate, sample_rate, m,
                     cn0_dbhz, pfa, pd, doppler_uncertainty, segments, sps,
                     differential, refine_max_error_db,
                     refine_samples_per_symbol, refine_design_margin_db,
                     refine_n_fft, refine_zero_pad, refine_sequential,
                     refine_max_n_blocks, carrier_freq_hz, lost_confirm_s,
                     reacquire, code_only_s, doppler_rate, refine, true);
}

dp_async_dsss_receiver_state_t *
dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double lost_confirm_s, bool reacquire,
    double code_only_s, double doppler_rate, bool refine)
{
  return adr_create (code, code_len, chip_rate, symbol_rate, sample_rate, m,
                     cn0_dbhz, pfa, pd, doppler_uncertainty, segments, sps,
                     differential, refine_max_error_db,
                     refine_samples_per_symbol, refine_design_margin_db,
                     refine_n_fft, refine_zero_pad, refine_sequential,
                     refine_max_n_blocks, carrier_freq_hz, lost_confirm_s,
                     reacquire, code_only_s, doppler_rate, refine, false);
}

/* The receiver at the 415.1-B-1 point: its arguments are
   dp_ccsds_415_rx()'s table, the one place they are written, and a
   refusal is that function's sentence. */
dp_async_dsss_receiver_state_t *
dp_async_dsss_receiver_create_ccsds415 (const uint8_t *code, size_t code_len,
                                        double carrier_freq_hz,
                                        double lost_confirm_s, bool refine,
                                        double sample_rate, const char **why)
{
  dp_ccsds_415_rx_t a;
  if (dp_ccsds_415_rx (&a, code_len, carrier_freq_hz, lost_confirm_s, refine,
                       sample_rate, why)
      != 0)
    return NULL;
  dp_async_dsss_receiver_state_t *s = dp_async_dsss_receiver_create (
      code, code_len, a.chip_rate, a.symbol_rate, a.sample_rate, a.m,
      a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz,
      a.lost_confirm_s, a.reacquire, a.code_only_s, a.doppler_rate, a.refine);
  if (!s && why)
    *why = "dp_async_dsss_receiver_create() refused the point's arguments";
  /* The 415 view knows its own code-only window, so it resolves the pi
     ambiguity by default (owner ruling #2664); the knob stays for callers
     that build a receiver directly. */
  if (s
      && dp_async_dsss_receiver_configure_reference (
             s, DP_CCSDS_415_CODE_ONLY_SYM)
             != DP_OK)
    {
      dp_async_dsss_receiver_destroy (s);
      if (why)
        *why = "configure_reference() refused the 415 window";
      return NULL;
    }
  return s;
}

void
dp_async_dsss_receiver_destroy (dp_async_dsss_receiver_state_t *state)
{
  if (!state)
    return;
  adr_free_track_chain (state);
  adr_free_refine_chain (state);
  free (state->track_dll_out_buf);
  free (state->track_rc_out_buf);
  free (state->car_wiped_buf);
  free (state->car_carry_buf);
  free (state->hold_buf);
  free (state->ref_buf);
  free (state->steps_buf);
  dp_correlator_destroy (state->acq);
  dp_resamp_destroy (state->srch_rs);
  free (state->srch_buf);
  free (state->srch_hist);
  free (state->refine_hist);
  free (state->pt_ring);
  free (state->sym_t_buf);
  free (state->fine_buf);
  dp_ppe_destroy (state->fine_ppe);
  free (state->code);
  free (state);
}

static int adr_unheld (const dp_async_dsss_receiver_state_t *s);

void
dp_async_dsss_receiver_reset (dp_async_dsss_receiver_state_t *state)
{
  adr_restart_search (state, state->samples_in);
  adr_epoch_restart (state);
  adr_seed_refine_chain (state, 0.0, 0.0);
  adr_seed_track_chain (state, 0.0, 0.0);
  adr_enter (state, adr_unheld (state));
  state->seed_chip_phase     = 0.0;
  state->seed_doppler_hz_est = 0.0;
  state->doppler_hz_est      = 0.0;
  state->cn0_dbhz_est        = 0.0;
  state->refused_hits        = 0;
  /* reset() discards held symbols, as it discards the carry */
  state->hold_len = 0;
  state->consumed = 0;
  /* A new stream: the reference's window and its polarity start over, and
     the symbol phase restarts with the stream's first output. The window
     length stays (configuration). */
  state->ref_len   = 0;
  state->ref_head  = 0;
  state->ref_pol   = 1;
  state->ref_known = 0;
  state->ref_trans = 0;
}

int
dp_async_dsss_receiver_set_telemetry (dp_async_dsss_receiver_state_t *state,
                                      dp_tlm_t *tlm, const char *prefix,
                                      uint32_t decim)
{
  if (!tlm)
    {
      adr_tlm_detach (state);
      state->tlm = NULL;
      return DP_OK;
    }
  const char  *p   = prefix ? prefix : "rx";
  const size_t len = strlen (p);
  if (decim == 0 || len >= DP_TLM_NAME_MAX)
    return DP_ERR_INVALID;
  /* A refusal leaves the receiver as it was, as a leaf's does: the dry run
     below moves every loop off whatever context it was on, so keep the
     request it replaces and put it back on any refusal. */
  dp_tlm_t *const old_tlm   = state->tlm;
  const uint32_t  old_decim = state->tlm_decim;
  char            old_prefix[DP_TLM_NAME_MAX];
  memcpy (old_prefix, state->tlm_prefix, sizeof old_prefix);
  memcpy (state->tlm_prefix, p, len + 1);
  state->tlm_decim = decim;
  /* Every name must fit before ANY registers on the caller's context. The
     loops join their own names, so the one test that cannot drift from what
     they will register is to let them: attach to a scratch context first,
     and to the caller's only if that took every probe. Without it a prefix
     that fits the carrier's names and not the demodulator's leaves the
     carrier's in the caller's table, unused (#1897). The scratch then
     knows every name the attach needs, so it also answers whether the
     caller's table has room for the ones it lacks. */
  /* A refusal says why. Out of memory -- the scratch itself, or a child
     whose own attach could not allocate (acq builds a scratch too) -- is
     DP_ERR_MEMORY; everything else is the argument's (#2846). */
  int       rc      = DP_ERR_INVALID;
  dp_tlm_t *scratch = dp_tlm_create (1);
  int       fits    = 0;
  if (scratch)
    {
      state->tlm  = scratch;
      const int a = adr_tlm_attach (state);
      fits        = a == DP_OK && dp_tlm_has_room_for (tlm, scratch);
      if (a == DP_ERR_MEMORY)
        rc = DP_ERR_MEMORY;
      adr_tlm_detach (state);
      dp_tlm_destroy (scratch);
    }
  else
    rc = DP_ERR_MEMORY;
  if (fits)
    {
      state->tlm  = tlm;
      const int a = adr_tlm_attach (state);
      if (a == DP_OK)
        {
          adr_epoch_restart (state);
          return DP_OK;
        }
      if (a == DP_ERR_MEMORY)
        rc = DP_ERR_MEMORY;
      /* Whole or nothing: a half-attached receiver would report some loops
         and not others with no way to tell from the context. */
      adr_tlm_detach (state);
    }
  /* Refused: restore the previous request. Its names are already in its
     context, so re-registering them takes no slot and cannot fail. */
  memcpy (state->tlm_prefix, old_prefix, sizeof old_prefix);
  state->tlm_decim = old_decim;
  state->tlm       = old_tlm;
  if (old_tlm)
    (void)adr_tlm_attach (state);
  return rc;
}

/* The most the tracking chain can produce from one call of x_len samples.
 * The derivation is the header's (dp_async_dsss_receiver_steps_max_out());
 * each term is a stage's own bound, so a stage that changes moves it. */
static size_t
adr_chain_bound (const dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  size_t h = s->tsamps - 1;
  if (s->refine_hist_cap > h)
    h = s->refine_hist_cap;
  if (s->srch_hist_cap > h)
    h = s->srch_hist_cap;
  size_t run;
  if (!dp_size_add (x_len, h, &run))
    return SIZE_MAX;
  const size_t parts = dp_dll_steps_max_out (s->dll, run);
  if (parts == SIZE_MAX)
    return SIZE_MAX;
  const double ratio = s->rc->rate;
  /* the stream's partials, the RateConverter's +1, and one hand-over's
     fresh Dll close and fresh RateConverter output */
  const double p = ceil (ratio * (double)parts) + 1.0
                   + ceil ((double)s->segments * ratio) + 1.0;
  size_t       bound;
  return dp_size_from_double (p, &bound) ? bound : SIZE_MAX;
}

/* P(x_len): the chain's bound, or 0 in a state that cannot reach the chain
 * within a call: a search-only receiver reports its hits and never seeds,
 * a pooled one waits idle for a seed between calls, and lost (without
 * reacquire) leaves only through reset(). */
static size_t
adr_steps_bound (const dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  if (s->state == DP_ASYNC_DSSS_RX_IDLE || s->state == DP_ASYNC_DSSS_RX_LOST
      || (s->state == DP_ASYNC_DSSS_RX_SEARCHING && s->pick_want))
    return 0;
  return adr_chain_bound (s, x_len);
}

size_t
dp_async_dsss_receiver_steps_max_out (dp_async_dsss_receiver_state_t *state,
                                      size_t                          x_len)
{
  size_t n;
  if (!dp_size_add (state->hold_len, adr_steps_bound (state, x_len), &n))
    return SIZE_MAX;
  return n;
}

size_t
dp_async_dsss_receiver_get_consumed (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->consumed;
}

size_t
dp_async_dsss_receiver_get_window_len (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_win;
}

int
dp_async_dsss_receiver_get_polarity_known (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_known;
}

int
dp_async_dsss_receiver_get_polarity (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ref_pol;
}

int
dp_async_dsss_receiver_seed_ok (const dp_async_dsss_receiver_state_t *state,
                                double chip_phase, double doppler_hz_est)
{
  /* A Doppler is reportable only below half the sample rate, which is what
     dp_correlator_carrier_freq_ok() relies on to keep doppler / carrier
     finite; a seed near 1e308 sent the hand-off's phase to NaN (doppler#2103).
     The comparisons are written so a NaN fails them. */
  return isfinite (chip_phase) && chip_phase >= 0.0
         && chip_phase < (double)state->code_len
         && fabs (doppler_hz_est)
                < 0.5 * state->chip_rate * (double)state->spc;
}

int
dp_async_dsss_receiver_seed (dp_async_dsss_receiver_state_t *state,
                             double chip_phase, double doppler_hz_est,
                             double cn0_dbhz_est)
{
  /* Only a receiver with nothing to lose takes a seed: a searching one.
   * Lost is deliberately refused too -- reset() releases it, so a stale
   * hold is never silently overwritten. */
  if (state->state != DP_ASYNC_DSSS_RX_SEARCHING
      && state->state != DP_ASYNC_DSSS_RX_IDLE)
    return DP_ERR_INVALID;
  if (!dp_async_dsss_receiver_seed_ok (state, chip_phase, doppler_hz_est))
    return DP_ERR_INVALID;

  /* With no refine the seed is the hand-over: the live chain is built at
     the seed's own sample, the next one this receiver is fed, from the
     seed's phase and Doppler -- the hand-over at zero samples of refine
     (adr_handover_phase()) -- and the refine chain is neither rebuilt nor
     run. */
  if (!state->refine)
    {
      adr_seed_track_chain (state, chip_phase, doppler_hz_est);
      adr_enter (state, DP_ASYNC_DSSS_RX_TRACKING);
      state->ho_src = DP_ASYNC_DSSS_RX_HO_SEED; /* the seed is the hand-over */
    }
  else
    {
      adr_seed_refine_chain (state, chip_phase, doppler_hz_est);
      adr_enter (state, DP_ASYNC_DSSS_RX_REFINING);
    }
  state->seed_chip_phase     = chip_phase;
  state->seed_doppler_hz_est = doppler_hz_est;
  state->doppler_hz_est      = doppler_hz_est;
  state->cn0_dbhz_est        = cn0_dbhz_est;
  return DP_OK;
}

/* The release rule of async-dsss-receiver.md section 10, run once per
 * tracking call: both lock flags down, without a break, for longer than
 * the confirm interval means the emitter is gone. One flag down is a
 * degrade and leaves the clock alone; either flag up restarts it.
 *
 * With reacquire the rule is the pool's (async-dsss-receiver.md section
 * 10): symbol lock alone, and the release resets the receiver to
 * searching instead of parking it in lost, so a receiver that is always
 * online finds the next signal without anyone calling reset(). */
static void
adr_release_clock (dp_async_dsss_receiver_state_t *s, size_t x_len)
{
  if (s->lost_confirm_samples == 0)
    return;
  const bool up = s->reacquire ? s->rx->l.car_lock.locked
                               : (dp_dll_get_locked (s->dll)
                                  || s->rx->l.car_lock.locked);
  if (up)
    {
      s->both_down_samples = 0;
      return;
    }
  s->both_down_samples += x_len;
  if (s->both_down_samples <= adr_release_limit (s))
    return;
  if (s->reacquire)
    dp_async_dsss_receiver_reset (s);
  else
    adr_enter (s, DP_ASYNC_DSSS_RX_LOST);
}

/* The state a receiver that holds nothing is in: its own search, or, pooled,
 * idle until the controller seeds it (docs/design/async-dsss-receiver.md
 * §6). */
static int
adr_unheld (const dp_async_dsss_receiver_state_t *s)
{
  return s->pooled ? DP_ASYNC_DSSS_RX_IDLE : DP_ASYNC_DSSS_RX_SEARCHING;
}

/* Pick k's phase carried from its sample (pick_at) to `to`, as adr_pick()
   carries a hit: dilated with a carrier, and exactly the stored phase when
   the two samples are the same. */
static double
adr_pick_phase_at (const dp_async_dsss_receiver_state_t *s, size_t k,
                   uint64_t to)
{
  const double shift = (double)(to - s->pick_at[k]) / s->spc;
  if (shift == 0.0)
    return s->pick_phase[k];
  double g = shift;
  if (s->carrier_freq_hz > 0.0)
    g *= 1.0 + s->pick_doppler[k] / s->carrier_freq_hz;
  return dp_fmod_pos (s->pick_phase[k] + g, (double)s->code_len);
}

/* A search-only receiver's dwell (set_search_only()): the pick for ranks 0
 * … pick_want - 1, each survivor kept with its phase at the sample after
 * this call. The hits' phases are carried there from the dwell's end, t,
 * by adr_pick()'s own shift; the exclusions, from the sample they were
 * set at (excl_at), are carried there too, nominally -- a holder's own
 * Doppler dilation over one call is a hundredth of a chip at 20 ppm, far
 * inside the one-chip key. */
static void
adr_collect_picks (dp_async_dsss_receiver_state_t *s,
                   const dp_correlator_hit_t *hits, size_t n_hits, double t)
{
  const double L   = (double)s->code_len;
  const double end = (double)s->samples_in; /* the sample after the call */
  /* The exclusions name the sample they were set at (excl_at), which a
     controller setting them before every call makes this call's first;
     one set calls earlier is carried over those calls too. */
  const double ex_sh = (end - (double)s->excl_at) / s->spc;
  double       saved[DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS];
  memcpy (saved, s->excl, sizeof saved);
  for (size_t k = 0; k < s->n_excl; k++)
    s->excl[k] = dp_fmod_pos (s->excl[k] + ex_sh, L);
  const size_t rank = s->rank;
  for (size_t r = 0; r < s->pick_want && s->n_picks < DP_ASYNC_DSSS_RX_MAX_PEAKS;
       r++)
    {
      dp_correlator_handoff_t ho;
      s->rank = r;
      if (!adr_pick (s, hits, n_hits, (end - t) / s->spc, &ho))
        break;
      if (!dp_async_dsss_receiver_seed_ok (s, ho.chip_phase,
                                           ho.doppler_hz_est))
        {
          s->refused_hits++;
          continue;
        }
      /* A dwell before this one, not yet taken, may have picked the same
         signal: its slot takes this dwell's fresher estimate, so a list
         taken after several dwells holds each signal once. */
      size_t slot = s->n_picks;
      for (size_t q = 0; q < s->n_picks && slot == s->n_picks; q++)
        if (adr_same_code_phase (adr_pick_phase_at (s, q, s->samples_in),
                                 ho.chip_phase, s->code_len))
          slot = q;
      s->pick_phase[slot]   = ho.chip_phase;
      s->pick_doppler[slot] = ho.doppler_hz_est;
      s->pick_cn0[slot]     = ho.cn0_dbhz_est;
      s->pick_at[slot]      = s->samples_in; /* `end`'s sample */
      if (slot == s->n_picks)
        s->n_picks++;
    }
  s->rank = rank;
  memcpy (s->excl, saved, sizeof saved);
}

/* steps()'s body. A hit, a refused hand-over or a decided refine hands the
 * rest of the call to itself here, so a call may pass through several
 * states; the public steps() below reports once, after all of them. */
static size_t
adr_steps (dp_async_dsss_receiver_state_t *state, const float _Complex *x,
           size_t x_len, float _Complex *out, size_t max_out)
{
  if (x_len == 0)
    return 0;
  state->state_samples += x_len;

  if (state->state == DP_ASYNC_DSSS_RX_LOST)
    state->both_down_samples += x_len; /* since the flags dropped */
  if (state->state == DP_ASYNC_DSSS_RX_LOST)
    return 0; /* consumed and discarded: the feeding loop has no case */
  if (state->state == DP_ASYNC_DSSS_RX_IDLE)
    return 0; /* a pooled receiver waits for the controller's seed */

  if (state->state == DP_ASYNC_DSSS_RX_SEARCHING)
    {
      /* The search's samples: x itself when the caller feeds the search
       * rate, else x resampled to it (srch_rs). Every search sample below
       * is counted in srch_n, the search timebase, and a hit's position is
       * mapped back to the input with adr_search_to_input(). At the search
       * rate already the two timebases are one and this loop is exactly
       * the search it replaces: no sample moves, no phase is added. */
      const float _Complex *y  = x;
      size_t                ny = x_len;
      if (state->srch_rs)
        {
          const size_t need
              = (size_t)ceil ((double)x_len * state->srch_ratio) + 4;
          if (need > state->srch_cap)
            {
              free (state->srch_buf);
              state->srch_buf = dp_xmallocn (need, sizeof *state->srch_buf);
              state->srch_cap = need;
            }
          ny = dp_resamp_execute (state->srch_rs, x, x_len, state->srch_buf,
                                  state->srch_cap);
          y  = state->srch_buf;
        }
      const uint64_t in0 = state->samples_in - x_len; /* x[0]'s index */
      size_t         yp  = 0;
      while (yp < ny)
        {
          /* A restarted search first runs out to the block grid. */
          if (state->align_pending)
            {
              const size_t skip = adr_align_skip (state, ny - yp);
              yp += skip;
              state->srch_n += skip;
              if (yp == ny)
                break;
            }
          /* The engine's own position and the hit's, one timebase, and the
           * same fail-closed bound -- the rule and why are at
           * dsss_receiver_core.c's steps(), which hands off the same way. */
          const uint64_t      before = dp_correlator_position (state->acq);
          dp_correlator_hit_t hits[DP_ASYNC_DSSS_RX_MAX_PEAKS];
          size_t n_hits = dp_correlator_push (state->acq, y + yp, ny - yp,
                                              hits, DP_ASYNC_DSSS_RX_MAX_PEAKS);
          /* With room for a whole dwell's list the push reports ONE dwell,
             every peak sharing its samples_consumed, and may frame on past
             it to the next dwell boundary. The hand-off resumes at the
             dwell's end; a search that goes on resumes where the ENGINE
             stopped, dp_correlator_consumed(), so no sample is pushed twice.
           */
          const uint64_t at = n_hits ? hits[0].samples_consumed - before : 0;
          if (n_hits == 0 || at == 0 || at > (uint64_t)(ny - yp))
            {
              state->srch_n += ny - yp;
              break;
            }
          const size_t taken = dp_correlator_consumed (state->acq);

          /* A hit is a seed the object made for itself -- the same path an
           * outside detection takes. The list is filtered first
           * (adr_pick(): exclusions, duplicates, rank); a dwell with no
           * peak at this receiver's rank seeds nothing and the search goes
           * on. dp_correlator_build_handoff() folds the phase into [0,
           * code_len), but not the Doppler: a hit at or past fs/2 is outside
           * the seed domain. Such a hit is refused as a seed and counted in
           * refused_hits, and the search goes on, as it would after no
           * hit. */
          /* The dwell ends at search sample srch_n + at, which carries input
           * index t (adr_search_to_input()). The live chain starts at
           * ceil(t), reaching back into the history when that is behind
           * this call (it holds the resampler's whole lag, so the clamp is
           * a guard, not a path), and every phase is carried from t to it:
           * (i0 - t) / spc chips, which adr_pick() applies, dilated, to
           * each hit before it compares any. The gap is the resampler's
           * lag, a few samples, and 0 at the search rate. */
          const double t    = adr_search_to_input (state, state->srch_n + at);
          double       i0   = ceil (t - 1e-9);
          const double back = (double)in0 - (double)state->srch_hist_len;
          if (i0 < back)
            i0 = back;
          if (i0 > (double)state->samples_in)
            i0 = (double)state->samples_in;
          if (state->pick_want)
            {
              /* The controller's search: report, never seed (§5). */
              adr_collect_picks (state, hits, n_hits, t);
              state->srch_n += taken;
              yp += taken;
              continue;
            }
          dp_correlator_handoff_t ho;
          const int               picked
              = adr_pick (state, hits, n_hits, (i0 - t) / state->spc, &ho);
          if (!picked
              || !dp_async_dsss_receiver_seed_ok (state, ho.chip_phase,
                                                  ho.doppler_hz_est))
            {
              if (picked)
                state->refused_hits++;
              state->srch_n += taken;
              yp += taken;
              continue;
            }
          const double phase = ho.chip_phase;
          state->srch_n += ny - yp;
          /* Accepted: the domain was just checked, and the receiver is
             searching, so the seed cannot refuse for either reason. */
          (void)dp_async_dsss_receiver_seed (state, phase, ho.doppler_hz_est,
                                             ho.cn0_dbhz_est);
          if (i0 >= (double)in0)
            {
              const size_t off = (size_t)((uint64_t)i0 - in0);
              return adr_steps (state, x + off, x_len - off, out, max_out);
            }
          const size_t need = (size_t)(in0 - (uint64_t)i0);
          /* Trusted, like every allocation on this path: a sum that does
             not fit aborts, and so does the byte product (dp_xmallocn). */
          size_t join_len;
          if (!dp_size_add (need, x_len, &join_len))
            abort ();
          float _Complex *join = dp_xmallocn (join_len, sizeof *join);
          memcpy (join, state->srch_hist + state->srch_hist_len - need,
                  need * sizeof *join);
          memcpy (join + need, x, x_len * sizeof *join);
          const size_t n_out = adr_steps (state, join, join_len, out, max_out);
          free (join);
          return n_out;
        }
      adr_hist_push (state, x, x_len);
      return 0;
    }

  if (state->state == DP_ASYNC_DSSS_RX_REFINING)
    {
      const uint64_t before = state->refine_samples_fed; /* x[0]'s index */
      state->refine_samples_fed += x_len;
      const size_t taken = adr_process_refine (state, x, x_len);

      if (!adr_refine_decided (state))
        {
          adr_refine_hist_push (state, x, x_len);
          return 0; /* still refining, no output yet */
        }

      /* The live chain starts there whatever the chunking (#2974), and it is
       * known before the estimate is made: a call that decides, or finds the
       * refine decided, without reaching it returns here, and the estimate
       * runs once, on the call that does. The fine hand-over decides after
       * whole blocks of tsamps samples, up to a period's fraction a period
       * short of the start: 430 samples at 11 MSa/s and 2.2 GHz.
       *
       * CarrierAcquisition's refine is the other way round. Its estimate
       * ignores the chain's lag (the Dll's framing, the RateConverter's), so
       * it decides at D, up to that lag past the start -- 7 samples at 2.5
       * samples a chip, 231 at 3 samples a chip and 3000 sym/s -- and the
       * start can lie in input an earlier call passed. The ring holds the
       * last refine_hist_cap samples before this call, the most that refine
       * can decide past its estimate (the field's comment derives it), so
       * the start is reached at every chunking.
       *
       * The fallback, for a refine whose lag the cap does not cover (a
       * refine Dll drifting on noise; no signal geometry measured): a
       * start before D - cap, the oldest sample held at every chunking,
       * moves on to the first ceil(k * period) at or past it, k whole
       * periods, the fraction carried in the phase. Where the cap covers the
       * lag that point is at or before the estimate, so the estimate stands. A
       * call that took nothing (the refine decided before it) holds a start at
       * or past its first sample, so it needs nothing older. */
      const double   period = (double)state->code_len * state->spc;
      uint64_t       samples_consumed_refine = adr_refine_start (state);
      const uint64_t fed_total               = state->refine_samples_fed;
      uint64_t       held                    = before;
      if (taken)
        {
          const uint64_t d   = before + (uint64_t)taken;
          const uint64_t cap = (uint64_t)state->refine_hist_cap;
          /* The ring holds min(before, cap) samples behind x (set_state
             takes no other count), so a start at or past this is held. */
          held = d > cap ? d - cap : 0;
        }
      const uint64_t held_start = adr_period_start_at (period, held);
      if (samples_consumed_refine < held_start)
        samples_consumed_refine = held_start;
      if (samples_consumed_refine > fed_total)
        {
          adr_refine_hist_push (state, x, x_len);
          return 0; /* the live chain's first sample is still to come */
        }
      const int ca_ready = state->ca && state->ca->ready;
      double    refined_doppler_hz_est
          = state->seed_doppler_hz_est
            + (ca_ready ? state->ca->residual_hz : 0.0); /* else unrefined */
      int ho_src = ca_ready ? DP_ASYNC_DSSS_RX_HO_DATA : DP_ASYNC_DSSS_RX_HO_SEED;
      /* The fine estimate, when its check passes: the squared sums' tone
         is at M times the residual against the refine's LO (the seed),
         located by PolynomialPhaseEstimator, in cycles a sum, at fine.k
         sums a code period. The check is the peak's peak-to-mean against
         what noise alone passes at the receiver's pfa. Where it does
         not pass, the seed is refused below. */
      state->fine_hz = state->fine_snr_db = NAN;
      if (state->fine_on && state->fine_n >= 4)
        {
          const dp_ppe_result_t r = dp_ppe_estimate (
              state->fine_ppe, state->fine_buf, state->fine_n);
          const double T = (double)state->code_len / state->chip_rate;
          /* The frequency handed over is the tone's at the buffer's end
             (the estimator's rate is the chirp's, cycles a sum squared,
             from the first sum). */
          const double thr = dp_ppe_noise_threshold_db (
              state->fine_ppe, state->fine_n, state->pfa);
          const double f_end
              = r.freq_norm + r.rate_norm * (double)(state->fine_n - 1);
          state->fine_hz
              = f_end * (double)state->fine.k / T / (double)state->m;
          state->fine_snr_db = r.snr_db;
          if (state->tlm)
            {
              dp_tlm_emit (state->tlm, state->tlm_fine_hz, state->fine_hz);
              dp_tlm_emit (state->tlm, state->tlm_fine_snr, r.snr_db);
              dp_tlm_emit (state->tlm, state->tlm_fine_n,
                           (double)state->fine_n);
              dp_tlm_emit (state->tlm, state->tlm_fine_thr, thr);
            }
          if (r.snr_db >= thr)
            {
              refined_doppler_hz_est
                  = state->seed_doppler_hz_est + state->fine_hz;
              ho_src = DP_ASYNC_DSSS_RX_HO_FINE;
            }
        }
      const size_t tail_len = (size_t)(fed_total - samples_consumed_refine);
      const float _Complex *tail;
      float _Complex       *join = NULL;
      if (tail_len > x_len)
        {
          /* Behind this call: the ring's newest samples, which end at
             x[0]. */
          const size_t need = tail_len - x_len;
          join              = dp_xmallocn (tail_len, sizeof *join);
          adr_refine_hist_tail (state, join, need);
          memcpy (join + need, x, x_len * sizeof *join);
          tail = join;
        }
      else
        tail = x + (x_len - tail_len);
      /* This call is the refine's too, so the ring keeps every refine
         sample, the hand-over's included: it always holds
         min(refine_samples_fed, cap), the one count set_state accepts. */
      adr_refine_hist_push (state, x, x_len);

      /* The code phase the live chain starts from: the seed's, ADVANCED by
       * the clock dilation over the refine. A whole number of periods is
       * zero net advance only on an undilated clock; at 20 ppm the code
       * runs 100 chips/s ahead, 1.2 chips over a 12 ms refine and 5 over
       * 53 ms, and a live Dll seeded 1.5 chips off is outside its pull-in
       * -- nothing downstream locked (doppler#1249). The refine-stage
       * Dll's own tracked phase is NOT the answer: at the floor it wanders
       * by 13 chips over the same 53 ms (measured), where the dilation
       * model from the refined Doppler is within a tenth of a chip. Off
       * when carrier_freq_hz == 0: no carrier, no dilation to model. */
      /* The live chain's Dll is built under dp_xnn, which aborts on a
         non-finite init phase or one outside [0, code_len): a refined value
         failing that takes the failed-refine path, the seed's own Doppler
         and phase (doppler#2103). What survives is then held to the seed
         domain, the same test a hit is (#2461 #122): a refined Doppler at or
         past fs/2 is no Doppler this receiver can report, so the hand-over
         is refused like a hit -- counted in refused_hits, the search reset,
         and the rest of this call searched. */
      double handover_chip_phase = adr_handover_phase (
          state, refined_doppler_hz_est, samples_consumed_refine);
      if (!isfinite (refined_doppler_hz_est) || !isfinite (handover_chip_phase)
          || handover_chip_phase < 0.0
          || handover_chip_phase >= (double)state->code_len)
        {
          refined_doppler_hz_est = state->seed_doppler_hz_est;
          ho_src                 = DP_ASYNC_DSSS_RX_HO_SEED;
          handover_chip_phase    = adr_handover_phase (
              state, refined_doppler_hz_est, samples_consumed_refine);
        }
      /* A receiver with the fine hand-over never tracks the bare seed: the
         estimate looked and found no signal, which is how a false
         detection ends (doppler#3791). Handed over, it held the receiver
         until its release, or for good with none. Without the fine hand-over
         the seed still stands in. */
      const int declined = state->fine_on && ho_src == DP_ASYNC_DSSS_RX_HO_SEED;
      if (declined
          || !dp_async_dsss_receiver_seed_ok (state, handover_chip_phase,
                                              refined_doppler_hz_est))
        {
          /* Refused, as a hit outside the domain is. Not reset(): that
             would zero the refusal count this increments. The tail is the
             search's; entering searching restarts state_samples, so the
             recursion counts it once. */
          state->refused_hits++;
          /* The refused Doppler is not left readable: searching reads the
             estimates as reset() leaves them. */
          state->seed_doppler_hz_est = 0.0;
          state->doppler_hz_est      = 0.0;
          adr_restart_search (state, state->samples_in - tail_len);
          adr_enter (state, adr_unheld (state));
        }
      else
        {
          adr_seed_track_chain (state, handover_chip_phase,
                                refined_doppler_hz_est);
          adr_enter (state, DP_ASYNC_DSSS_RX_TRACKING);
          state->doppler_hz_est = refined_doppler_hz_est;
          state->ho_src         = ho_src;
        }
      const size_t n_out = adr_steps (state, tail, tail_len, out, max_out);
      free (join);
      return n_out;
    }

  size_t n_out = adr_track_chain (state, x, x_len, out, max_out);
  adr_release_clock (state, x_len);
  return n_out;
}

/* One call's work as it was before the store: every symbol it produces is
   written to `out`, which holds `max_out`, the call's bound plus one. */
static size_t
adr_steps_call (dp_async_dsss_receiver_state_t *state, const float _Complex *x,
                size_t x_len, float _Complex *out, size_t max_out)
{
  /* Counted up front: every tail adr_steps() recurses on ends where this
     call's input ends, so a tail of t samples starts at samples_in - t. */
  state->samples_in += x_len;
  state->call_in0 = state->samples_in - x_len;
  /* The loops' NCO phases at this call's first sample, before it runs:
     the chain still holds car_carry_len samples it has not wiped, so the
     first new sample is that many past the NCOs' next one. */
  double ph_car = 0.0, ph_code = 0.0;
  if (state->tlm && x_len)
    {
      ph_car  = dp_carrier_nda_get_nco_phase_ahead (&state->car,
                                                    state->car_carry_len);
      ph_code = dp_dll_get_code_phase_ahead (state->dll, state->car_carry_len);
    }
  size_t n_out = adr_steps (state, x, x_len, out, max_out);
  /* The lifecycle, once a call and after it, on the block's stamp: where
     the receiver ended up, the Doppler its chain was built from, and the
     hits refused so far. An empty call changed nothing and reports nothing,
     which also keeps every probe within one record per input sample. */
  if (state->tlm && x_len)
    {
      /* No despreader: the count goes on, less the samples a hit can still
         reach back into, so where it stops never depends on the push. */
      if (state->state != DP_ASYNC_DSSS_RX_REFINING
          && state->state != DP_ASYNC_DSSS_RX_TRACKING)
        adr_epoch_idle (state, (double)state->samples_in
                                   - (double)state->srch_hist_cap);
      /* A dwell is a whole number of frames and the first begins at the
         engine's position 0, so how far the current one is in is the
         position past the last multiple of it. */
      if (state->state == DP_ASYNC_DSSS_RX_SEARCHING && state->tlm_acq_fill >= 0)
        {
          const dp_correlator_search_t *srch = state->acq->search;
          const uint64_t dwell = (uint64_t)srch->n_noncoh * srch->coherent_bins
                                 * srch->code_bins;
          dp_tlm_emit (state->tlm, state->tlm_acq_fill,
                       (double)(dp_correlator_position (state->acq) % dwell)
                           / (double)dwell);
        }
      dp_tlm_emit (state->tlm, state->tlm_state, (double)state->state);
      dp_tlm_emit (state->tlm, state->tlm_handover, state->doppler_hz_est);
      dp_tlm_emit (state->tlm, state->tlm_refused,
                   (double)state->refused_hits);
      dp_tlm_emit (state->tlm, state->tlm_ho_src, (double)state->ho_src);
      dp_tlm_emit (state->tlm, state->tlm_cn0, state->cn0_dbhz_est);
      dp_tlm_emit (state->tlm, state->tlm_phase_car, ph_car);
      dp_tlm_emit (state->tlm, state->tlm_phase_code, ph_code);
      dp_tlm_emit (state->tlm, state->tlm_release,
                   state->lost_confirm_samples
                       ? (double)state->both_down_samples
                             / (double)adr_release_limit (state)
                       : 0.0);
    }
  return n_out;
}

/* The receiver's own call, in the shape the store calls it. */
static size_t
adr_steps_call_cb (void *ctx, const float _Complex *x, size_t x_len,
                   float _Complex *out, size_t max_out)
{
  return adr_steps_call (ctx, x, x_len, out, max_out);
}

/* The code-only reference's decision ring. It keeps the RAW outputs, before
   any flip, so the window's sign is the receiver's own and not the flip's. */
/* A decision is the sign of the real part: BPSK's two symbols on one axis. */
static int
adr_ref_dec (float _Complex v)
{
  return crealf (v) >= 0.0f;
}

/* Append one raw output and keep ref_trans, the count of adjacent pairs
   whose decisions differ among the ring's live entries, exact in integers.
   Once the ring is full the oldest entry leaves first, with its pair to the
   next one; the new entry then pairs with the newest live one. */
static void
adr_ref_push (dp_async_dsss_receiver_state_t *s, float _Complex v)
{
  const size_t W = s->ref_span;
  if (s->ref_len == W)
    s->ref_trans -= adr_ref_dec (s->ref_buf[s->ref_head])
                    != adr_ref_dec (s->ref_buf[(s->ref_head + 1) % W]);
  if (s->ref_len > 0)
    s->ref_trans += adr_ref_dec (s->ref_buf[(s->ref_head + W - 1) % W])
                    != adr_ref_dec (v);
  s->ref_buf[s->ref_head] = v;
  s->ref_head             = (s->ref_head + 1) % W;
  if (s->ref_len < W)
    s->ref_len++;
}

/* Declare a window when the ring is full, its transitions are below the
   threshold (an O(1) test on the running count), and its summed real parts
   carry at least DP_ASYNC_DSSS_RX_REF_SIGN_FRAC of their total magnitude. The
   sum is taken exactly, over the ring oldest first, and only on a candidate,
   so a silent or cancelling ring is refused with no float drift to decide
   it.

   The polarity is the sign of that sum. The library's bit-to-symbol map is
   1 - 2b (bit 0 is +1, bit 1 is -1), and the code-only window is bit 0, so
   an upright lock reads the window positive. A window that sums negative is
   an inverted lock, and the outputs from there on are multiplied by -1. */
static void
adr_ref_detect (dp_async_dsss_receiver_state_t *s)
{
  if (s->ref_len < s->ref_span || s->ref_trans >= s->ref_k)
    return;
  double sum = 0.0, total = 0.0;
  for (size_t i = 0; i < s->ref_span; i++)
    {
      const double re
          = (double)crealf (s->ref_buf[(s->ref_head + i) % s->ref_span]);
      sum += re;
      total += fabs (re);
    }
  if (!(total > 0.0)
      || fabs (sum) < (double)DP_ASYNC_DSSS_RX_REF_SIGN_FRAC * total)
    return;
  s->ref_pol   = sum < 0.0 ? -1 : 1;
  s->ref_known = 1;
}

/* The running transition count of a ring with `len` live entries, from its
   positional contents: what push() maintains, recomputed on set_state(). */
static size_t
adr_ref_trans_of (const dp_async_dsss_receiver_state_t *s)
{
  const size_t W = s->ref_span, len = s->ref_len;
  size_t       n = 0;
  if (len < 2)
    return 0;
  for (size_t i = 0; i + 1 < len; i++)
    n += adr_ref_dec (s->ref_buf[(s->ref_head + W - len + i) % W])
         != adr_ref_dec (s->ref_buf[(s->ref_head + W - len + i + 1) % W]);
  return n;
}

/* The outputs of one call, in order. The receiver emits one output per
   symbol (measured: a 4275-symbol record gives 3879 outputs once locked), so
   each output is a decision. A flip is applied once a window has been
   found, to every output from that detection on. */
static void
adr_ref_apply (dp_async_dsss_receiver_state_t *s, float _Complex *out,
               size_t n_out)
{
  if (!s->ref_span)
    return;
  for (size_t k = 0; k < n_out; k++)
    {
      adr_ref_push (s, out[k]);
      adr_ref_detect (s);
      if (s->ref_known && s->ref_pol < 0)
        out[k] = -out[k];
    }
}

int
dp_async_dsss_receiver_configure_reference (
    dp_async_dsss_receiver_state_t *state, size_t window_len)
{
  if (window_len == 1)
    return DP_ERR_INVALID;
  if (window_len == 0)
    {
      free (state->ref_buf);
      state->ref_buf   = NULL;
      state->ref_win   = 0;
      state->ref_span  = 0;
      state->ref_k     = 0;
      state->ref_len   = 0;
      state->ref_head  = 0;
      state->ref_pol   = 1;
      state->ref_known = 0;
      state->ref_trans = 0;
      adr_size_settle (state);
      return DP_OK;
    }
  const size_t span = window_len < DP_ASYNC_DSSS_RX_REF_SPAN
                          ? window_len
                          : (size_t)DP_ASYNC_DSSS_RX_REF_SPAN;
  uint32_t     k    = 0;
  if (dp_det_transition_threshold (span, DP_ASYNC_DSSS_RX_REF_PE,
                                   DP_ASYNC_DSSS_RX_REF_TARGET, &k, NULL)
      != DP_OK)
    return DP_ERR_INVALID;
  /* The threshold above refused before anything changed, so the old ring
     is released only here, once the new one is in hand. */
  free (state->ref_buf);
  state->ref_buf   = dp_xcallocn (span, 1, sizeof *state->ref_buf);
  state->ref_win   = window_len;
  state->ref_span  = span;
  state->ref_k     = (size_t)k;
  state->ref_len   = 0;
  state->ref_head  = 0;
  state->ref_pol   = 1;
  state->ref_known = 0;
  state->ref_trans = 0;
  adr_size_settle (state);
  return DP_OK;
}

size_t
dp_async_dsss_receiver_steps (dp_async_dsss_receiver_state_t *state,
                              const float _Complex *x, size_t x_len,
                              float _Complex *out, size_t max_out)
{
  const size_t n = dp_sym_hold_steps (
      state->hold_buf, &state->hold_len, state->hold_cap, &state->steps_buf,
      &state->steps_cap, &state->consumed, adr_steps_bound (state, x_len),
      adr_steps_call_cb, state, x, x_len, out, max_out);
  adr_ref_apply (state, out, n);
  return n;
}

int
dp_async_dsss_receiver_configure_search_raw (
    dp_async_dsss_receiver_state_t *state, size_t doppler_bins,
    size_t n_noncoh)
{
  const int rc = dp_correlator_configure_search_raw (state->acq, doppler_bins,
                                                     n_noncoh, NULL);
  /* An accepted search config drains the engine (dp_correlator_reset()), so
     its next dwell starts on the block grid like any restarted search's. */
  if (rc == 0)
    state->align_pending = true;
  return rc;
}

int
dp_async_dsss_receiver_set_threads (dp_async_dsss_receiver_state_t *state,
                                    int                             n)
{
  return dp_correlator_set_threads (state->acq, n);
}

int
dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                   bool                            on)
{
  state->pooled = on;
  if (on && state->state == DP_ASYNC_DSSS_RX_SEARCHING)
    adr_enter (state, DP_ASYNC_DSSS_RX_IDLE);
  else if (!on && state->state == DP_ASYNC_DSSS_RX_IDLE)
    {
      adr_restart_search (state, state->samples_in);
      adr_enter (state, DP_ASYNC_DSSS_RX_SEARCHING);
    }
  return DP_OK;
}

int
dp_async_dsss_receiver_set_search_only (dp_async_dsss_receiver_state_t *state,
                                        size_t n_picks)
{
  if (n_picks > DP_ASYNC_DSSS_RX_MAX_PEAKS)
    return DP_ERR_INVALID;
  state->pick_want = n_picks;
  if (n_picks == 0)
    state->n_picks = 0;
  return DP_OK;
}

size_t
dp_async_dsss_receiver_take_picks (dp_async_dsss_receiver_state_t *state,
                                   double *chip_phase, double *doppler_hz,
                                   double *cn0_dbhz, size_t max)
{
  const size_t n = state->n_picks < max ? state->n_picks : max;
  for (size_t k = 0; k < n; k++)
    {
      /* Carried from its call's end to the sample after the last fed:
         nothing when it is taken right after that call. */
      chip_phase[k] = adr_pick_phase_at (state, k, state->samples_in);
      doppler_hz[k] = state->pick_doppler[k];
      cn0_dbhz[k]   = state->pick_cn0[k];
    }
  state->n_picks = 0;
  memset (state->pick_phase, 0, sizeof state->pick_phase);
  memset (state->pick_doppler, 0, sizeof state->pick_doppler);
  memset (state->pick_cn0, 0, sizeof state->pick_cn0);
  memset (state->pick_at, 0, sizeof state->pick_at);
  return n;
}

int
dp_async_dsss_receiver_set_rank (dp_async_dsss_receiver_state_t *state,
                                 size_t                          rank)
{
  if (rank >= DP_ASYNC_DSSS_RX_MAX_PEAKS)
    return DP_ERR_INVALID;
  state->rank = rank;
  return DP_OK;
}

size_t
dp_async_dsss_receiver_get_rank (const dp_async_dsss_receiver_state_t *state)
{
  return state->rank;
}

int
dp_async_dsss_receiver_set_exclusions (dp_async_dsss_receiver_state_t *state,
                                       const double *phases, size_t phases_len)
{
  if (phases_len > DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS || (phases_len && !phases))
    return DP_ERR_INVALID;
  for (size_t i = 0; i < phases_len; i++)
    if (!isfinite (phases[i]))
      return DP_ERR_INVALID;
  /* Checked whole, then committed: a refusal leaves the list as it was. */
  const double cl = (double)state->code_len;
  for (size_t i = 0; i < phases_len; i++)
    state->excl[i] = dp_fmod_pos (phases[i], cl);
  for (size_t i = phases_len; i < DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS; i++)
    state->excl[i] = 0.0;
  state->n_excl  = phases_len;
  state->excl_at = state->samples_in; /* the sample they name */
  return DP_OK;
}

size_t
dp_async_dsss_receiver_get_n_exclusions (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->n_excl;
}

int
dp_async_dsss_receiver_get_threads (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->acq->search->threads;
}

size_t
dp_async_dsss_receiver_get_carrier_lock_n_noncoh (
    const dp_async_dsss_receiver_state_t *state)
{
  return (size_t)state->car_blk;
}

size_t
dp_async_dsss_receiver_get_coherent_bins (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->acq->search->coherent_bins;
}

int
dp_async_dsss_receiver_set_refine_min_blocks (
    dp_async_dsss_receiver_state_t *state, size_t n_blocks)
{
  state->refine_min_blocks = n_blocks;
  return DP_OK;
}

void
dp_async_dsss_receiver_configure_lock_raw (
    dp_async_dsss_receiver_state_t *state, double up_thresh,
    double down_thresh, size_t n_looks, double alpha, uint32_t n_up,
    uint32_t n_down)
{
  dp_dll_configure_lock_raw (state->dll, up_thresh, down_thresh, n_looks,
                             alpha, n_up, n_down);
}

/* The whole carrier the live chain holds, Hz: loop 1's (the pre-despread
 * carrier loop, in cycles per front-end sample) plus what loop 2 -- the
 * post-despread MpskReceiver, at sps * symbol_rate -- has taken up beyond
 * it, its loop-filter integrator. status() reports it and
 * configure_chain_raw() re-seeds a rebuilt chain from it (doppler#1261,
 * #2414): one sum, so the two cannot disagree. */
static double
adr_tracked_doppler_hz (const dp_async_dsss_receiver_state_t *s)
{
  return dp_carrier_nda_get_norm_freq (&s->car) * s->chip_rate * (double)s->spc
         + dp_mpsk_receiver_get_norm_freq (s->rx)
               * ((double)s->sps * s->symbol_rate);
}

int
dp_async_dsss_receiver_configure_chain_raw (
    dp_async_dsss_receiver_state_t *state, size_t segments, size_t sps, int n)
{
  /* The new grid's chain is checked as create() checked the first, before
     anything is rebuilt: a period past what the Dll's aid takes, or an `n`
     MpskReceiver refuses, would abort the rebuild under dp_xnn (doppler#2103,
     #2421). A negative `n` is refused before the cast. */
  /* Held symbols belong to the grid that made them and size its store: a
     grid change while any are held is refused, so the caller drains first
     and none is dropped (#2469). */
  if (state->hold_len || n < 0 || !dp_mpsk_rx_m_out_ok ((double)sps, (size_t)n, 0)
      || !adr_track_chain_ok (state->code_len, state->chip_rate,
                              state->symbol_rate, segments, sps, state->spc))
    return -1;

  /* Read before the rebuild, while sps is still the old grid's: the sum
     is loop 1 PLUS loop 2. Loop 2's residual alone (what this read before
     #2414) dropped loop 1's carrier, so a receiver tracking +2.4 kHz was
     rebuilt near 0 Hz and lost the signal. The phase is the stream's next
     sample's, not the Dll's: the rebuild drops the samples the old chain
     carried, so the new chain's first sample is the stream's next (#3063). */
  double chip_phase     = adr_live_chip_phase (state);
  double doppler_hz_now = adr_tracked_doppler_hz (state);

  adr_rebuild_track_chain (state, chip_phase, doppler_hz_now, segments, sps,
                           n);
  /* The store follows the grid: the chain's bound at a code period on the
     new one. Nothing is held (refused above), so it is resized empty. */
  const size_t cap = adr_chain_bound (state, state->tsamps);
  state->hold_buf
      = dp_xreallocn (state->hold_buf, cap, sizeof *state->hold_buf);
  state->hold_cap = cap;
  return 0;
}

int
dp_async_dsss_receiver_get_tracking (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_TRACKING;
}
int
dp_async_dsss_receiver_get_refining (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_REFINING;
}
dp_async_dsss_receiver_status_t
dp_async_dsss_receiver_status (const dp_async_dsss_receiver_state_t *s)
{
  /* Where the emitter is NOW. Once tracking (and held where it was in
   * lost) the estimate is the WHOLE carrier: loop 1's, in cycles per
   * front-end sample, plus what loop 2 -- the post-despread MpskReceiver
   * loop, at sps * symbol_rate -- has taken up beyond it, its loop-filter
   * integrator, the same sum configure_chain_raw() re-seeds a rebuilt
   * chain from (doppler#1261). While refining it is the seed, the
   * frequency the refine's LO was set to; searching has no emitter. */
  double fs = s->chip_rate * (double)s->spc;
  double doppler_hz;
  switch (s->state)
    {
    case DP_ASYNC_DSSS_RX_TRACKING:
    case DP_ASYNC_DSSS_RX_LOST:
      doppler_hz = adr_tracked_doppler_hz (s);
      break;
    case DP_ASYNC_DSSS_RX_REFINING:
      doppler_hz = dp_lo_get_norm_freq (&s->refine_lo) * fs;
      break;
    default:
      doppler_hz = 0.0;
    }
  dp_async_dsss_receiver_status_t r = {
    .state                = s->state,
    .doppler_hz           = doppler_hz,
    .chip_phase           = dp_async_dsss_receiver_get_chip_phase (s),
    .code_rate            = dp_async_dsss_receiver_get_code_rate (s),
    .cn0_dbhz_est         = s->cn0_dbhz_est,
    .code_locked          = dp_async_dsss_receiver_get_code_locked (s),
    .locked               = dp_async_dsss_receiver_get_locked (s),
    .symbol_locked        = dp_async_dsss_receiver_get_symbol_locked (s),
    .carrier_locked       = dp_carrier_nda_get_locked (&s->car),
    .demod_carrier_locked = s->rx ? dp_mpsk_receiver_get_locked (s->rx) : 0,
    .sync_locked
    = s->rx ? dp_mpsk_receiver_get_sync_locked (s->rx) && s->settled : 0,
    .lock_metric           = dp_async_dsss_receiver_get_lock_metric (s),
    .lock_threshold        = dp_async_dsss_receiver_get_lock_threshold (s),
    .car_last_error        = dp_async_dsss_receiver_get_car_last_error (s),
    .mpsk_last_error       = dp_async_dsss_receiver_get_mpsk_last_error (s),
    .state_samples         = s->state_samples,
    .both_down_samples     = s->both_down_samples,
    .refused_hits          = s->refused_hits,
    .carrier_lock_n_noncoh = s->car_blk,
  };
  return r;
}

int
dp_async_dsss_receiver_get_lost (const dp_async_dsss_receiver_state_t *state)
{
  return state->state == DP_ASYNC_DSSS_RX_LOST;
}
double
dp_async_dsss_receiver_get_doppler_hz (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->doppler_hz_est;
}
double
dp_async_dsss_receiver_get_cn0_dbhz_est (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->cn0_dbhz_est;
}
size_t
dp_async_dsss_receiver_get_segments (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->segments;
}
size_t
dp_async_dsss_receiver_get_sps (const dp_async_dsss_receiver_state_t *state)
{
  return state->sps;
}
int
dp_async_dsss_receiver_get_n (const dp_async_dsss_receiver_state_t *state)
{
  return state->n;
}
double
dp_async_dsss_receiver_get_chip_phase (
    const dp_async_dsss_receiver_state_t *state)
{
  /* Refining has no live Dll yet: the signal it holds is the seed's, at the
     seed's phase advanced by the clock dilation since -- the one formula
     the hand-over starts the live chain from. A controller excludes this
     phase, so it must name the signal, not read 0 (#2525). */
  if (state->state == DP_ASYNC_DSSS_RX_REFINING)
    return adr_handover_phase (state, state->seed_doppler_hz_est,
                               state->refine_samples_fed);
  return adr_live_chip_phase (state);
}
double
dp_async_dsss_receiver_get_code_rate (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_code_rate (state->dll);
}
double
dp_async_dsss_receiver_get_lock (const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock (state->rx);
}
double
dp_async_dsss_receiver_get_norm_freq (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_norm_freq (state->rx);
}

double
dp_async_dsss_receiver_get_nco_freq (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_nco_freq (state->rx);
}

int
dp_async_dsss_receiver_get_locked (const dp_async_dsss_receiver_state_t *state)
{
  return adr_all_locked (state);
}

int
dp_async_dsss_receiver_get_symbol_locked (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx ? dp_mpsk_receiver_get_locked (state->rx) : 0;
}

double
dp_async_dsss_receiver_get_lock_metric (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx ? dp_mpsk_receiver_get_lock (state->rx) : 0.0;
}

double
dp_async_dsss_receiver_get_lock_threshold (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->rx->l.car_lock.up_thresh;
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_sym_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock_rule (state->rx);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_car_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_get_lock_rule (&state->car);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_code_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_lock_rule (state->dll);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_demod_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_lock_rule (state->rx);
}

dp_lockdet_rule_t
dp_async_dsss_receiver_get_demod_sync_lock_rule (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_sync_lock_rule (state->rx);
}

int
dp_async_dsss_receiver_get_handover_source (
    const dp_async_dsss_receiver_state_t *state)
{
  return state->ho_src;
}

int
dp_async_dsss_receiver_get_code_locked (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_dll_get_locked (state->dll);
}

double
dp_async_dsss_receiver_get_settle_time (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_settle_time (state->rx);
}

double
dp_async_dsss_receiver_get_car_last_error (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_loop_error (dp_carrier_nda_get_last_error (&state->car));
}

double
dp_async_dsss_receiver_get_car_nco_freq (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_carrier_nda_get_nco_freq (&state->car);
}

double
dp_async_dsss_receiver_get_mpsk_last_error (
    const dp_async_dsss_receiver_state_t *state)
{
  return dp_mpsk_receiver_get_last_error (state->rx);
}

size_t
dp_async_dsss_receiver_state_bytes (const dp_async_dsss_receiver_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (dp_async_dsss_receiver_extra_t)
         + dp_correlator_state_bytes (s->acq)
         + dp_lo_state_bytes (&s->refine_lo)
         + dp_dll_state_bytes (s->refine_dll)
         + (s->ca ? dp_RateConverter_state_bytes (s->refine_rc)
                        + dp_carrier_acq_state_bytes (s->ca)
                  : 0)
         + dp_carrier_nda_state_bytes (&s->car)
         + dp_carrier_nda_state_bytes (&s->car_held)
         + dp_dll_state_bytes (s->dll) + dp_RateConverter_state_bytes (s->rc)
         + dp_mpsk_receiver_state_bytes (s->rx)
         + (s->srch_rs ? dp_resamp_state_bytes (s->srch_rs) : 0)
         + s->srch_hist_cap * sizeof (float _Complex)
         + s->tsamps * sizeof (float _Complex)
         + s->refine_hist_cap * sizeof (float _Complex)
         + s->fine_cap * sizeof (float _Complex)
         + s->hold_cap * sizeof (float _Complex)
         + s->ref_span * sizeof (float _Complex);
}

void
dp_async_dsss_receiver_get_state (const dp_async_dsss_receiver_state_t *s,
                                  void                                 *blob)
{
  DP_GET_OPEN (DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
               DP_ASYNC_DSSS_RECEIVER_STATE_VERSION,
               dp_async_dsss_receiver_state_bytes (s));
  dp_async_dsss_receiver_extra_t extra = {
    .state               = (uint8_t)s->state,
    .seed_chip_phase     = s->seed_chip_phase,
    .seed_doppler_hz_est = s->seed_doppler_hz_est,
    .doppler_hz_est      = s->doppler_hz_est,
    .cn0_dbhz_est        = s->cn0_dbhz_est,
    .segments            = (uint64_t)s->segments,
    .sps                 = (uint64_t)s->sps,
    .n                   = (uint64_t)s->n,
    .refine_segments     = (uint64_t)s->refine_segments,
    .refine_samples_fed  = s->refine_samples_fed,
    .car_carry_len       = (uint64_t)s->car_carry_len,
    .state_samples       = s->state_samples,
    .both_down_samples   = s->both_down_samples,
    .had_lock            = (uint8_t)(s->had_lock != 0),
    .car_coasting        = (uint8_t)(s->car_coasting != 0),
    .refused_hits        = s->refused_hits,
    .refine_min_blocks   = (uint64_t)s->refine_min_blocks,
    .samples_in          = s->samples_in,
    .align_pending       = (uint64_t)(s->align_pending != 0),
    .rank                = (uint64_t)s->rank,
    .n_excl              = (uint64_t)s->n_excl,
    .srch_origin         = s->srch_origin,
    .srch_n              = s->srch_n,
    .srch_hist_len       = (uint64_t)s->srch_hist_len,
    .pooled              = (uint64_t)(s->pooled != 0),
    .pick_want           = (uint64_t)s->pick_want,
    .n_picks             = (uint64_t)s->n_picks,
    .refine_hist_cap     = (uint64_t)s->refine_hist_cap,
    .refine_hist_len     = (uint64_t)s->refine_hist_len,
    .excl_at             = s->excl_at,
    .ho_src              = (uint64_t)s->ho_src,
    .fine_n              = (uint64_t)s->fine_n,
    .hold_cap            = (uint64_t)s->hold_cap,
    .hold_len            = (uint64_t)s->hold_len,
  };
  memcpy (extra.pick_at, s->pick_at, sizeof extra.pick_at);
  memcpy (extra.excl, s->excl, sizeof extra.excl); /* tail kept zeroed */
  memcpy (extra.pick_phase, s->pick_phase, sizeof extra.pick_phase);
  memcpy (extra.pick_doppler, s->pick_doppler, sizeof extra.pick_doppler);
  memcpy (extra.pick_cn0, s->pick_cn0, sizeof extra.pick_cn0);
  extra.ref_win              = (uint64_t)s->ref_win;
  extra.ref_len              = (uint64_t)s->ref_len;
  extra.ref_head             = (uint64_t)s->ref_head;
  extra.ref_pol              = (int64_t)s->ref_pol;
  extra.ref_known            = (uint64_t)(s->ref_known != 0);
  extra.refine_periods       = s->refine_periods;
  extra.refine_dwell_periods = s->refine_dwell_periods;
  extra.settle_run           = s->settle_run;
  extra.settle_sign          = s->settle_sign;
  extra.settled              = (uint64_t)(s->settled != 0);
  dp_w_bytes (&_w, &extra, sizeof extra);
  DP_W_CHILD (&_w, dp_correlator, s->acq);
  DP_W_CHILD (&_w, dp_lo, &s->refine_lo);
  DP_W_CHILD (&_w, dp_dll, s->refine_dll);
  /* CarrierAcquisition's half, where create built it: like the search
     resampler below, this instance's layout. */
  if (s->ca)
    {
      DP_W_CHILD (&_w, dp_RateConverter, s->refine_rc);
      DP_W_CHILD (&_w, dp_carrier_acq, s->ca);
    }
  DP_W_CHILD (&_w, dp_carrier_nda, &s->car);
  DP_W_CHILD (&_w, dp_carrier_nda, &s->car_held);
  DP_W_CHILD (&_w, dp_dll, s->dll);
  DP_W_CHILD (&_w, dp_RateConverter, s->rc);
  DP_W_CHILD (&_w, dp_mpsk_receiver, s->rx);
  /* The search resampler, when there is one: create fixed whether there
     is (the rates), so the blob's layout is this instance's. */
  if (s->srch_rs)
    DP_W_CHILD (&_w, dp_resamp, s->srch_rs);
  /* The hand-off history's live samples, then zeros. */
  dp_w_cf32 (&_w, s->srch_hist, s->srch_hist_len);
  dp_w_zeros (&_w,
              (s->srch_hist_cap - s->srch_hist_len) * sizeof (float _Complex));
  /* The carry's live samples, then zeros: the rest of the buffer is an
     earlier period's or dp_xmalloc's, not state (#2076's sibling). */
  dp_w_cf32 (&_w, s->car_carry_buf, s->car_carry_len);
  dp_w_zeros (&_w, (s->tsamps - s->car_carry_len) * sizeof (float _Complex));
  /* The hand-over's ring, oldest first, then zeros. */
  {
    const size_t cap   = s->refine_hist_cap;
    const size_t len   = s->refine_hist_len;
    const size_t start = (s->refine_hist_head + cap - len) % cap;
    const size_t first = cap - start < len ? cap - start : len;
    dp_w_cf32 (&_w, s->refine_hist + start, first);
    dp_w_cf32 (&_w, s->refine_hist, len - first);
    dp_w_zeros (&_w, (cap - len) * sizeof (float _Complex));
  }
  /* The fine hand-over's sums, then zeros. */
  dp_w_cf32 (&_w, s->fine_buf, s->fine_n);
  dp_w_zeros (&_w, (s->fine_cap - s->fine_n) * sizeof (float _Complex));
  /* The held symbols, oldest first, then zeros. */
  dp_w_cf32 (&_w, s->hold_buf, s->hold_len);
  dp_w_zeros (&_w, (s->hold_cap - s->hold_len) * sizeof (float _Complex));
  /* The reference ring, positionally, as its head indexes it. */
  if (s->ref_span)
    dp_w_cf32 (&_w, s->ref_buf, s->ref_span);
}

/* Is c the carrier loop create() builds for s (adr_build_track_chain)? The
   blob's reject keys for the carrier children. bn is compared to the rule's
   value: a caller that retuned the live loop's bandwidth through
   dp_carrier_nda_set_bn() (the pull-in harness's --bn-carrier) has a loop
   this receiver did not build, and its blob is refused. */
static int
adr_carrier_is_built (const dp_async_dsss_receiver_state_t *s,
                      const dp_carrier_nda_state_t         *c)
{
  return c->m == 2 && c->t_upd == (double)s->tsamps
         && c->den == DP_CARRIER_NDA_DEN_UNIT
         && c->den_alpha == DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA
         && c->den_gamma == s->car_gamma && c->blk_len == s->car_blk
         && c->blk_pfa == DP_ASYNC_DSSS_RX_CAR_LOCK_PFA && c->bn == s->bn_carrier
         && c->zeta == 0.707;
}

/* Skip one child sub-blob on a peek reader, checking its envelope (magic,
   version, endian, size) as the child's own set_state would open: a
   clobbered header is refused here, before any child commits. The child's
   own set_state is the authority on its envelope; this restates its
   MAGIC and VERSION as a pre-check (no child exposes a validate-only
   entry), and must be kept in step with it. A payload the child refuses
   after its envelope passes is the composite case, doppler#2104. */
static int
adr_peek_child (dp_reader_t *pk, size_t bytes, uint32_t magic,
                uint16_t version)
{
  const void *c = dp_r_reserve (pk, bytes);
  return c && dp_state_validate (c, bytes, magic, version) == DP_OK;
}

int
dp_async_dsss_receiver_set_state (dp_async_dsss_receiver_state_t *s,
                                  const void                     *blob)
{
  DP_SET_OPEN (DP_ASYNC_DSSS_RECEIVER_STATE_MAGIC,
               DP_ASYNC_DSSS_RECEIVER_STATE_VERSION,
               dp_async_dsss_receiver_state_bytes (s));
  dp_async_dsss_receiver_extra_t extra;
  dp_r_bytes (&_r, &extra, sizeof extra);
  if (extra.segments != (uint64_t)s->segments || extra.sps != (uint64_t)s->sps
      || extra.n != (uint64_t)s->n
      || extra.refine_segments != (uint64_t)s->refine_segments
      || extra.car_carry_len >= (uint64_t)s->tsamps
      || extra.state > DP_ASYNC_DSSS_RX_LOST || extra.pooled > 1
      || extra.ho_src > DP_ASYNC_DSSS_RX_HO_FINE || extra.fine_n > s->fine_cap
      || (extra.state == DP_ASYNC_DSSS_RX_IDLE && !extra.pooled)
      || (extra.state == DP_ASYNC_DSSS_RX_SEARCHING && extra.pooled)
      || extra.pick_want > DP_ASYNC_DSSS_RX_MAX_PEAKS
      || extra.n_picks > DP_ASYNC_DSSS_RX_MAX_PEAKS || extra.align_pending > 1
      || extra.rank >= DP_ASYNC_DSSS_RX_MAX_PEAKS
      || extra.n_excl > DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS
      || extra.srch_origin > extra.samples_in
      || extra.srch_hist_len > (uint64_t)s->srch_hist_cap
      || extra.refine_hist_cap != (uint64_t)s->refine_hist_cap
      || extra.hold_cap != (uint64_t)s->hold_cap
      || extra.hold_len > extra.hold_cap
      /* The reference: its window is a layout key, its phase counts the
         receiver's own symbol, its polarity is +-1, and a window is only
         found on a full ring. Off means nothing is held. */
      || extra.ref_win != (uint64_t)s->ref_win
      || extra.ref_len > (uint64_t)s->ref_span
      || (s->ref_span ? extra.ref_head >= (uint64_t)s->ref_span
                      : extra.ref_head != 0)
      || (extra.ref_pol != 1 && extra.ref_pol != -1) || extra.ref_known > 1
      || (extra.ref_known && extra.ref_len < (uint64_t)s->ref_span)
      || (!s->ref_span && (extra.ref_known || extra.ref_pol != 1))
      || extra.settle_run > (uint64_t)s->settle_need || extra.settle_sign < -1
      || extra.settle_sign > 1 || extra.settled > 1
      || extra.refine_hist_len
             != (extra.refine_samples_fed < extra.refine_hist_cap
                     ? extra.refine_samples_fed
                     : extra.refine_hist_cap))
    return DP_ERR_INVALID;
  /* The refine's clock. The dwell is one a floor can give, from the fine
     hand-over's own to the cap; and the periods counted are the ones the
     samples fed make: exactly, less the carry, until the dwell is in, and
     at most that once it is. A count of more would decide on a short
     buffer, one of less late, with the hand-over's code phase wrong. */
  if (s->fine_on
          ? extra.refine_dwell_periods < adr_dwell_periods (s, s->fine.blocks)
                || extra.refine_dwell_periods
                       > adr_dwell_periods (s, s->refine_max_n_blocks)
                || extra.refine_periods > extra.refine_dwell_periods
          : extra.refine_dwell_periods != 0)
    return DP_ERR_INVALID;
  if (extra.refine_periods > extra.refine_samples_fed / s->tsamps)
    return DP_ERR_INVALID;
  if (s->fine_on && extra.state == DP_ASYNC_DSSS_RX_REFINING
      && extra.refine_periods < extra.refine_dwell_periods
      && extra.refine_samples_fed
             != extra.refine_periods * s->tsamps + extra.car_carry_len)
    return DP_ERR_INVALID;
  /* The samples the exclusions and picks name are ones already fed, and an
     untaken slot's is zero, as take_picks() leaves it. */
  if (extra.excl_at > extra.samples_in)
    return DP_ERR_INVALID;
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_PEAKS; i++)
    if (i < extra.n_picks ? extra.pick_at[i] > extra.samples_in
                          : extra.pick_at[i] != 0)
      return DP_ERR_INVALID;
  /* Only what set_exclusions() can leave: folded phases, a zeroed tail. */
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_EXCLUSIONS; i++)
    if (i < extra.n_excl
            ? !(extra.excl[i] >= 0.0 && extra.excl[i] < (double)s->code_len)
            : extra.excl[i] != 0.0)
      return DP_ERR_INVALID;
  /* Only what the picks can hold: folded phases, the seed domain's
     Dopplers, a zeroed tail. */
  for (size_t i = 0; i < DP_ASYNC_DSSS_RX_MAX_PEAKS; i++)
    if (i < extra.n_picks
            ? !dp_async_dsss_receiver_seed_ok (s, extra.pick_phase[i],
                                               extra.pick_doppler[i])
                  || !isfinite (extra.pick_cn0[i])
            : (extra.pick_phase[i] != 0.0 || extra.pick_doppler[i] != 0.0
               || extra.pick_cn0[i] != 0.0))
      return DP_ERR_INVALID;
  /* A reacquire receiver never enters lost (its release resets it to
     searching), so lost is no state it can be in, and nothing would take
     it out: refused, as a state the object cannot reach. */
  if (s->reacquire && extra.state == DP_ASYNC_DSSS_RX_LOST)
    return DP_ERR_INVALID;
  /* Likewise refining, for a receiver built without the refine. */
  if (!s->refine && extra.state == DP_ASYNC_DSSS_RX_REFINING)
    return DP_ERR_INVALID;
  /* The seed fields are only ever what seed() accepted (or the zeros reset
     leaves), so a blob outside the seed domain is forged. Refused here,
     before any child is decoded: a NaN phase reached dp_xnn in the refine
     chain's Dll create (doppler#2103, through set_state). */
  if (!dp_async_dsss_receiver_seed_ok (s, extra.seed_chip_phase,
                                       extra.seed_doppler_hz_est))
    return DP_ERR_INVALID;
  /* The two carrier children decode into copies and commit only when each
     is the loop create() builds: M = 2, an update a period, the unit
     denominator at the design point's gamma, the block lock create()
     sized, and the rule's bn and the build's zeta. Their configuration is
     not this blob's to change (car_gamma, car_blk and bn_carrier are
     create()'s, restored by it): a blob from a receiver built at another
     C/N0 has the same size and would restore a different loop, and one
     with an update a sample would run the control tsamps times too large.
     They are checked BEFORE any child commits, on a peek reader that also
     checks every other child's envelope on its way past, so a carrier the
     receiver did not build, or any child sub-blob with a clobbered header,
     is refused with the receiver as it was. A child whose envelope passes
     and whose own payload check refuses still commits the children ahead
     of it: the composite case, doppler#2104. */
  dp_carrier_nda_state_t car = s->car, held = s->car_held;
  {
    dp_reader_t pk = _r;
    if (!adr_peek_child (&pk, dp_correlator_state_bytes (s->acq),
                         DP_CORRELATOR_STATE_MAGIC, DP_CORRELATOR_STATE_VERSION)
        || !adr_peek_child (&pk, dp_lo_state_bytes (&s->refine_lo),
                            DP_LO_STATE_MAGIC, DP_LO_STATE_VERSION)
        || !adr_peek_child (&pk, dp_dll_state_bytes (s->refine_dll),
                            DP_DLL_STATE_MAGIC, DP_DLL_STATE_VERSION)
        || (s->ca
            && (!adr_peek_child (&pk,
                                 dp_RateConverter_state_bytes (s->refine_rc),
                                 DP_RC_STATE_MAGIC, DP_RC_STATE_VERSION)
                || !adr_peek_child (&pk, dp_carrier_acq_state_bytes (s->ca),
                                    DP_CARRIER_ACQ_STATE_MAGIC,
                                    DP_CARRIER_ACQ_STATE_VERSION))))
      return DP_ERR_INVALID;
    DP_R_CHILD (&pk, dp_carrier_nda, &car);
    DP_R_CHILD (&pk, dp_carrier_nda, &held);
    if (!adr_carrier_is_built (s, &car) || !adr_carrier_is_built (s, &held))
      return DP_ERR_INVALID;
    if (!adr_peek_child (&pk, dp_dll_state_bytes (s->dll), DP_DLL_STATE_MAGIC,
                         DP_DLL_STATE_VERSION)
        || !adr_peek_child (&pk, dp_RateConverter_state_bytes (s->rc),
                            DP_RC_STATE_MAGIC, DP_RC_STATE_VERSION)
        || !adr_peek_child (&pk, dp_mpsk_receiver_state_bytes (s->rx),
                            DP_MPSK_RECEIVER_STATE_MAGIC,
                            DP_MPSK_RECEIVER_STATE_VERSION)
        || (s->srch_rs
            && !adr_peek_child (&pk, dp_resamp_state_bytes (s->srch_rs),
                                DP_RESAMP_STATE_MAGIC, DP_RESAMP_STATE_VERSION)))
      return DP_ERR_INVALID;
  }
  DP_R_CHILD (&_r, dp_correlator, s->acq);
  /* The LO's blob is its phase alone: its frequency is the seed's, checked
     above, and set before the phase it restores. */
  adr_set_refine_lo (s, extra.seed_doppler_hz_est);
  DP_R_CHILD (&_r, dp_lo, &s->refine_lo);
  DP_R_CHILD (&_r, dp_dll, s->refine_dll);
  if (s->ca)
    {
      DP_R_CHILD (&_r, dp_RateConverter, s->refine_rc);
      DP_R_CHILD (&_r, dp_carrier_acq, s->ca);
    }
  /* The carrier pair, already decoded and checked: skipped here. */
  if (!dp_r_reserve (&_r, dp_carrier_nda_state_bytes (&s->car))
      || !dp_r_reserve (&_r, dp_carrier_nda_state_bytes (&s->car_held)))
    return DP_ERR_INVALID;
  s->car      = car;
  s->car_held = held;
  DP_R_CHILD (&_r, dp_dll, s->dll);
  DP_R_CHILD (&_r, dp_RateConverter, s->rc);
  DP_R_CHILD (&_r, dp_mpsk_receiver, s->rx);
  if (s->srch_rs)
    DP_R_CHILD (&_r, dp_resamp, s->srch_rs);
  if (s->srch_hist_cap)
    dp_r_cf32 (&_r, s->srch_hist, s->srch_hist_cap);
  dp_r_cf32 (&_r, s->car_carry_buf, s->tsamps);
  dp_r_cf32 (&_r, s->refine_hist, s->refine_hist_cap);
  if (s->fine_cap)
    dp_r_cf32 (&_r, s->fine_buf, s->fine_cap);
  dp_r_cf32 (&_r, s->hold_buf, s->hold_cap);
  if (s->ref_span)
    dp_r_cf32 (&_r, s->ref_buf, s->ref_span);
  s->ref_len              = (size_t)extra.ref_len;
  s->ref_head             = (size_t)extra.ref_head;
  s->ref_pol              = (int)extra.ref_pol;
  s->ref_known            = (int)extra.ref_known;
  s->settle_run           = (uint32_t)extra.settle_run;
  s->settle_sign          = (int)extra.settle_sign;
  s->settled              = (int)extra.settled;
  s->ref_trans            = adr_ref_trans_of (s);
  s->hold_len             = (size_t)extra.hold_len;
  s->fine_n               = (size_t)extra.fine_n;
  s->refine_hist_len      = (size_t)extra.refine_hist_len;
  s->refine_hist_head     = s->refine_hist_len % s->refine_hist_cap;
  s->state                = extra.state;
  s->seed_chip_phase      = extra.seed_chip_phase;
  s->seed_doppler_hz_est  = extra.seed_doppler_hz_est;
  s->doppler_hz_est       = extra.doppler_hz_est;
  s->cn0_dbhz_est         = extra.cn0_dbhz_est;
  s->refine_samples_fed   = extra.refine_samples_fed;
  s->refine_periods       = extra.refine_periods;
  s->refine_dwell_periods = extra.refine_dwell_periods;
  s->car_carry_len        = (size_t)extra.car_carry_len;
  s->state_samples        = extra.state_samples;
  s->both_down_samples    = extra.both_down_samples;
  s->had_lock             = extra.had_lock;
  s->car_coasting         = extra.car_coasting;
  s->refused_hits         = extra.refused_hits;
  s->refine_min_blocks    = (size_t)extra.refine_min_blocks;
  s->samples_in           = extra.samples_in;
  s->rank                 = (size_t)extra.rank;
  s->n_excl               = (size_t)extra.n_excl;
  memcpy (s->excl, extra.excl, sizeof s->excl);
  s->align_pending = extra.align_pending != 0;
  s->srch_origin   = extra.srch_origin;
  s->srch_n        = extra.srch_n;
  s->srch_hist_len = (size_t)extra.srch_hist_len;
  s->pooled        = extra.pooled != 0;
  s->pick_want     = (size_t)extra.pick_want;
  s->n_picks       = (size_t)extra.n_picks;
  memcpy (s->pick_phase, extra.pick_phase, sizeof s->pick_phase);
  memcpy (s->pick_doppler, extra.pick_doppler, sizeof s->pick_doppler);
  memcpy (s->pick_cn0, extra.pick_cn0, sizeof s->pick_cn0);
  memcpy (s->pick_at, extra.pick_at, sizeof s->pick_at);
  s->excl_at = extra.excl_at;
  s->ho_src  = (int)extra.ho_src;
  /* The strobe probe's maps count from the chain's build, which the blob
     does not carry: silent (NaN) until the next seed rebuilds it. */
  s->pt_valid = 0;
  /* Nor does it carry the epoch count, which starts over here. */
  adr_epoch_restart (s);
  return DP_OK;
}
