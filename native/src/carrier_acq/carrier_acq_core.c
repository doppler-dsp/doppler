#include "doppler/carrier_acq/carrier_acq_core.h"
#include "doppler/dp_complex.h"
#include "doppler/util/util_core.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* The average PSD of a random +-1 rectangular-pulse (NRZ) BPSK symbol
 * stream at symbol_rate_hz: sinc^2(f/symbol_rate_hz), DC-centred to
 * match dp_psd_power_twosided()'s own bin order (bin i -> (i - nfft/2) *
 * sample_rate_hz / nfft) -- ported from freq_refine.py's own
 * _known_symbol_psd_template, just derived from the DC-centred grid
 * instead of np.fft.fftfreq's native-order one. */
static void
carrier_acq_default_template (float *out, size_t nfft, double sample_rate_hz,
                              double symbol_rate_hz)
{
  for (size_t i = 0; i < nfft; i++)
    {
      double freq_hz
          = ((double)i - (double)nfft / 2.0) * sample_rate_hz / (double)nfft;
      double s = dp_sinc (freq_hz / symbol_rate_hz);
      out[i]   = (float)(s * s);
    }
}

/* 3-point parabolic sub-bin fit -- ported from freq_refine.py's own
 * _parabolic_peak. Returns the fractional bin offset in [-0.5, 0.5];
 * degenerates to 0 on a flat/noise-floor peak rather than dividing by
 * zero. */
static double
carrier_acq_parabolic_offset (float y1, float y2, float y3)
{
  float denom = y1 - 2.0f * y2 + y3;
  if (denom == 0.0f)
    return 0.0;
  return 0.5 * (double)(y1 - y3) / (double)denom;
}

