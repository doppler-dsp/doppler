#include "doppler/ppe/ppe_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/util/util_core.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdlib.h>

/* Rate-grid oversampling (vs the 1/L^2 resolution) and a hard bin cap. */
#define PPE_OVERSAMPLE 2.0
#define PPE_MAX_RATE_BINS 8192
/* The window's sidelobe level, dB. */
#define PPE_WINDOW_DB 50.0
/* The noise count reads the window's shape from at most this many points: its
   moments over n and n^2 depend on n only to order 1/n. */
#define PPE_NOISE_WIN_N 4096u
/* Rates the screen dechirps and transforms together. The phase of the first
   is computed and each next one is stepped from it, so a rate's rounding
   depends on its place in the batch and on nothing else. */
#define PPE_SCREEN_BATCH 8u
/* How far a rate may read under its full row in the screen, dB. The screen
   samples the same spectrum at fewer points, and the parabola misses a little
   between them. validate_ppe_screen measures it. */
#define PPE_SCREEN_DB 0.25

int
dp_ppe_grid (size_t max_len, double max_rate, size_t *nfft, size_t *n_rate)
{
  if (max_len < 4 || !(max_rate >= 0.0))
    return DP_ERR_INVALID;
  /* The FFT is 4x the next power of two of max_len, so that power must
     survive being quadrupled. Past SIZE_MAX/8 + 1 (2^61 on LP64) it does
     not: the shift would wrap nfft to 0 while win is still sized from
     max_len, an allocation no machine can meet. Refused here, before
     anything is allocated -- the length is not a size this object can
     have. */
  size_t p2 = dp_next_pow_two (max_len), n4;
  if (p2 == 0u || !dp_size_mul (p2, 4u, &n4))
    return DP_ERR_INVALID;
  *nfft   = n4;
  *n_rate = 1;
  if (max_rate == 0.0)
    return DP_OK;
  /* Chirp-rate grid: resolution ~ 1/L^2 (a rate error r smears the dechirped
   * tone once r*L^2 ~ 1); oversample, cap, and force an odd count so r = 0 is
   * a grid node. The cap is applied before the cast: past it the count need
   * not fit a size_t. */
  const double dr = 1.0 / (PPE_OVERSAMPLE * (double)max_len * (double)max_len);
  const double span = 2.0 * max_rate / dr;
  size_t       nr   = span < (double)PPE_MAX_RATE_BINS ? (size_t)span + 1
                                                       : PPE_MAX_RATE_BINS;
  if (nr < 3)
    nr = 3;
  if ((nr & 1u) == 0u)
    nr++;
  *n_rate = nr;
  return DP_OK;
}

/* The screen's transform: the shortest 7-smooth length from twice the segment
   up that is a multiple of 32, which every transform here runs in lanes. */
static size_t
screen_len (size_t max_len)
{
  size_t n = (2u * max_len + 31u) / 32u * 32u;
  while (dp_fft_smooth_floor (n) != n)
    n += 32u;
  return n;
}

double
dp_ppe_cost (size_t max_len, double max_rate)
{
  size_t nfft, n_rate;
  if (dp_ppe_grid (max_len, max_rate, &nfft, &n_rate) != DP_OK)
    return NAN;
  /* A screened search makes a full row once a rate at most: rowpk says which
     it has. */
  const double scr
      = n_rate > PPE_SCREEN_BATCH ? (double)screen_len (max_len) : 0.0;
  return (double)n_rate * (scr + (double)nfft);
}

static void
shares_destroy (dp_ppe_share_t *sh, int n)
{
  for (int i = 0; sh && i < n; i++)
    {
      if (sh[i].fft)
        dp_fft_destroy (sh[i].fft);
      free (sh[i].rows);
      free (sh[i].spec);
    }
  free (sh);
}

