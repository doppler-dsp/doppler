/*
 * ber_meter_core.c — the error-rate accumulator: the transmitted reference,
 * the running counters and the marker-based alignment detector. See
 * ber_meter/ber_meter_core.h for the state struct and ber/ber_core.h for the
 * three gates a measurement has to pass.
 */
#include "doppler/ber_meter/ber_meter_core.h"
#include "doppler/ber/ber_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/dp_crc.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/snr/snr_core.h"
#include <limits.h>
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ── the meter ──────────────────────────────────────────────────────────── */

dp_ber_meter_state_t *
dp_ber_meter_create (int m, size_t target_errors, double conf)
{
  dp_ber_meter_state_t *s;
  if (m != 2 && m != 4 && m != 8)
    return NULL;
  if (conf != 0.0 && (conf <= 0.0 || conf >= 1.0))
    return NULL;
  s                = dp_xcalloc (1, sizeof *s);
  s->m             = m;
  s->bps           = dp_mpsk_bps (m);
  s->target_errors = target_errors ? target_errors : DP_BER_TARGET_ERRORS;
  s->conf          = (conf > 0.0) ? conf : DP_BER_CONF;
  return s;
}

void
dp_ber_meter_destroy (dp_ber_meter_state_t *s)
{
  if (!s)
    return;
  free (s->truth);
  free (s);
}

void
dp_ber_meter_reset (dp_ber_meter_state_t *s)
{
  s->errors = s->symbols = s->bit_errors = s->bits = 0;
  s->skipped = s->bursts = s->checked = s->refused = 0;
  s->evm_sum = s->snr_sum = 0.0;
  s->verdict              = DP_BER_VERDICT_UNMEASURED;
}

int
dp_ber_meter_set_truth (dp_ber_meter_state_t *s, const uint8_t *truth,
                        size_t truth_len)
{
  if (!truth || truth_len == 0)
    return DP_ERR_INVALID;
  for (size_t i = 0; i < truth_len; i++)
    if (truth[i] >= (uint8_t)s->m)
      return DP_ERR_INVALID;
  free (s->truth);
  s->truth = dp_xmalloc (truth_len);
  memcpy (s->truth, truth, truth_len);
  s->truth_len         = truth_len;
  const dp_crc_t model = DP_CRC_32_ISO_HDLC;
  s->truth_crc         = dp_crc_bytes (&model, truth, truth_len);
  return DP_OK;
}

/* The stored alignment and the truth it came from: a lag means nothing
   against any other. */
static void
arm (dp_ber_meter_state_t *s, int armed)
{
  s->armed    = armed;
  s->from_len = s->truth_len;
  s->from_crc = s->truth_crc;
}

static int
truth_fits (const dp_ber_meter_state_t *s)
{
  return s->truth && s->from_len == s->truth_len
         && s->from_crc == s->truth_crc;
}

/* The threshold on the normalised statistic R = sqrt(2 * sum_k |C_k|^2 /
 * floor) that the null exceeds with probability `pfa_cell`, for K
 * occurrences of an m-PSK marker and a floor that is the mean |C|^2 of
 * `n_ref` correlations at the other lags.
 *
 * At a lag that is not the alignment, C_k is the marker against unrelated
 * symbols, plus noise. For m >= 3 that product is itself a uniform m-PSK
 * symbol -- circular -- so each |C_k|^2 is exponential: 2 degrees of
 * freedom. For m = 2 marker and symbols are both +/-1 on one axis, so the
 * product is real, turned only by the stream's carrier phase: the null is
 * RANK-ONE, one degree of freedom, with the same mean and a heavier tail
 * (doppler#2496).
 *
 * The floor is not known, it is estimated from correlations with the same
 * law, so R^2 / 2K is a ratio of two chi-square means: F(dK, d n_ref), d the
 * degrees above. Priced as if the floor were known, a BPSK search asked for
 * 1e-6 gave 2.7e-4 at +-16 lags and 2.2e-6 at +-200 (doppler#3568).
 *
 * Noise in quadrature makes the m = 2 null partly circular, on both sides of
 * the ratio, whose tail is lighter: the rank-one law then holds the stated
 * Pfa and is exact where the data term dominates. */
static double
align_threshold (double pfa_cell, int m, size_t k, size_t n_ref)
{
  const size_t d = m == 2 ? 1 : 2, top = (size_t)INT_MAX / d;
  const double f
      = dp_det_threshold_f_dof (pfa_cell, (int)(d * (k < top ? k : top)),
                                (int)(d * (n_ref < top ? n_ref : top)));
  return sqrt (2.0 * (double)k * f);
}

/* 1 when truth index t is covered by a marker occurrence. Marker symbols are
 * KNOWN, so scoring them would flatter the rate with symbols that had no
 * chance of being wrong — and, in the blind case, with the very symbols that
 * fixed the alignment. */
static int
in_marker (size_t t, size_t t0, size_t n_marker, size_t period, size_t occ)
{
  size_t off;
  if (t < t0)
    return 0;
  off = t - t0;
  if (!period)
    return off < n_marker;
  if (off / period >= occ)
    return 0;
  return (off % period) < n_marker;
}