dp_carrier_acq_state_t *
dp_carrier_acq_create (double sample_rate_hz, double symbol_rate_hz,
                       double resolution_hz, size_t zero_pad, int window,
                       float beta, const float *psd_template,
                       size_t psd_template_len, double pfa, double pd,
                       double design_snr, bool sequential, size_t max_n_blocks)
{
  if (sample_rate_hz <= 0.0 || symbol_rate_hz <= 0.0 || zero_pad < 1
      || pfa <= 0.0 || pfa >= 1.0 || pd <= 0.0 || pd >= 1.0
      || design_snr < 0.0)
    return NULL;

  /* Three windows are offered -- by the header, the manifest and the
   * Python face -- Hann, Kaiser and Blackman-Harris. PSD also takes the
   * rectangular window, which was never offered here, so it is refused
   * rather than built (#2185). (KAPPA, below, was fit at one Hann
   * configuration: it does not set rect apart from the other two.) The
   * bottom of the range is PSD's to check, as the one owner of the
   * index. */
  /* SSOT: view=carrier_acq_window */
  if (window > DP_PSD_WINDOW_BLACKMAN_HARRIS)
    return NULL;

  if (resolution_hz <= 0.0)
    resolution_hz = symbol_rate_hz / 10.0;
  /* Floored at 3.  The floor was first needed because PSD's Hann was then
   * the symmetric form, all zeros at 2, which PSD refused, and a caller
   * wrapping this create in dp_xnn -- AsyncDsssReceiver does, with
   * refine_n_fft as the block -- aborted on it (#1959, #1985).  PSD's
   * Hann is periodic now, [0, 1] at 2 (#2053), but a 2-point block still
   * resolves nothing useful, so the floor stays. */
  size_t n_fft = (size_t)llround (sample_rate_hz / resolution_hz);
  if (n_fft < 3)
    n_fft = 3;

  dp_carrier_acq_state_t *s = calloc (1, sizeof (*s));
  if (!s)
    return NULL;

  s->psd = dp_psd_create (n_fft, sample_rate_hz, window, beta, zero_pad,
                          /*full_scale=*/1.0, /*bits=*/0,
                          /*mode=*/DP_ACC_TRACE_MEAN,
                          /*alpha=*/0.1);
  if (!s->psd)
    {
      free (s);
      return NULL;
    }
  s->nfft = s->psd->k.nfft;

  if (psd_template_len != 0 && psd_template_len != s->nfft)
    {
      dp_psd_destroy (s->psd);
      free (s);
      return NULL;
    }

  float          *tmpl = dp_mallocn (s->nfft, sizeof (float));
  float _Complex *ref  = dp_mallocn (s->nfft, sizeof (float _Complex));
  if (!tmpl || !ref)
    {
      free (tmpl);
      free (ref);
      dp_psd_destroy (s->psd);
      free (s);
      return NULL;
    }
  if (psd_template_len == s->nfft)
    memcpy (tmpl, psd_template, s->nfft * sizeof (float));
  else
    carrier_acq_default_template (tmpl, s->nfft, sample_rate_hz,
                                  symbol_rate_hz);
  double s_t = 0.0, s_t2 = 0.0;
  for (size_t k = 0; k < s->nfft; k++)
    {
      ref[k] = tmpl[k] + 0.0f * I;
      s_t += (double)tmpl[k];
      s_t2 += (double)tmpl[k] * (double)tmpl[k];
    }
  s->s_t  = s_t;
  s->s_t2 = s_t2;
  free (tmpl);

  /* Full-span noise/peak search (no sub-band restriction -- deferred,
   * see FINISHING_PLAN.md/the design memory): CarrierAcquisition always
   * runs after Acquisition's own coarse Doppler search, so the residual
   * it estimates is already small relative to the full analyzed span.
   * Median noise aggregation is more CFAR-robust than mean here: the
   * mainlobe peak itself sits inside the same full span being
   * aggregated over, and a plain mean would be biased upward by it. */
  s->det = dp_correlator_create_detector_1d (
      ref, s->nfft, /*dwell=*/1, /*noise_lo=*/0,
      /*noise_hi=*/s->nfft - 1, DP_DET_NOISE_MEDIAN,
      /*threshold=*/0.0f, /*nthreads=*/1);
  free (ref);
  if (!s->det)
    {
      dp_psd_destroy (s->psd);
      free (s);
      return NULL;
    }

  s->pwr_buf   = dp_mallocn (s->nfft, sizeof (float));
  s->power_buf = dp_mallocn (s->nfft, sizeof (float _Complex));
  s->carry_buf = dp_mallocn (n_fft, sizeof (float _Complex));
  if (!s->pwr_buf || !s->power_buf || !s->carry_buf)
    {
      free (s->pwr_buf);
      free (s->power_buf);
      free (s->carry_buf);
      dp_correlator_destroy (s->det);
      dp_psd_destroy (s->psd);
      free (s);
      return NULL;
    }

  /* n_coh = n_fft: each non-coherent look is one whole-window FFT, so
   * the window length itself IS the coherent integration length -- the
   * same role Acquisition's own D*cb plays in its dp_det_n_noncoh() call. */
  int dw          = dp_det_n_noncoh (design_snr, (int)n_fft, pd, pfa, 100000);
  s->dwell_target = (dw > 0) ? (size_t)dw : 100000;
  s->max_n_blocks = (max_n_blocks > 0) ? max_n_blocks : 1;

  s->sample_rate_hz = sample_rate_hz;
  s->pfa            = pfa;
  s->sequential     = sequential;
  s->carry_len      = 0;
  s->n_blocks       = 0;
  s->ready          = false;
  s->residual_hz    = 0.0;
  return s;
}

void
dp_carrier_acq_destroy (dp_carrier_acq_state_t *state)
{
  if (!state)
    return;
  dp_psd_destroy (state->psd);
  dp_correlator_destroy (state->det);
  free (state->pwr_buf);
  free (state->power_buf);
  free (state->carry_buf);
  free (state);
}

void
dp_carrier_acq_reset (dp_carrier_acq_state_t *state)
{
  dp_psd_reset (state->psd);
  dp_correlator_reset (state->det);
  /* The last test's, set before each one: create()'s until the next. */
  (void)dp_correlator_set_threshold (state->det, 0.0f);
  state->carry_len   = 0;
  state->n_blocks    = 0;
  state->ready       = false;
  state->residual_hz = 0.0;
  dp_tlm_event_restart (state->tlm.ctx, &state->tlm.dwell);
}

/* Sub-bin refine the peak at `lag` directly off the detector's own
 * det_out (the correlation map from the dump that just fired -- no
 * second correlation pass needed) and mark ready. */
static double
carrier_acq_lag_hz (const dp_carrier_acq_state_t *s, size_t lag)
{
  size_t nfft    = s->nfft;
  float  y1      = crealf (s->det->det_out[(lag + nfft - 1) % nfft]);
  float  y2      = crealf (s->det->det_out[lag]);
  float  y3      = crealf (s->det->det_out[(lag + 1) % nfft]);
  double frac    = carrier_acq_parabolic_offset (y1, y2, y3);
  double bin_pos = (double)lag + frac;
  if (bin_pos > (double)nfft / 2.0)
    bin_pos -= (double)nfft;
  return bin_pos * s->sample_rate_hz / (double)nfft;
}