/* Scratch for n workers; NULL when an allocation fails. */
static dp_ppe_share_t *
shares_create (const dp_ppe_state_t *s, int n)
{
  size_t          rows, spec;
  dp_ppe_share_t *sh = dp_xcalloc ((size_t)n, sizeof *sh);
  if (!dp_size_mul (PPE_SCREEN_BATCH, s->max_len, &rows)
      || !dp_size_mul (PPE_SCREEN_BATCH, s->scr_nfft, &spec))
    {
      free (sh);
      return NULL;
    }
  for (int i = 0; i < n; i++)
    {
      sh[i].fft  = dp_fft_create (s->scr_nfft, -1, 1);
      sh[i].rows = dp_mallocn (rows, sizeof (float _Complex));
      sh[i].spec = dp_mallocn (spec, sizeof (float _Complex));
      if (!sh[i].fft || !sh[i].rows || !sh[i].spec)
        {
          shares_destroy (sh, n);
          return NULL;
        }
    }
  return sh;
}

/* Returns 0 when an allocation fails; what was made is dp_ppe_destroy()'s. */
static int
screen_create (dp_ppe_state_t *s)
{
  s->scr_nfft = screen_len (s->max_len);
  s->scr_step = dp_mallocn (s->max_len, sizeof (float _Complex));
  s->scr_pk   = dp_mallocn (s->n_rate, sizeof (double));
  s->shares   = shares_create (s, 1);
  return s->scr_step && s->scr_pk && s->shares;
}

static size_t
screen_batches (const dp_ppe_state_t *s)
{
  return s->scr_nfft ? (s->n_rate + PPE_SCREEN_BATCH - 1) / PPE_SCREEN_BATCH
                     : 1;
}

dp_ppe_state_t *
dp_ppe_create (size_t max_len, double max_rate)
{
  size_t nfft, n_rate;
  if (dp_ppe_grid (max_len, max_rate, &nfft, &n_rate) != DP_OK)
    return NULL;
  dp_ppe_state_t *s = calloc (1, sizeof (*s));
  if (!s)
    return NULL;
  s->max_len = max_len;
  s->threads = 1;
  /* 4x zero-pad: finer frequency grid + accurate parabolic peak interpolation
   * (the input is often short — preamble partials / symbol streams). */
  s->nfft     = nfft;
  s->max_rate = max_rate;
  s->n_rate   = n_rate;
  s->drate    = n_rate > 1 ? 2.0 * max_rate / (double)(n_rate - 1) : 0.0;

  s->fft    = dp_fft_create (s->nfft, -1, 1); /* forward */
  s->buf    = dp_mallocn (s->nfft, sizeof (float _Complex));
  s->spec   = dp_mallocn (s->nfft, sizeof (float _Complex));
  s->mag    = dp_mallocn (s->nfft, sizeof (float));
  s->win    = dp_mallocn (max_len, sizeof (float));
  s->rowpk  = dp_mallocn (s->n_rate, sizeof (double));
  s->rowfrq = dp_mallocn (s->n_rate, sizeof (double));
  if (!s->fft || !s->buf || !s->spec || !s->mag || !s->win || !s->rowpk
      || !s->rowfrq || (n_rate > PPE_SCREEN_BATCH && !screen_create (s)))
    {
      dp_ppe_destroy (s);
      return NULL;
    }
  return s;
}

void
dp_ppe_destroy (dp_ppe_state_t *s)
{
  if (!s)
    return;
  if (s->fft)
    dp_fft_destroy (s->fft);
  free (s->buf);
  free (s->spec);
  free (s->mag);
  free (s->win);
  free (s->rowpk);
  free (s->rowfrq);
  dp_pool_destroy (s->pool);
  shares_destroy (s->shares, s->threads);
  free (s->scr_step);
  free (s->scr_pk);
  free (s);
}

int
dp_ppe_set_threads (dp_ppe_state_t *s, int n)
{
  const int nt = dp_threads_resolve (n, screen_batches (s));
  if (nt == s->threads)
    return DP_OK;
  /* A fixed size from a validated count: abort on exhaustion, no unwind. */
  dp_ppe_share_t *sh = s->shares ? dp_xnn (shares_create (s, nt)) : NULL;
  dp_pool_destroy (s->pool);
  shares_destroy (s->shares, s->threads);
  s->pool    = NULL;
  s->shares  = sh;
  s->threads = nt;
  return DP_OK;
}

int
dp_ppe_get_threads (const dp_ppe_state_t *s)
{
  return s->threads;
}

void
dp_ppe_reset (dp_ppe_state_t *s)
{
  (void)s; /* no running state */
}