/* What a marker, a search and its Pfa are when the caller leaves them out. */
static void
search_defaults (size_t *n_marker, int *lag_span, double *pfa)
{
  if (!*n_marker)
    *n_marker = DP_BER_SYNC_SYMS;
  if (*lag_span <= 0)
    *lag_span = DP_BER_LAG_SPAN;
  if (*lag_span > (DP_BER_MAX_LAGS - 1) / 2)
    *lag_span = (DP_BER_MAX_LAGS - 1) / 2;
  if (!(*pfa > 0.0) || *pfa >= 1.0)
    *pfa = DP_BER_SYNC_PFA;
}

dp_ber_align_t
dp_ber_align_detect (const float _Complex *rx, size_t rx_len,
                     const uint8_t *truth, size_t truth_len, int m, size_t t0,
                     size_t n_marker, size_t period, int lag_span, double pfa)
{
  dp_ber_align_t a;
  double stat[DP_BER_MAX_LAGS], phre[DP_BER_MAX_LAGS], phim[DP_BER_MAX_LAGS];
  size_t occ[DP_BER_MAX_LAGS];
  long   nl, best = -1;
  double phi0 = dp_mpsk_phi0 (m);
  size_t cap;

  a.lag   = 0;
  a.phase = a.stat = 0.0;
  a.threshold      = INFINITY;
  a.margin_db      = -INFINITY;
  a.runner_db      = 0.0;
  a.occurrences = a.slips = 0;
  a.saturated = a.ok = 0;
  a.refusal          = DP_BER_REFUSAL_TOO_SHORT;

  if (!rx || !truth)
    return a;
  search_defaults (&n_marker, &lag_span, &pfa);
  nl = 2 * (long)lag_span + 1;
  if (n_marker < 8 || t0 + n_marker > truth_len)
    return a;

  /* How many occurrences fit over the whole lag search. Capped so every lag
     combines the SAME number, or the statistic is not comparable across lags.
   */
  cap = 1;
  if (period >= n_marker && period > 0)
    {
      size_t room
          = (rx_len > (size_t)lag_span) ? rx_len - (size_t)lag_span : 0;
      cap = (room > t0 + n_marker) ? 1 + (room - t0 - n_marker) / period : 0;
      if (cap < 1)
        cap = 1;
    }

  for (long li = 0; li < nl; li++)
    {
      long   lag = li - lag_span;
      double acc = 0.0, pr = 0.0, pi = 0.0;
      size_t used = 0;
      for (size_t k = 0; k < cap; k++)
        {
          long   b  = (long)(t0 + k * period) - lag;
          double cr = 0.0, ci = 0.0;
          if (b < 0 || (size_t)b + n_marker > rx_len)
            continue;
          if (t0 + k * period + n_marker > truth_len)
            continue;
          for (size_t j = 0; j < n_marker; j++)
            {
              double th
                  = 2.0 * M_PI * (double)truth[t0 + k * period + j] / (double)m
                    + phi0;
              double re = (double)crealf (rx[(size_t)b + j]);
              double im = (double)cimagf (rx[(size_t)b + j]);
              double ur = cos (th), ui = sin (th);
              cr += re * ur + im * ui;
              ci += im * ur - re * ui;
            }
          acc += cr * cr + ci * ci;
          if (cr * cr + ci * ci > pr * pr + pi * pi)
            {
              pr = cr;
              pi = ci;
            }
          used++;
        }
      stat[li] = used ? acc : -1.0;
      phre[li] = pr;
      phim[li] = pi;
      occ[li]  = used;
      if (used && (best < 0 || stat[li] > stat[best]))
        best = li;
    }
  if (best < 0)
    return a;

  /* CFAR reference: the mean off-peak statistic, with a guard band so the
     correlation's own shoulders do not inflate the floor. */
  {
    const long guard = 3;
    double     sum = 0.0, runner = 0.0;
    size_t     cnt = 0, n_ref = 0;
    for (long li = 0; li < nl; li++)
      {
        if (labs (li - best) <= guard || stat[li] < 0.0)
          continue;
        sum += stat[li] / (double)(occ[li] ? occ[li] : 1);
        n_ref += occ[li];
        if (stat[li] > runner)
          runner = stat[li];
        cnt++;
      }
    if (cnt < 8)
      return a;
    {
      double floor_pk = sum / (double)cnt;
      size_t K        = occ[best] ? occ[best] : 1;
      if (floor_pk <= 0.0)
        {
          a.refusal = DP_BER_REFUSAL_NOT_DETECTED; /* nothing received */
          return a;
        }
      /* Normalize to the unit-variance-per-quadrature convention of the
         detection module: R^2 = sum_k |C_k|^2 / (sigma^2/2), with sigma^2
         the floor just measured. Its null is align_threshold()'s. */
      a.stat = sqrt (2.0 * stat[best] / floor_pk);
      a.threshold
          = align_threshold (dp_det_pfa_cell (pfa, (double)nl), m, K, n_ref);
      a.runner_db
          = (runner > 0.0) ? 10.0 * log10 (stat[best] / runner) : INFINITY;
      a.occurrences = K;
    }
  }

  a.lag       = (int)(best - lag_span);
  a.phase     = atan2 (phim[best], phre[best]);
  a.margin_db = 20.0 * log10 (a.stat / a.threshold);
  a.saturated = (best == 0 || best == nl - 1);

  /* A slip is an occurrence whose phase differs from the peak's by more than
     half a decision sector — the same thing a cycle slip does to the data. */
  {
    double half = M_PI / (double)m;
    for (size_t k = 0; k < a.occurrences; k++)
      {
        long   b  = (long)(t0 + k * period) - a.lag;
        double cr = 0.0, ci = 0.0, d;
        if (b < 0 || (size_t)b + n_marker > rx_len)
          continue;
        for (size_t j = 0; j < n_marker; j++)
          {
            double th
                = 2.0 * M_PI * (double)truth[t0 + k * period + j] / m + phi0;
            double re = (double)crealf (rx[(size_t)b + j]);
            double im = (double)cimagf (rx[(size_t)b + j]);
            cr += re * cos (th) + im * sin (th);
            ci += im * cos (th) - re * sin (th);
          }
        d = atan2 (ci, cr) - a.phase;
        while (d > M_PI)
          d -= 2.0 * M_PI;
        while (d < -M_PI)
          d += 2.0 * M_PI;
        if (fabs (d) > half)
          a.slips++;
      }
  }

  /* Detection first: where a peak that did not stand out lies says nothing. */
  a.refusal = !(a.stat >= a.threshold) ? DP_BER_REFUSAL_NOT_DETECTED
              : a.saturated            ? DP_BER_REFUSAL_AT_EDGE
              : !(a.runner_db >= 3.0)  ? DP_BER_REFUSAL_AMBIGUOUS
                                       : DP_BER_REFUSAL_NONE;
  a.ok      = a.refusal == DP_BER_REFUSAL_NONE;
  return a;
}