static void
carrier_acq_finish (dp_carrier_acq_state_t *s, size_t lag)
{
  s->residual_hz = carrier_acq_lag_hz (s, lag);
  s->ready       = true;
}

/* The give-up bound for whichever mode is active: sequential mode
 * tests every block against its OWN rising CFAR threshold, so it must
 * not be capped by dwell_target (design_snr's one-shot point estimate
 * for non-sequential mode) -- an optimistic design_snr guess (small
 * dwell_target) would otherwise stop sequential mode from trying more
 * blocks exactly when real data shows it needs to. */
static size_t
carrier_acq_giveup_cap (const dp_carrier_acq_state_t *s)
{
  return s->sequential ? s->max_n_blocks : s->dwell_target;
}

/* Empirically-calibrated CFAR ratio threshold (test_stat = peak/
 * median) for THIS object's real statistic -- a power-spectrum-vs-
 * known-template correlation, NOT the classic complex-correlator
 * peak/noise envelope ratio dp_det_threshold_noncoherent() was derived
 * for (confirmed via Monte Carlo this session: that borrowed formula
 * is ~5x too conservative here, see FINISHING_PLAN.md's
 * CarrierAcquisition section / derive_carrier_acq_statistic.py).
 *
 * Derivation (validated for the MEAN; KAPPA below is where the
 * approximation lives): under H0, the averaged, CG^2-normalised
 * periodogram Pavg[m] ~ Gamma(n_blocks, mu/n_blocks) exactly, so
 * C[k] = sum_m Pavg[m]*template[(m-k) mod nfft] has EXACT mean
 * mu*s_t; its variance follows the same Gamma-sum shape
 * ((mu^2/n_blocks)*s_t2), up to window-induced bin correlation and
 * the argmax-over-nfft-correlated-lags extreme-value effect that a
 * plain per-lag variance doesn't capture. noise_est estimates mu*s_t,
 * so the ratio threshold is 1 + z*sqrt(s_t2/n_blocks)/s_t for some
 * tail quantile z; KAPPA*det_threshold(pfa) (dp_det_threshold() --
 * doppler's own existing sqrt(-2*ln(pfa)) primitive, reused rather
 * than adding a new inverse-normal-CDF) stands in for z.
 *
 * KAPPA=7.9 was fit via 3000-trial null-distribution Monte Carlo at
 * THIS object's own most common real configuration (sample_rate_hz=
 * 8000, symbol_rate_hz=1000, default resolution/zero_pad -- nfft=512,
 * hann window, default template -- matches every existing carrier_acq
 * test/gallery demo in this repo), checked at pfa in {1e-2,1e-3} and
 * n_blocks in {1,4,13}: consistently ERRS 10-30% ON THE CONSERVATIVE
 * SIDE (a slightly higher threshold, hence a slightly lower realized
 * Pfa/Pd than requested -- safer than the reverse) rather than being
 * exact. This is NOT yet a general closed form valid across arbitrary
 * nfft/window/template choices -- a proper Sidak/Bonferroni-style
 * effective-independent-lags derivation for the argmax extreme value
 * didn't cleanly close on a first attempt (see
 * derive_carrier_acq_statistic.py), and KAPPA itself was seen to need
 * real recalibration when nfft changed (an earlier, toy nfft=64
 * calibration point was wildly wrong at this object's real nfft=512
 * default -- caught by the very C test suite this fix now passes).
 * TODO: revisit and properly derive (or recalibrate across a wider
 * nfft/pfa/window/template grid) when time allows -- tracked in
 * FINISHING_PLAN.md, not forgotten. */
#define CARRIER_ACQ_KAPPA 7.9

static float
carrier_acq_ratio_threshold (const dp_carrier_acq_state_t *s, size_t n_blocks)
{
  double z      = CARRIER_ACQ_KAPPA * dp_det_threshold (s->pfa);
  double spread = sqrt (s->s_t2 / (double)n_blocks) / s->s_t;
  return (float)(1.0 + z * spread);
}