/* What takes the chirp rate @p r off sample @p m. */
static inline float _Complex dechirp (double r, size_t m)
{
  double ph = M_PI * r * (double)m * (double)m; /* quadratic phase */
  ph -= 2.0 * M_PI * round (ph / (2.0 * M_PI)); /* wrap for cexpf */
  return cexpf (-(float)ph * I);
}

/* Dechirp @p y (length @p len) by rate @p r using the pre-computed window in
 * s->win and FFT: s->mag is the row's DC-centred spectrum in dB. */
static void
row_spectrum (dp_ppe_state_t *s, const float _Complex *y, size_t len, double r)
{
  const size_t nfft = s->nfft;
  for (size_t m = 0; m < len; m++)
    s->buf[m] = y[m] * s->win[m] * dechirp (r, m);
  for (size_t m = len; m < nfft; m++)
    s->buf[m] = 0.0f;

  dp_fft_execute_cf32 (s->fft, s->buf, nfft, s->spec, nfft);
  s->points += nfft;
  dp_magnitude_db_cf32 (s->spec, nfft, s->mag, 1e-20f, 0.0f);

  /* find_peaks_f32 expects a DC-centred spectrum; swap halves in place. */
  const size_t h = nfft / 2;
  for (size_t i = 0; i < h; i++)
    {
      float t       = s->mag[i];
      s->mag[i]     = s->mag[i + h];
      s->mag[i + h] = t;
    }
}

static double
row_mean_db (const dp_ppe_state_t *s)
{
  double sum = 0.0;
  for (size_t i = 0; i < s->nfft; i++)
    sum += (double)s->mag[i];
  return sum / (double)s->nfft;
}

/* The row's dominant peak: its DC-centred normalized frequency (@p freq) and
 * its peak-to-mean prominence in dB (@p ptm). */
static void
row_peak (dp_ppe_state_t *s, const float _Complex *y, size_t len, double r,
          double *freq, double *peak_out, double *ptm)
{
  const size_t nfft = s->nfft, h = nfft / 2;
  row_spectrum (s, y, len, r);

  dp_peak_t pk;
  double    fn, peak_db;
  if (dp_find_peaks_f32 (s->mag, nfft, 1, -1.0e30f, &pk) >= 1)
    {
      fn      = (double)pk.freq_norm;
      peak_db = (double)pk.amplitude_db;
    }
  else
    {
      size_t bi = 0;
      for (size_t i = 1; i < nfft; i++)
        if (s->mag[i] > s->mag[bi])
          bi = i;
      fn      = ((double)bi - (double)h) / (double)nfft;
      peak_db = (double)s->mag[bi];
    }

  *freq     = fn;
  *peak_out = peak_db;                   /* coherent gain: max at true r */
  *ptm      = peak_db - row_mean_db (s); /* prominence (confidence)      */
}

/* The taper every row of an n-sample segment is multiplied by. */
static void
set_window (dp_ppe_state_t *s, size_t n)
{
  dp_kaiser_window (s->win, n,
                    (float)dp_kaiser_beta_for_sidelobe (PPE_WINDOW_DB));
}

size_t
dp_ppe_spectrum_max_out (dp_ppe_state_t *state)
{
  return state->nfft;
}

size_t
dp_ppe_spectrum (dp_ppe_state_t *state, const float _Complex *x, size_t x_len,
                 double rate_norm, float *out, size_t max_out)
{
  if (x_len < 4 || x_len > state->max_len || !isfinite (rate_norm)
      || max_out < state->nfft)
    return 0;
  set_window (state, x_len);
  row_spectrum (state, x, x_len, rate_norm);
  const double mean = row_mean_db (state);
  for (size_t i = 0; i < state->nfft; i++)
    out[i] = (float)((double)state->mag[i] - mean);
  return state->nfft;
}

static double
grid_rate (const dp_ppe_state_t *s, size_t i)
{
  return s->n_rate == 1 ? 0.0 : -s->max_rate + (double)i * s->drate;
}

/* What bin_db() reads where there is nothing at all, dB. */
#define PPE_SCREEN_EMPTY_DB (-300.0)