const char *
dp_ber_align_why (int refusal)
{
  switch (refusal)
    {
    case DP_BER_REFUSAL_NONE:
      return "aligned";
    case DP_BER_REFUSAL_TOO_SHORT:
      return "too little to judge a peak by: a longer record or marker, or "
             "a wider lag search";
    case DP_BER_REFUSAL_NOT_DETECTED:
      return "no marker detection: raise the marker length or Es/N0";
    case DP_BER_REFUSAL_AT_EDGE:
      return "peak on the edge of the lag search";
    case DP_BER_REFUSAL_AMBIGUOUS:
      return "ambiguous peak: a runner-up lag is within 3 dB";
    case DP_BER_REFUSAL_NO_MARKER:
      return "no stretch of the truth can fix an alignment at this noise";
    default:
      return "no alignment tried";
    }
}

/* The placement's guard, derived.
   A clean replay that aligns at lag 0 is not enough (doppler#3131: a
   marker the old guard accepted refused a link with 256 of 256 decisions
   right, 0.63 dB short). The detector's CFAR floor is the mean off-peak
   correlation power over the lags it searches, `[-span, span]`, and those
   are offsets from the TRUE lag, which the placement does not know: with
   the link at lag L, the floor averages the truth's own correlation
   `|R(d)|^2` over `d` in `[-span - L, span - L]` (less the detector's
   +-3 guard), and a stretch next to a constant run lifts it by a
   different amount for every L. So the guard computes `R(d)` once over
   `d` in `[-2 span, 2 span]` (the truth against itself: a property of
   the truth, not a second detector) and takes the WORST L in the span:

       floor_L  = mean |R(d)|^2 over that window   + n s2
       a_lo     = n - Q^-1(pfa) sqrt (n s2 / 2)
       stat_L   = sqrt (2 a_lo^2 / floor_L)        >= the threshold

   with `n s2` the received noise each lag's power gains, and the peak
   taken at its low quantile `a_lo`: amplitude `n` (unit symbols against
   themselves) less `Q^-1(pfa)` noise sigmas, `sqrt (n s2 / 2)` a
   quadrature, so a correct marker is missed no more often than a wrong
   one is taken. A true lag whose window holds fewer than the detector's
   8 usable lags (the end of a record) is skipped: the detector itself
   refuses there, whatever the stretch. The noise is measured, not
   stated: the blind M2M4 estimate (dp_snr_m2m4_db()) of rx
   over the symbols the marker can land on, `[t - span, t + n + span)`,
   gives the output noise relative to the symbol power,
   `s2 = 10^(-snr/10)`, which needs neither phase nor lag and includes the
   receiver's implementation loss a channel Es/N0 would leave out. The
   runner-up is the detector's other gate: at each true lag, the largest
   off-peak `|R(d)|` in its window plus the largest of the lags' noise
   terms, `sqrt (n s2 ln L)` over L lags, must stay 3 dB under `a_lo`.
   Every term is the truth's or the window's; nothing is fitted. The
   threshold is the detector's own, read from the clean replay's call. */

/* dp_ber_marker_place()'s guard for one candidate start @p t: whether the
   sync, on symbols carrying the marker at ANY true lag in +-span and with
   the window's measured noise, clears its threshold and its 3 dB runner
   gate. The geometry is the detector's (dp_ber_align_detect()): search
   lag l reads rx[t - l], which carries truth[t - l + L] for true lag L,
   so the truth's offset from the marker is d = L - l, and a lag is used
   only where both records hold it. r2 is scratch for 4 span + 1 powers.
   The derivation is above. */