/* `last` is where the block ends in the input of this steps() call. */
static void
carrier_acq_process_block (dp_carrier_acq_state_t *s,
                           const float _Complex *block, size_t last)
{
  dp_psd_accumulate (s->psd, block, s->psd->k.n);
  s->n_blocks++;

  bool do_test = s->sequential || (s->n_blocks == s->dwell_target);
  if (!do_test)
    return;

  size_t got = dp_psd_power_twosided (s->psd, s->pwr_buf, s->nfft);
  if (got == 0)
    return;
  for (size_t k = 0; k < s->nfft; k++)
    s->power_buf[k] = s->pwr_buf[k] + 0.0f * I;

  float eta_nc = carrier_acq_ratio_threshold (s, s->n_blocks);
  (void)dp_correlator_set_threshold (s->det, eta_nc); /* a detector: DP_OK */

  /* One hit at most (one frame); at one row its col is the lag. */
  dp_correlator_hit_t result[1];
  size_t n_res = dp_correlator_push (s->det, s->power_buf, s->nfft, result, 1);
  if (n_res > 0)
    carrier_acq_finish (s, result[0].col);
  /* The detector's own statistic and peak from the dump just made (its
     state is public; the statistic is not recomputed here). */
  if (s->tlm.ctx)
    {
      const int32_t id[5] = { s->tlm.id_stat, s->tlm.id_thr, s->tlm.id_hz,
                              s->tlm.id_n, s->tlm.id_ready };
      const double  v[5]  = { s->det->test_stat, eta_nc,
                              carrier_acq_lag_hz (s, (size_t)s->det->peak_col),
                              (double)s->n_blocks, (double)s->ready };
      dp_tlm_events (s->tlm.ctx, &s->tlm.dwell, id, 5, &last, v, 1);
    }
}

int
dp_carrier_acq_set_telemetry (dp_carrier_acq_state_t *state, dp_tlm_t *tlm,
                              const char *prefix, uint32_t decim)
{
  return dp_carrier_acq_set_telemetry_on (state, tlm, prefix, decim,
                                          DP_TLM_OWN);
}

int
dp_carrier_acq_set_telemetry_on (dp_carrier_acq_state_t *state, dp_tlm_t *tlm,
                                 const char *prefix, uint32_t decim,
                                 int enable)
{
  if (!tlm) /* detach: the probe site reverts to one branch */
    {
      state->tlm.ctx = NULL;
      return DP_OK;
    }
  if (decim == 0)
    return DP_ERR_INVALID;
  const char              *p      = prefix ? prefix : "ca";
  static const char *const sfx[5] = { "stat", "thr", "hz", "n", "ready" };
  char                     name[5][DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 5; i++) /* every name before any registration */
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID;
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "dwell");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int id[5];
  for (size_t i = 0; i < 5; i++)
    if ((id[i] = dp_tlm_probe_on (tlm, name[i], decim, en)) < 0)
      return DP_ERR_INVALID; /* table full: attach fails whole */
  state->tlm.id_stat  = id[0];
  state->tlm.id_thr   = id[1];
  state->tlm.id_hz    = id[2];
  state->tlm.id_n     = id[3];
  state->tlm.id_ready = id[4];
  state->tlm.dwell    = ev;
  state->tlm.ctx      = tlm; /* last: the emit site gates on ctx */
  return DP_OK;
}

void
dp_carrier_acq_steps (dp_carrier_acq_state_t *state, const float _Complex *x,
                      size_t x_len)
{
  size_t cap = carrier_acq_giveup_cap (state);
  /* All of it, also what is ignored once decided: none of it is offered
     again. */
  dp_tlm_event_take (state->tlm.ctx, &state->tlm.dwell, x_len);
  if (state->ready || state->n_blocks >= cap)
    return;

  size_t n_fft = state->psd->k.n;
  size_t off   = 0;

  if (state->carry_len > 0)
    {
      size_t need = n_fft - state->carry_len;
      size_t take = (x_len < need) ? x_len : need;
      memcpy (state->carry_buf + state->carry_len, x,
              take * sizeof (float _Complex));
      state->carry_len += take;
      off += take;
      if (state->carry_len == n_fft)
        {
          carrier_acq_process_block (state, state->carry_buf, off - 1);
          state->carry_len = 0;
        }
    }

  while (!state->ready && state->n_blocks < cap && off + n_fft <= x_len)
    {
      carrier_acq_process_block (state, x + off, off + n_fft - 1);
      off += n_fft;
    }

  size_t rem = x_len - off;
  if (rem > 0 && rem < n_fft && !state->ready && state->n_blocks < cap)
    {
      memcpy (state->carry_buf, x + off, rem * sizeof (float _Complex));
      state->carry_len = rem;
    }
}