static double
bin_db (const float _Complex *x, size_t i)
{
  const double re = crealf (x[i]), im = cimagf (x[i]);
  return 10.0 * log10 (re * re + im * im + 1e-30);
}

/* The height of a spectrum's highest point, dB, by the parabola through it
   and its neighbours, as row_peak() reads a full row's. */
static double
screen_peak (const float _Complex *x, size_t n)
{
  const float *v    = (const float *)x;
  float        best = 0.0f;
  for (size_t i = 0; i < n; i++)
    {
      const float p = v[2 * i] * v[2 * i] + v[2 * i + 1] * v[2 * i + 1];
      best          = p > best ? p : best;
    }
  size_t k = 0;
  while (k + 1 < n && v[2 * k] * v[2 * k] + v[2 * k + 1] * v[2 * k + 1] < best)
    k++;
  const double a = bin_db (x, (k + n - 1) % n), b = bin_db (x, k),
               c = bin_db (x, (k + 1) % n), den = a - 2.0 * b + c;
  return den < 0.0 ? b - 0.125 * (a - c) * (a - c) / den : b;
}

/* The next rate's rows from the last one's: @p out = @p in times @p step. */
static void
screen_step (float _Complex *restrict out, const float _Complex *in,
             const float _Complex *step, size_t n)
{
  const float *a = (const float *)in, *b = (const float *)step;
  float       *o = (float *)out;
  for (size_t m = 0; m < n; m++)
    {
      o[2 * m]     = a[2 * m] * b[2 * m] - a[2 * m + 1] * b[2 * m + 1];
      o[2 * m + 1] = a[2 * m] * b[2 * m + 1] + a[2 * m + 1] * b[2 * m];
    }
}

typedef struct
{
  dp_ppe_state_t       *s;
  const float _Complex *y;
  size_t                L;
} screen_job_t;

/* Share @p t of the batches, with its own scratch, into its own part of
   scr_pk. */
static void
screen_share (size_t t, void *ctx)
{
  const screen_job_t *j  = ctx;
  dp_ppe_state_t     *s  = j->s;
  dp_ppe_share_t     *h  = &s->shares[t];
  const size_t        nf = s->scr_nfft, L = j->L, nt = (size_t)s->threads;
  const size_t        n_batch = screen_batches (s);
  for (size_t b = t * n_batch / nt; b < (t + 1) * n_batch / nt; b++)
    {
      const size_t i = b * PPE_SCREEN_BATCH, left = s->n_rate - i;
      const size_t nb = left < PPE_SCREEN_BATCH ? left : PPE_SCREEN_BATCH;
      const double r  = grid_rate (s, i);
      for (size_t m = 0; m < L; m++)
        h->rows[m] = j->y[m] * s->win[m] * dechirp (r, m);
      for (size_t k = 1; k < nb; k++)
        screen_step (h->rows + k * L, h->rows + (k - 1) * L, s->scr_step, L);
      (void)dp_fft_execute_many_cf32 (h->fft, h->rows, L, nb, 1, (ptrdiff_t)L,
                                      NULL, h->spec, 1, (ptrdiff_t)nf,
                                      nb * nf);
      h->points += nb * nf;
      for (size_t k = 0; k < nb; k++)
        s->scr_pk[i + k] = screen_peak (h->spec + k * nf, nf);
    }
}

/* Every rate's peak at the screen's length, into scr_pk; returns the
   place of the highest. */
static size_t
screen (dp_ppe_state_t *s, const float _Complex *y, size_t L)
{
  screen_job_t j = { s, y, L };
  for (size_t m = 0; m < L; m++)
    s->scr_step[m] = dechirp (s->drate, m);
  for (int t = 0; t < s->threads; t++)
    s->shares[t].points = 0;
  if (s->threads > 1 && !s->pool)
    s->pool = dp_pool_create (s->threads);
  dp_pool_run (s->pool, (size_t)s->threads, screen_share, &j);
  for (int t = 0; t < s->threads; t++)
    s->points += s->shares[t].points;
  size_t top = 0;
  for (size_t i = 1; i < s->n_rate; i++)
    if (s->scr_pk[i] > s->scr_pk[top])
      top = i;
  return top;
}