static int
marker_holds (const uint8_t *truth, size_t n_truth, const float _Complex *rx,
              size_t n_rx, int m, size_t t, size_t n, size_t span, double pfa,
              double threshold, double *r2)
{
  const long   s2s = 2 * (long)span;
  const double nn  = (double)n;
  /* The truth against itself at offset d, |sum_j e^{j(th[t+j+d]-th[t+j])}|^2;
     -1 where the shifted marker leaves the truth. */
  for (long d = -s2s; d <= s2s; d++)
    {
      if ((long)t + d < 0 || (size_t)((long)t + d) + n > n_truth)
        {
          r2[d + s2s] = -1.0;
          continue;
        }
      double cr = 0.0, ci = 0.0;
      for (size_t j = 0; j < n; j++)
        {
          const double dth = 2.0 * M_PI
                             * ((double)truth[(size_t)((long)t + d) + j]
                                - (double)truth[t + j])
                             / (double)m;
          cr += cos (dth);
          ci += sin (dth);
        }
      r2[d + s2s] = cr * cr + ci * ci;
    }
  /* The output noise over the symbols the marker can land on, relative to
     the symbol power. */
  const size_t n_rec = rx ? n_rx : n_truth;
  double       s2    = 0.0;
  if (rx)
    {
      const size_t lo = t > span ? t - span : 0;
      size_t       hi = t + n + span;
      hi              = hi < n_rx ? hi : n_rx;
      if (hi < lo + 20)
        return 0; /* too few symbols to read a noise from */
      s2 = pow (10.0, -dp_snr_m2m4_db (rx + lo, hi - lo) / 10.0);
    }
  /* The peak, at its low quantile: amplitude n, less k noise sigmas
     (sqrt (n s2 / 2) a quadrature), k at the sync's own Pfa -- a correct
     marker missed no more often than a wrong one is taken. */
  const double a_lo = nn - dp_det_q_inv (pfa) * sqrt (nn * s2 / 2.0);
  if (!(a_lo > 0.0))
    return 0;
  const double pk  = a_lo * a_lo;
  const double wn  = sqrt (nn * s2 * log (2.0 * (double)span + 1.0));
  int          any = 0;
  for (long L = -(long)span; L <= (long)span; L++)
    {
      double sum = 0.0, rmax = 0.0;
      size_t cnt = 0;
      for (long l = -(long)span; l <= (long)span; l++)
        {
          const long b = (long)t - l, d = L - l;
          if (labs (l - L) <= 3 || b < 0 || (size_t)b + n > n_rec
              || r2[d + s2s] < 0.0)
            continue;
          sum += r2[d + s2s];
          rmax = r2[d + s2s] > rmax ? r2[d + s2s] : rmax;
          cnt++;
        }
      /* A lag whose window the records cannot fill is one the detector
         refuses at any stretch (cnt < 8, as dp_ber_align_detect()). */
      if (cnt < 8)
        continue;
      any             = 1;
      const double fl = sum / (double)cnt + nn * s2;
      const double rn = sqrt (rmax) + wn;
      if (sqrt (2.0 * pk / fl) < threshold
          || (rn > 0.0 && 10.0 * log10 (pk / (rn * rn)) < 3.0))
        return 0;
    }
  return any;
}

size_t
dp_ber_marker_place (const uint8_t *truth, size_t n_truth,
                     const float _Complex *rx, size_t n_rx, int m, size_t t,
                     size_t n_marker, int lag_span, double pfa, int dir)
{
  search_defaults (&n_marker, &lag_span, &pfa);
  const size_t    n     = n_marker;
  const size_t    span  = (size_t)lag_span;
  const size_t    step  = n / 2 ? n / 2 : 1;
  const size_t    room  = n + 2 * span;
  const size_t    cells = 4 * span + 1;
  float _Complex *rep   = dp_xmallocn (room, sizeof *rep);
  double         *r2    = dp_xmallocn (cells, sizeof *r2);
  size_t          out   = SIZE_MAX;
  for (;;)
    {
      if (t + n > n_truth)
        {
          /* Past the end: only a step back can bring the marker inside. */
          if (dir >= 0 || n > n_truth)
            break;
          t = n_truth - n;
          continue;
        }
      /* The replay is the truth that exists around the marker, up to a
         span either side: the detector needs no more than the record
         holds, and neither does this. */
      const size_t a = t > span ? t - span : 0;
      const size_t b = t + n + span < n_truth ? t + n + span : n_truth;
      const size_t w = b - a;
      for (size_t i = 0; i < w; i++)
        rep[i] = cexpf (
            I * (float)(2.0 * M_PI * truth[a + i] / m + dp_mpsk_phi0 (m)));
      dp_ber_align_t al = dp_ber_align_detect (rep, w, truth + a, w, m, t - a,
                                               n, 0, lag_span, pfa);
      if (al.ok && al.lag == 0
          && marker_holds (truth, n_truth, rx, n_rx, m, t, n, span, pfa,
                           al.threshold, r2))
        {
          out = t;
          break;
        }
      if (dir < 0)
        {
          if (t < step)
            break;
          t -= step;
        }
      else
        t += step;
    }
  free (rep);
  free (r2);
  return out;
}

/* The meter's last alignment becomes a refusal: nothing to score. */
static void
refuse (dp_ber_meter_state_t *s, int why)
{
  s->last         = (dp_ber_align_t){ 0 };
  s->last.refusal = why;
  s->armed        = 0;
}