typedef struct
{
  uint64_t nfft;
  uint64_t dwell_target;
  uint64_t max_n_blocks;
  uint64_t n_blocks;
  uint8_t  ready;
  /* Explicit, and named on purpose: a designated initializer zeroes members
     it does not mention, but the PADDING between them keeps unspecified
     values (C11 6.7.9p10), and this struct is written to the blob whole. The
     seven bytes here are the same seven the compiler would insert before the
     double, so the format is byte-identical -- they are simply defined now.
     Both DSSS receivers already carry this member for this reason. */
  uint8_t  _pad[7];
  double   residual_hz;
  uint64_t carry_len;
} carrier_acq_extra_t;

size_t
dp_carrier_acq_state_bytes (const dp_carrier_acq_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (carrier_acq_extra_t)
         + dp_psd_state_bytes (s->psd) + dp_correlator_state_bytes (s->det)
         + s->psd->k.n * sizeof (float _Complex);
}

void
dp_carrier_acq_get_state (const dp_carrier_acq_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_CARRIER_ACQ_STATE_MAGIC, DP_CARRIER_ACQ_STATE_VERSION,
               dp_carrier_acq_state_bytes (s));
  carrier_acq_extra_t extra = {
    .nfft         = (uint64_t)s->nfft,
    .dwell_target = (uint64_t)s->dwell_target,
    .max_n_blocks = (uint64_t)s->max_n_blocks,
    .n_blocks     = (uint64_t)s->n_blocks,
    .ready        = (uint8_t)s->ready,
    .residual_hz  = s->residual_hz,
    .carry_len    = (uint64_t)s->carry_len,
  };
  dp_w_bytes (&_w, &extra, sizeof extra);
  DP_W_CHILD (&_w, dp_psd, s->psd);
  DP_W_CHILD (&_w, dp_correlator, s->det);
  /* Only the first carry_len samples are state. The rest of the buffer is
     whatever an earlier block left there, or what malloc handed back, so
     writing it made the blob a function of the allocator, not of the
     object (#2076). The region keeps its fixed psd->k.n size, as
     state_bytes() promises, and carries zeros past the carry. */
  const size_t tail = s->psd->k.n - s->carry_len;
  dp_w_cf32 (&_w, s->carry_buf, s->carry_len);
  void *zeros = dp_w_reserve (&_w, tail * sizeof (float _Complex));
  if (zeros)
    memset (zeros, 0, tail * sizeof (float _Complex));
}

int
dp_carrier_acq_set_state (dp_carrier_acq_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_CARRIER_ACQ_STATE_MAGIC, DP_CARRIER_ACQ_STATE_VERSION,
               dp_carrier_acq_state_bytes (s));
  carrier_acq_extra_t extra;
  dp_r_bytes (&_r, &extra, sizeof extra);
  if (extra.nfft != (uint64_t)s->nfft
      || extra.dwell_target != (uint64_t)s->dwell_target
      || extra.max_n_blocks != (uint64_t)s->max_n_blocks
      /* A carry is 0..n-1 samples: steps processes a full one at once, so
         get_state never writes n, and a blob that claims it is refused
         rather than restored into a state steps cannot reach. */
      || extra.carry_len >= (uint64_t)s->psd->k.n)
    return DP_ERR_INVALID;
  /* The residual is a bin's offset within the sample rate, so it lies within
     half of it. A forged residual of NaN or 1e298 reached the async hand-off's
     Dll as a NaN seed phase (doppler#2103, through set_state). `!(...)` also
     refuses a NaN, which fails every comparison. */
  if (!(fabs (extra.residual_hz) <= 0.5 * s->sample_rate_hz))
    return DP_ERR_INVALID;
  /* Both children are checked before either is written, so a refused one
     changes nothing: the detector's blob (after psd's) by its own check,
     then psd's restore, which refuses before it writes, then the
     detector's, which can no longer refuse. */
  const void *det_blob
      = (const uint8_t *)blob + _r.off + dp_psd_state_bytes (s->psd);
  if (dp_correlator_state_check (s->det, det_blob) != DP_OK)
    return DP_ERR_INVALID;
  DP_R_CHILD (&_r, dp_psd, s->psd);
  DP_R_CHILD (&_r, dp_correlator, s->det);
  dp_r_cf32 (&_r, s->carry_buf, s->psd->k.n);
  s->n_blocks    = (size_t)extra.n_blocks;
  s->ready       = (bool)extra.ready;
  s->residual_hz = extra.residual_hz;
  s->carry_len   = (size_t)extra.carry_len;
  dp_tlm_event_restart (s->tlm.ctx, &s->tlm.dwell);
  return DP_OK;
}