/* Row @p i at full length, into rowpk and rowfrq; its prominence. */
static double
full_row (dp_ppe_state_t *s, const float _Complex *y, size_t L, size_t i)
{
  double ptm;
  row_peak (s, y, L, grid_rate (s, i), &s->rowfrq[i], &s->rowpk[i], &ptm);
  return ptm;
}

/* The highest screened rate that has no full row yet: rowpk says which. */
static size_t
next_screened (const dp_ppe_state_t *s)
{
  size_t next = s->n_rate;
  for (size_t i = 0; i < s->n_rate; i++)
    if (isnan (s->rowpk[i])
        && (next == s->n_rate || s->scr_pk[i] > s->scr_pk[next]))
      next = i;
  return next;
}

dp_ppe_result_t
dp_ppe_estimate (dp_ppe_state_t *s, const float _Complex *y, size_t L)
{
  dp_ppe_result_t r = { 0.0, 0.0, 0.0 };
  if (L < 4 || L > s->max_len)
    return r;

  s->points = 0;

  /* The taper is identical for every rate row — compute it once. */
  set_window (s, L);

  /* Scan the chirp-rate hypotheses; the dechirp that concentrates the spectrum
   * best (the highest coherent peak, the matched filter's metric) is the true
   * rate. A screened search takes the rates from the highest screened down,
   * and stops at one that screens well under the best full row so far: neither
   * it nor any after it can beat that row. The bar is a full row and not a
   * screened height, which the parabola can put dB too high where a null is
   * beside the peak. Of two level rates the lower is kept. On a segment of
   * zeros every rate is level, and the first is the answer. */
  size_t n_look = s->n_rate;
  if (s->scr_nfft && s->scr_pk[screen (s, y, L)] <= PPE_SCREEN_EMPTY_DB)
    n_look = 1;
  for (size_t i = 0; i < s->n_rate; i++)
    s->rowpk[i] = NAN;
  size_t best      = 0;
  double best_peak = -1.0e300, best_ptm = 0.0;
  for (size_t k = 0; k < n_look; k++)
    {
      const size_t i = s->scr_nfft ? next_screened (s) : k;
      if (s->scr_nfft && s->scr_pk[i] < best_peak - PPE_SCREEN_DB)
        break;
      const double ptm = full_row (s, y, L, i);
      if (s->rowpk[i] > best_peak || (i < best && s->rowpk[i] == best_peak))
        {
          best_peak = s->rowpk[i];
          best_ptm  = ptm;
          best      = i;
        }
    }

  /* The best rate's neighbours are needed below, so a screened search fills
     them in, and where one is the higher the search goes on from it: a rate
     that screened low is nearly always beside one that did not. After a step
     the new best has a neighbor of its own to fill in, so the loop runs
     again. No draw was found that steps twice, so no test needs a second. A
     neighbor above the best is one just filled in, since every row before it
     is no higher than the best, so its prominence is at hand. */
  while (s->scr_nfft && n_look > 1)
    {
      size_t to = best;
      for (size_t i = best ? best - 1 : 1; i <= best + 1 && i < s->n_rate;
           i += 2)
        {
          if (!isnan (s->rowpk[i]))
            continue;
          const double ptm = full_row (s, y, L, i);
          if (s->rowpk[i] > s->rowpk[to])
            {
              to       = i;
              best_ptm = ptm;
            }
        }
      if (to == best)
        break;
      best = to;
    }

  /* Sub-grid chirp rate: parabolic interpolation on peak-to-mean vs rate. */
  double frac = 0.0;
  if (best > 0 && best + 1 < s->n_rate)
    {
      double ym1 = s->rowpk[best - 1], y0 = s->rowpk[best],
             yp1 = s->rowpk[best + 1];
      double den = ym1 - 2.0 * y0 + yp1;
      if (den != 0.0)
        frac = 0.5 * (ym1 - yp1) / den;
      if (frac > 0.5)
        frac = 0.5;
      if (frac < -0.5)
        frac = -0.5;
    }

  r.rate_norm
      = s->n_rate == 1 ? 0.0 : -s->max_rate + ((double)best + frac) * s->drate;
  r.freq_norm = s->rowfrq[best];
  r.snr_db    = best_ptm;
  return r;
}