int64_t
dp_ber_meter_marker_place (const dp_ber_meter_state_t *s,
                           const float _Complex *rx, size_t rx_len, size_t t0,
                           size_t n_marker, int lag_span, double pfa)
{
  if (!s->truth)
    return -1;
  const size_t at
      = dp_ber_marker_place (s->truth, s->truth_len, rx_len ? rx : NULL,
                             rx_len, s->m, t0, n_marker, lag_span, pfa, 1);
  return at == SIZE_MAX ? -1 : (int64_t)at;
}

dp_ber_align_t
dp_ber_meter_detect (const dp_ber_meter_state_t *s, const float _Complex *rx,
                     size_t rx_len, size_t t0, size_t n_marker, size_t period,
                     int lag_span, double pfa)
{
  return dp_ber_align_detect (rx, rx_len, s->truth, s->truth_len, s->m, t0,
                              n_marker, period, lag_span, pfa);
}

int
dp_ber_meter_align (dp_ber_meter_state_t *s, const float _Complex *rx,
                    size_t rx_len, size_t t0, size_t n_marker, size_t period,
                    int lag_span, double pfa)
{
  if (!s->truth)
    {
      refuse (s, DP_BER_REFUSAL_WRONG_TRUTH);
      return 0;
    }
  s->last = dp_ber_meter_detect (s, rx, rx_len, t0, n_marker, period, lag_span,
                                 pfa);
  s->mk_t0     = t0;
  s->mk_n      = n_marker ? n_marker : DP_BER_SYNC_SYMS;
  s->mk_period = period;
  arm (s, s->last.ok); /* a failed detection leaves nothing to score */
  return s->last.ok;
}

size_t
dp_ber_meter_score (dp_ber_meter_state_t *s, const float _Complex *rx,
                    size_t rx_len, size_t lo, size_t hi)
{
  double phi0     = dp_mpsk_phi0 (s->m);
  double step     = 2.0 * M_PI / (double)s->m;
  double rot      = s->last.phase + phi0;
  int    lag      = s->last.lag;
  size_t occ      = s->last.occurrences;
  size_t t0       = s->mk_t0;
  size_t n_marker = s->mk_n;
  size_t period   = s->mk_period;
  size_t scored   = 0;

  /* No usable alignment: scoring at the zeroed lag/phase would count a
     misaligned burst's symbols as errors (#2651), and so would a lag
     against another truth. Refused, counters kept. */
  if (!rx || !s->armed || !truth_fits (s))
    return 0;
  if (hi > rx_len)
    hi = rx_len;
  if (!n_marker)
    n_marker = DP_BER_SYNC_SYMS;
  for (size_t i = lo; i < hi; i++)
    {
      long     t = (long)i + (long)lag;
      double   th, dec;
      unsigned gd, gt, x;
      int      d;
      if (t < 0 || (size_t)t >= s->truth_len
          || in_marker ((size_t)t, t0, n_marker, period, occ))
        {
          s->skipped++;
          continue;
        }
      th  = atan2 ((double)cimagf (rx[i]), (double)crealf (rx[i])) - rot;
      dec = th / step;
      d   = (int)(((lround (dec) % s->m) + s->m) % s->m);
      s->symbols++;
      scored++;
      if (d != (int)s->truth[(size_t)t])
        s->errors++;
      /* Bit errors on the Gray labels — the mapping the receivers' own
         steps_bits() emits, so the two are directly comparable. */
      gd = dp_mpsk_gray_encode ((unsigned)d);
      gt = dp_mpsk_gray_encode ((unsigned)s->truth[(size_t)t]);
      x  = gd ^ gt;
      for (int q = 0; q < s->bps; q++)
        s->bit_errors += (x >> q) & 1u;
      s->bits += (size_t)s->bps;
    }
  if (scored)
    {
      /* The cross-checks see the window the rate saw: the part of [lo, hi)
         the truth covers. A receiver that runs on after the signal ends
         puts out noise there, which is no fault of its own. Something was
         scored, so that part is not empty. */
      const long first = -(long)lag;
      const long end   = (long)s->truth_len - (long)lag;
      if (first > 0 && (size_t)first > lo)
        lo = (size_t)first;
      if ((size_t)end < hi)
        hi = (size_t)end;
      s->bursts++;
      s->win_lo = lo;
      s->win_hi = hi;
      if (hi - lo >= 20)
        {
          s->evm_sum += dp_ber_evm_db (rx, hi, lo, hi, s->m);
          s->snr_sum += dp_snr_m2m4_db (rx + lo, hi - lo);
          s->checked++;
        }
    }
  return scored;
}

const char *
dp_ber_verdict_why (int verdict)
{
  switch (verdict)
    {
    case DP_BER_VERDICT_OK:
      return "ok";
    case DP_BER_VERDICT_REFUSED:
      return "a burst was refused: its symbols are in no rate";
    case DP_BER_VERDICT_NO_SYMBOLS:
      return "no symbols scored";
    case DP_BER_VERDICT_EVM_TOO_GOOD:
      return "EVM beats an ideal stream at the stated Es/N0";
    case DP_BER_VERDICT_BEATS_THEORY:
      return "fewer errors than the coherent bound allows at the stated "
             "Es/N0";
    case DP_BER_VERDICT_SNR_OFF:
      return "blind M2M4 Es/N0 disagrees with the stated one";
    case DP_BER_VERDICT_SCATTERED:
      return "EVM is worse than the noise explains: no steady constellation";
    case DP_BER_VERDICT_FEW_ERRORS:
      return "error target not reached: the interval is wider than asked for";
    default:
      return "nothing measured";
    }
}

/* Every comparison with a NaN is false, so what was not stated, or could not
   be read, refuses nothing. */
static int
verdict_of (const dp_ber_meter_state_t *s, const dp_ber_meter_report_t *r)
{
  if (r->refused)
    return DP_BER_VERDICT_REFUSED;
  if (!r->symbols)
    return DP_BER_VERDICT_NO_SYMBOLS;
  if (r->evm_db < dp_ber_evm_ideal_db (r->esn0_db) - DP_BER_EVM_AGREE_DB)
    return DP_BER_VERDICT_EVM_TOO_GOOD;
  /* Its own rate and not the interval's, which lies wholly under the truth
     once in 200 good reports. One error more than was counted: the upper limit
     for a count at a given length, which a burst is until the error target is
     reached. It holds with no errors too. */
  if (dp_ber_confidence (r->errors + 1, r->symbols,
                         1.0 - 2.0 * DP_BER_SYNC_PFA)
          .hi
      < r->theory_ser)
    return DP_BER_VERDICT_BEATS_THEORY;
  if (fabs (r->snr_db - r->esn0_db) > DP_BER_M2M4_AGREE_DB)
    return DP_BER_VERDICT_SNR_OFF;
  /* Judged as at 30 dB from there up: what is left of the EVM is then 0.04
     rad of phase, a tenth of the way to an 8PSK decision boundary, and an
     ideal reading that goes to -inf would refuse a noiseless stream. */
  if (r->evm_db
      > dp_ber_evm_ideal_db (fmin (r->snr_db, 30.0)) + DP_BER_EVM_AGREE_DB)
    return DP_BER_VERDICT_SCATTERED;
  return dp_ber_meter_get_enough (s) ? DP_BER_VERDICT_OK
                                     : DP_BER_VERDICT_FEW_ERRORS;
}

dp_ber_meter_report_t
dp_ber_meter_report (dp_ber_meter_state_t *s, double esn0_db)
{
  const dp_rate_interval_t se   = dp_ber_meter_ser (s);
  const dp_rate_interval_t be   = dp_ber_meter_ber (s);
  const dp_ber_loss_t      loss = dp_ber_meter_loss (s, esn0_db);
  const double             esn0 = pow (10.0, esn0_db / 10.0);
  const double             n    = (double)s->checked;
  dp_ber_meter_report_t    r;

  r.ser        = se.p_hat;
  r.ser_lo     = se.lo;
  r.ser_hi     = se.hi;
  r.ber        = be.p_hat;
  r.ber_lo     = be.lo;
  r.ber_hi     = be.hi;
  r.errors     = s->errors;
  r.symbols    = s->symbols;
  r.bit_errors = s->bit_errors;
  r.bits       = s->bits;
  r.evm_db     = s->checked ? s->evm_sum / n : NAN;
  r.snr_db     = s->checked ? s->snr_sum / n : NAN;
  r.esn0_db    = esn0_db;
  r.theory_ser = isnan (esn0_db) ? NAN : dp_ber_theory_ser (s->m, esn0);
  r.theory_ber = isnan (esn0_db) ? NAN : dp_ber_theory_ber (s->m, esn0);
  r.loss_db    = loss.loss_db;
  r.loss_lo    = loss.lo;
  r.loss_hi    = loss.hi;
  r.start      = s->start;
  r.lo         = s->win_lo;
  r.hi         = s->win_hi;
  r.least      = s->least;
  r.measured   = s->bursts;
  r.refused    = s->refused;
  r.verdict = s->verdict = verdict_of (s, &r);
  r.ok                   = r.verdict == DP_BER_VERDICT_OK;
  return r;
}

dp_ber_meter_report_t
dp_ber_meter_measure (dp_ber_meter_state_t *s, const float _Complex *rx,
                      size_t rx_len, double esn0_db, size_t start,
                      size_t n_marker, int lag_span, double pfa)
{
  search_defaults (&n_marker, &lag_span, &pfa);
  /* A full lag span past the start, so the marker is inside the part to be
     scored whatever the lag, still unknown, turns out to be. */
  const size_t t0 = start + (size_t)lag_span;
  s->start        = start;
  s->least        = t0 + n_marker + 1;
  s->win_lo = s->win_hi = 0;
  if (!s->truth)
    refuse (s, DP_BER_REFUSAL_WRONG_TRUTH);
  else if (rx_len < s->least || s->truth_len < s->least)
    refuse (s, DP_BER_REFUSAL_TOO_SHORT);
  else
    {
      const size_t at
          = dp_ber_marker_place (s->truth, s->truth_len, rx, rx_len, s->m, t0,
                                 n_marker, lag_span, pfa, 1);
      if (at == SIZE_MAX)
        refuse (s, DP_BER_REFUSAL_NO_MARKER);
      else if (dp_ber_meter_align (s, rx, rx_len, at, n_marker, 0, lag_span,
                                   pfa))
        {
          /* Past the marker, which is known and so is not scored. */
          const long end = (long)(at + n_marker) - s->last.lag;
          size_t     lo  = end > (long)start ? (size_t)end : start;
          if (!dp_ber_meter_score (s, rx, rx_len, lo, rx_len))
            refuse (s, DP_BER_REFUSAL_TOO_SHORT);
        }
    }
  s->refused += !s->armed;
  return dp_ber_meter_report (s, esn0_db);
}