/* The standard deviations of m and of m^2 / 2 weighted by the squared window,
   m the centred index of n samples: the surface's scales along frequency and
   chirp rate, over 2 pi. */
static void
noise_scales (size_t n, double *s, double *q)
{
  const size_t nw = n < PPE_NOISE_WIN_N ? n : PPE_NOISE_WIN_N;
  float       *w  = dp_xmallocn (nw, sizeof *w);
  dp_kaiser_window (w, nw, (float)dp_kaiser_beta_for_sidelobe (PPE_WINDOW_DB));
  double p0 = 0.0, p2 = 0.0, p4 = 0.0;
  for (size_t i = 0; i < nw; i++)
    {
      const double m = (double)i - 0.5 * (double)(nw - 1);
      const double p = (double)w[i] * (double)w[i];
      p0 += p;
      p2 += p * m * m;
      p4 += p * m * m * m * m;
    }
  free (w);
  const double up = (double)n / (double)nw, v = p2 / p0;
  *s = up * sqrt (v);
  *q = up * up * 0.5 * sqrt (p4 / p0 - v * v);
}

static double
noise_cells (double s, double q, double max_rate, double t)
{
  return 2.0 * sqrt (M_PI * t) * s
         + 4.0 * M_PI * (2.0 * t - 1.0) * s * q * max_rate;
}

double
dp_ppe_noise_cells (size_t n, double max_rate, double t)
{
  if (n < 4 || !(max_rate >= 0.0) || !isfinite (max_rate) || !(t >= 1.0)
      || !isfinite (t))
    return NAN;
  double s, q;
  noise_scales (n, &s, &q);
  return noise_cells (s, q, max_rate, t);
}

double
dp_ppe_noise_design (size_t n, double max_rate, double pfa, double *t)
{
  if (n < 4 || !(max_rate >= 0.0) || !isfinite (max_rate)
      || !(pfa > 0.0 && pfa < 1.0))
    return NAN;
  double s, q;
  noise_scales (n, &s, &q);
  /* cells exp(-t) = -ln(1 - pfa), which falls with t from t = 1.5 (the
     rate term's own peak) up: bracket it, then halve. */
  const double want = log (-log1p (-pfa));
  double       lo = 1.5, hi = 3.0;
  if (log (noise_cells (s, q, max_rate, lo)) - lo < want)
    return NAN;
  while (log (noise_cells (s, q, max_rate, hi)) - hi > want)
    hi *= 2.0;
  for (int i = 0; i < 60; i++)
    {
      const double mid = 0.5 * (lo + hi);
      if (log (noise_cells (s, q, max_rate, mid)) - mid > want)
        lo = mid;
      else
        hi = mid;
    }
  if (t)
    *t = hi;
  /* snr_db is against the mean of the dB, and an exponential bin's sits
     10 gamma_E / ln 10 (2.51) dB under the dB of its mean. */
  return 10.0 * log10 (hi) + 10.0 * 0.57721566490153286 / log (10.0);
}

double
dp_ppe_noise_threshold_db (const dp_ppe_state_t *s, size_t n, double pfa)
{
  return n <= s->max_len ? dp_ppe_noise_design (n, s->max_rate, pfa, NULL)
                         : NAN;
}

/* ── What an estimate of a given length is worth ───────────────────────── */

/* The window's terms at one length, and the chirp's loss under it. */
typedef struct
{
  double pw;      /* its peak-bin share: (sum w)^2 / (n sum w^2)            */
  double eta;     /* the frequency variance over the rectangular bound      */
  double loss_db; /* the chirp's loss, dB                                   */
  int    capped;  /* that loss is less than the segment's own               */
} perf_window_t;

/* A segment to answer for, as dp_ppe_performance_design() takes it. */
typedef struct
{
  size_t n, n_short;
  double snr, rate, max_rate, pfa;
} perf_case_t;

/* pw and eta = sum w^2 m^2 (n^3 / 12) / (sum w m^2)^2 of n points, m the
   centred index. */
static void
perf_window (size_t n, double *pw, double *eta)
{
  float *w = dp_xmallocn (n, sizeof *w);
  dp_kaiser_window (w, n, (float)dp_kaiser_beta_for_sidelobe (PPE_WINDOW_DB));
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
  *pw  = sw * sw / ((double)n * sw2);
  *eta = sw2m2 * ((double)n * (double)n * (double)n / 12.0) / (swm2 * swm2);
}

/* The window's coherent loss for a tone chirping at r cycles a sample
   squared over n samples, dB: |sum w e^{j pi r m^2}|^2 / (sum w)^2 with m
   centred, where the even phase puts the peak at the centre frequency. */
static double
perf_chirp_loss_db (size_t n, double r)
{
  float *w = dp_xmallocn (n, sizeof *w);
  dp_kaiser_window (w, n, (float)dp_kaiser_beta_for_sidelobe (PPE_WINDOW_DB));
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
perf_log_lift (double x)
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

/* How far the tone lifts the level snr_db is taken against, nats: that level
   is the mean of the dB of EVERY bin, the tone's own main lobe included. The
   lobe is a few 1/n wide whatever n is, so its share of the mean goes as
   1/n: 0.03 dB at 1,342 samples, 4 dB at 12 (doppler#4006). Integrated over
   the lobe, or the whole band where that is narrower; past four bins the
   window is at its sidelobes. Its shape in bins is the window's at any
   length, so a longer one is read at 64 points. */
static double
perf_level_lift (size_t n, double rho)
{
  enum
  {
    NW    = 64,
    STEPS = 8
  };
  const size_t nw = n < NW ? n : NW;
  float        w[NW];
  dp_kaiser_window (w, nw, (float)dp_kaiser_beta_for_sidelobe (PPE_WINDOW_DB));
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
      sum += perf_log_lift (rho * a * a / ((double)nw * sw2));
    }
  return 2.0 * dx * sum / (double)n;
}

/* The variance of that level over noise, times n, nats squared: n times the
   integral over the band of Li2(|R(f)|^2), the covariance of two bins' logs
   where R is the correlation of the windowed bins f apart (the transform of
   the squared window over its sum). For PPE_WINDOW_DB's window: it moves
   with that. */
#define PPE_LEVEL_VAR 2.83

/* Read the window's terms from one of nw points standing for one of c->n.
   The chirp's loss is a function of r n^2. A shorter window holds it only to
   half its own length, where the phase still steps under half a turn a point:
   past that the loss read is a lower bound on the segment's, and `capped`
   says so. */
static void
perf_read (const perf_case_t *c, size_t nw, perf_window_t *w)
{
  perf_window (nw, &w->pw, &w->eta);
  w->loss_db = 0.0;
  w->capped  = 0;
  if (c->max_rate == 0.0 && c->rate != 0.0)
    {
      const double n = (double)c->n, p = (double)nw, r = fabs (c->rate);
      w->capped  = nw != c->n && r * n * n > 0.5 * p;
      w->loss_db = perf_chirp_loss_db (
          nw, nw == c->n ? r : fmin (r * n * n, 0.5 * p) / (p * p));
    }
}

/* The answer from the window terms read, given db over them. Returns 0, with
   the threshold NaN, where the segment is too short for one at this pfa. */