void
dp_ber_meter_set_align (dp_ber_meter_state_t *s, dp_ber_align_t align,
                        size_t t0, size_t n_marker, size_t period)
{
  s->last      = align;
  s->mk_t0     = t0;
  s->mk_n      = n_marker ? n_marker : DP_BER_SYNC_SYMS;
  s->mk_period = period;
  arm (s, 1);
}

int
dp_ber_meter_get_enough (const dp_ber_meter_state_t *s)
{
  return s->errors >= s->target_errors;
}

dp_rate_interval_t
dp_ber_meter_interval (const dp_ber_meter_state_t *s, size_t errors,
                       size_t symbols)
{
  return dp_ber_confidence (errors, symbols, s->conf);
}

dp_rate_interval_t
dp_ber_meter_ser (const dp_ber_meter_state_t *s)
{
  return dp_ber_confidence (s->errors, s->symbols, s->conf);
}

dp_rate_interval_t
dp_ber_meter_ber (const dp_ber_meter_state_t *s)
{
  return dp_ber_confidence (s->bit_errors, s->bits, s->conf);
}

size_t
dp_ber_meter_get_errors (const dp_ber_meter_state_t *s)
{
  return s->errors;
}
size_t
dp_ber_meter_get_symbols (const dp_ber_meter_state_t *s)
{
  return s->symbols;
}
size_t
dp_ber_meter_get_bit_errors (const dp_ber_meter_state_t *s)
{
  return s->bit_errors;
}
size_t
dp_ber_meter_get_bits (const dp_ber_meter_state_t *s)
{
  return s->bits;
}
size_t
dp_ber_meter_get_skipped (const dp_ber_meter_state_t *s)
{
  return s->skipped;
}
int
dp_ber_meter_get_m (const dp_ber_meter_state_t *s)
{
  return s->m;
}
size_t
dp_ber_meter_get_target_errors (const dp_ber_meter_state_t *s)
{
  return s->target_errors;
}
double
dp_ber_meter_get_conf (const dp_ber_meter_state_t *s)
{
  return s->conf;
}

/* ── state serialization ────────────────────────────────────────────────── */
/* The blob carries the RUNNING counters only. `m`/`target_errors`/`conf` are
 * configuration, restored by create(); the truth sequence is likewise
 * configuration, reinstalled by set_truth(). That keeps a blob small and
 * independent of however many symbols the reference happens to be. */

/* Every scalar field but the configuration, in one order for both ways. */
#define BLOB_FIELDS 32u

size_t
dp_ber_meter_state_bytes (const dp_ber_meter_state_t *s)
{
  (void)s;
  return sizeof (dp_state_hdr_t) + BLOB_FIELDS * sizeof (uint64_t);
}

void
dp_ber_meter_get_state (const dp_ber_meter_state_t *s, void *blob)
{
  const dp_ber_align_t *a = &s->last;
  dp_writer_t w = dp_writer_init (blob, dp_ber_meter_state_bytes (s));
  dp_w_hdr (&w, DP_BER_METER_STATE_MAGIC, DP_BER_METER_STATE_VERSION,
            dp_ber_meter_state_bytes (s));
  dp_w_u64 (&w, (uint64_t)s->errors);
  dp_w_u64 (&w, (uint64_t)s->symbols);
  dp_w_u64 (&w, (uint64_t)s->bit_errors);
  dp_w_u64 (&w, (uint64_t)s->bits);
  dp_w_u64 (&w, (uint64_t)s->skipped);
  dp_w_u64 (&w, (uint64_t)s->bursts);
  dp_w_u64 (&w, (uint64_t)s->checked);
  dp_w_u64 (&w, (uint64_t)s->refused);
  dp_w_f64 (&w, s->evm_sum);
  dp_w_f64 (&w, s->snr_sum);
  /* the alignment score() uses, and the marker it came from */
  dp_w_u64 (&w, (uint64_t)(int64_t)a->lag);
  dp_w_f64 (&w, a->phase);
  dp_w_f64 (&w, a->stat);
  dp_w_f64 (&w, a->threshold);
  dp_w_f64 (&w, a->margin_db);
  dp_w_f64 (&w, a->runner_db);
  dp_w_u64 (&w, (uint64_t)a->occurrences);
  dp_w_u64 (&w, (uint64_t)a->slips);
  dp_w_u64 (&w, (uint64_t)a->saturated);
  dp_w_u64 (&w, (uint64_t)a->ok);
  dp_w_u64 (&w, (uint64_t)a->refusal);
  dp_w_u64 (&w, (uint64_t)s->mk_t0);
  dp_w_u64 (&w, (uint64_t)s->mk_n);
  dp_w_u64 (&w, (uint64_t)s->mk_period);
  dp_w_u64 (&w, (uint64_t)s->armed);
  dp_w_u64 (&w, (uint64_t)s->from_len);
  dp_w_u64 (&w, s->from_crc);
  /* the last measure(), for its report */
  dp_w_u64 (&w, (uint64_t)s->start);
  dp_w_u64 (&w, (uint64_t)s->win_lo);
  dp_w_u64 (&w, (uint64_t)s->win_hi);
  dp_w_u64 (&w, (uint64_t)s->least);
  dp_w_u64 (&w, (uint64_t)s->verdict);
}