static int
perf_rates (const perf_case_t *c, const perf_window_t *w, double db,
            dp_ppe_performance_t *o)
{
  /* The threshold; and another cell reads higher: the noise's expected
     crossings of the peak's own level y, half of exp(-p rho / 2) times the
     mean of the cells at y given a crossing. The cells go as sqrt(y), whose
     mean there is sqrt(p rho) / 2 + 1 / (4 sqrt(p rho)). The rate term goes
     as y and is read at the same level, 1/4 under its own mean: about 3% low
     in that term where the rates are searched. */
  double t        = 0.0;
  o->threshold_db = dp_ppe_noise_design (c->n, c->max_rate, c->pfa, &t);
  if (isnan (o->threshold_db))
    return 0;
  o->chirp_loss_db = w->loss_db;
  o->rho = (double)c->n * c->snr * pow (10.0, (db - w->loss_db) / 10.0);
  const double a = sqrt (w->pw * o->rho), y = 0.5 * a + 0.25 / a;
  o->p_wrong = fmin (
      1.0, 0.5 * dp_ppe_noise_cells (c->n, c->max_rate, fmax (1.0, y * y))
               * exp (-0.5 * a * a));
  /* The peak under the threshold. The level it is taken against is the
     segment's own mean: the tone lifts it, and it scatters, taken as normal
     and averaged at five Gauss-Hermite points. */
  static const double gh_x[5] = { -2.8569700138728, -1.3556261799743, 0.0,
                                  1.3556261799743, 2.8569700138728 };
  static const double gh_w[5]
      = { 0.0112574113277, 0.2220759220056, 0.5333333333333, 0.2220759220056,
          0.0112574113277 };
  const size_t n   = c->n - c->n_short;
  const double rho = o->rho * (double)n / (double)c->n;
  const double t1  = t * exp (perf_level_lift (n, rho));
  const double sd  = sqrt (PPE_LEVEL_VAR / (double)n);
  o->p_miss        = 0.0;
  for (int i = 0; i < 5; i++)
    o->p_miss += gh_w[i]
                 * (1.0
                    - dp_marcum_q (1, sqrt (2.0 * w->pw * rho),
                                   sqrt (2.0 * t1 * exp (sd * gh_x[i]))));
  o->freq_sd
      = sqrt (6.0 * w->eta) / (2.0 * M_PI * (double)c->n * sqrt (o->rho));
  return 1;
}

static int
perf_case_ok (const perf_case_t *c)
{
  return c->n >= 4 && c->n_short <= c->n - 4 && c->snr > 0.0
         && isfinite (c->snr) && isfinite (c->rate) && c->max_rate >= 0.0
         && isfinite (c->max_rate) && c->pfa > 0.0 && c->pfa < 1.0
         && (c->max_rate == 0.0 || fabs (c->rate) <= c->max_rate);
}

dp_ppe_performance_t
dp_ppe_performance_design (size_t n, double snr, double rate, double max_rate,
                           double pfa, size_t n_short)
{
  dp_ppe_performance_t o = { NAN, NAN, NAN, NAN, NAN, NAN };
  const perf_case_t    c = { n, n_short, snr, rate, max_rate, pfa };
  perf_window_t        w;
  if (!perf_case_ok (&c))
    return o;
  perf_read (&c, n, &w);
  (void)perf_rates (&c, &w, 0.0, &o);
  return o;
}

/* The stand-in window's length, and the most its answer is off, dB. A Kaiser
   window's peak-bin share and chirp loss depend on its shape and on r n^2,
   and on its length only to order 1/n: at this length both are within
   0.005 dB of any longer window's. */
#define PPE_PROXY_N 4096u
#define PPE_PROXY_DB 0.01

int
dp_ppe_meets (size_t n, double snr, double rate, double max_rate, double pfa,
              size_t n_short, double p_right)
{
  const perf_case_t c = { n, n_short, snr, rate, max_rate, pfa };
  if (!perf_case_ok (&c) || !(p_right > 0.0 && p_right < 1.0))
    return 0;
  const double         room = 1.0 - p_right;
  perf_window_t        w;
  dp_ppe_performance_t o;
  /* A long segment is answered by the stand-in given PPE_PROXY_DB either
     way: where both agree the full window agrees too, and is built only
     where they do not. A capped chirp loss is less than the segment's own,
     so there the stand-in may only refuse. A length costs its window, and a
     designer may try hundreds of lengths of millions (doppler#3997). */
  if (n > PPE_PROXY_N)
    {
      perf_read (&c, PPE_PROXY_N, &w);
      if (!perf_rates (&c, &w, PPE_PROXY_DB, &o)
          || !(o.p_wrong + o.p_miss <= room))
        return 0;
      if (!w.capped && perf_rates (&c, &w, -PPE_PROXY_DB, &o)
          && o.p_wrong + o.p_miss <= room)
        return 1;
    }
  perf_read (&c, n, &w);
  return perf_rates (&c, &w, 0.0, &o) && o.p_wrong + o.p_miss <= room;
}

dp_ppe_performance_t
dp_ppe_performance (const dp_ppe_state_t *s, size_t n, double snr_db,
                    double rate_norm, double pfa)
{
  return dp_ppe_performance_design (n <= s->max_len ? n : 0,
                                    pow (10.0, snr_db / 10.0), rate_norm,
                                    s->max_rate, pfa, 0);
}