int
dp_ber_meter_set_state (dp_ber_meter_state_t *s, const void *blob)
{
  dp_reader_t r;
  int         rc = dp_state_validate (blob, dp_ber_meter_state_bytes (s),
                                      DP_BER_METER_STATE_MAGIC,
                                      DP_BER_METER_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  /* Decoded beside the meter and checked whole: a refused blob changes
     nothing. The copy keeps the configuration and the truth. */
  dp_ber_meter_state_t t = *s;
  dp_ber_align_t      *a = &t.last;
  r                      = dp_reader_init (blob, dp_ber_meter_state_bytes (s));
  r.off                  = sizeof (dp_state_hdr_t); /* past the envelope */
  t.errors               = (size_t)dp_r_u64 (&r);
  t.symbols              = (size_t)dp_r_u64 (&r);
  t.bit_errors           = (size_t)dp_r_u64 (&r);
  t.bits                 = (size_t)dp_r_u64 (&r);
  t.skipped              = (size_t)dp_r_u64 (&r);
  t.bursts               = (size_t)dp_r_u64 (&r);
  t.checked              = (size_t)dp_r_u64 (&r);
  t.refused              = (size_t)dp_r_u64 (&r);
  t.evm_sum              = dp_r_f64 (&r);
  t.snr_sum              = dp_r_f64 (&r);
  a->lag                 = (int)(int64_t)dp_r_u64 (&r);
  a->phase               = dp_r_f64 (&r);
  a->stat                = dp_r_f64 (&r);
  a->threshold           = dp_r_f64 (&r);
  a->margin_db           = dp_r_f64 (&r);
  a->runner_db           = dp_r_f64 (&r);
  a->occurrences         = (size_t)dp_r_u64 (&r);
  a->slips               = (size_t)dp_r_u64 (&r);
  a->saturated           = (int)dp_r_u64 (&r);
  a->ok                  = (int)dp_r_u64 (&r);
  const uint64_t refusal = dp_r_u64 (&r);
  t.mk_t0                = (size_t)dp_r_u64 (&r);
  t.mk_n                 = (size_t)dp_r_u64 (&r);
  t.mk_period            = (size_t)dp_r_u64 (&r);
  t.armed                = (int)dp_r_u64 (&r);
  t.from_len             = (size_t)dp_r_u64 (&r);
  t.from_crc             = dp_r_u64 (&r);
  t.start                = (size_t)dp_r_u64 (&r);
  t.win_lo               = (size_t)dp_r_u64 (&r);
  t.win_hi               = (size_t)dp_r_u64 (&r);
  t.least                = (size_t)dp_r_u64 (&r);
  const uint64_t verdict = dp_r_u64 (&r);
  if (refusal > DP_BER_REFUSAL_WRONG_TRUTH
      || verdict > DP_BER_VERDICT_FEW_ERRORS)
    return DP_ERR_INVALID;
  /* Counts no scoring can leave, and an alignment score() could not use. The
     bits are the symbols' at this order, so a blob of another one is refused
     here too; the division keeps the product from wrapping. */
  if (t.errors > t.symbols || t.bit_errors > t.bits
      || t.bits % (size_t)t.bps != 0 || t.bits / (size_t)t.bps != t.symbols
      || (t.armed && !isfinite (a->phase)))
    return DP_ERR_INVALID;
  a->refusal = (int)refusal;
  t.verdict  = (int)verdict;
  *s         = t;
  return DP_OK;
}

int
dp_ber_meter_get_lag (const dp_ber_meter_state_t *s)
{
  return s->last.lag;
}
double
dp_ber_meter_get_phase (const dp_ber_meter_state_t *s)
{
  return s->last.phase;
}
double
dp_ber_meter_get_align_stat (const dp_ber_meter_state_t *s)
{
  return s->last.stat;
}
double
dp_ber_meter_get_align_margin_db (const dp_ber_meter_state_t *s)
{
  return s->last.margin_db;
}
double
dp_ber_meter_get_align_runner_db (const dp_ber_meter_state_t *s)
{
  return s->last.runner_db;
}
size_t
dp_ber_meter_get_align_occurrences (const dp_ber_meter_state_t *s)
{
  return s->last.occurrences;
}
size_t
dp_ber_meter_get_align_slips (const dp_ber_meter_state_t *s)
{
  return s->last.slips;
}
int
dp_ber_meter_get_align_saturated (const dp_ber_meter_state_t *s)
{
  return s->last.saturated;
}
int
dp_ber_meter_get_align_ok (const dp_ber_meter_state_t *s)
{
  return s->last.ok && truth_fits (s);
}
int
dp_ber_meter_get_align_refusal (const dp_ber_meter_state_t *s)
{
  return s->armed && !truth_fits (s) ? DP_BER_REFUSAL_WRONG_TRUTH
                                     : s->last.refusal;
}

dp_ber_loss_t
dp_ber_meter_loss (const dp_ber_meter_state_t *s, double esn0_db)
{
  const dp_rate_interval_t r = dp_ber_meter_ser (s);
  dp_ber_loss_t            o;
  o.loss_db = dp_ber_loss_db (s->m, esn0_db, r.p_hat);
  o.lo      = dp_ber_loss_db (s->m, esn0_db, r.lo);
  o.hi      = dp_ber_loss_db (s->m, esn0_db, r.hi);
  return o;
}
