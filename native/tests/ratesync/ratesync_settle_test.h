/**
 * @file ratesync_settle_test.h
 * @brief RateSync run from a stated timing offset, and the error it has left.
 *
 * Shared by the pin (test_ratesync_core.c) and the sweep
 * (native/validation/ratesync_settle.c), so both measure one thing.
 *
 * Noise-free, default bn and zeta unless a caller passes another bn,
 * Gardner unless rs_settle_run_ted() names another detector. The error of an
 * emitted symbol is the input instant the terminal stage read it at
 * (dp_ratesync_next_read()) less the stimulus' eye, in symbols. One run cannot
 * show a 2% transient: Gardner's own data jitter on a shaped stream is several
 * hundredths of a symbol. So the error is averaged over data patterns at one
 * offset, which leaves the deterministic transient. The start is the mean
 * error at symbol 0 and the residual the mean error at symbol n, both from
 * where the mean ends up, which absorbs the loop's constant offset of about a
 * thousandth of a symbol.
 */
#ifndef RATESYNC_SETTLE_TEST_H
#define RATESYNC_SETTLE_TEST_H

#include "doppler/awgn/awgn_core.h"
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/ratesync/ratesync_private.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_rng_test.h"
#include "dp_tx_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The bound's width in standard errors: a count of comparisons, worked in
   test_ratesync_core.c above `test_settle_time_from_an_offset`. */
#define RS_SETTLE_K 5.0
#define RS_SETTLE_END 450  /* last symbol held to the bound             */
#define RS_SETTLE_TAIL 150 /* symbols after it, whose mean is the final */
#define RS_SETTLE_N (RS_SETTLE_END + RS_SETTLE_TAIL)

/* One run's configuration. Zero-initialize and set what differs: a zero
   `esn0_db` is read as no noise only when `noisy` is 0. */
typedef struct rs_run_s
{
  int      pulse;
  double   sps;
  size_t   m;
  double   bn;
  double   tau;      /* whole samples: `tau * sps` must be whole          */
  uint32_t seed;     /* the stimulus' MLS seed (and dp_cgauss's)          */
  int      detector; /* a RATESYNC_TED_*                                  */
  int      noisy;    /* 1: complex AWGN at `esn0_db` (rect only)          */
  double   esn0_db;
  int      seeded; /* 1: dp_ratesync_seed() at `start` symbols late     */
  double   start;
  size_t   acq_symbols; /* the built-in acquisition, 0 off               */
  double   acq_quality;
  /* A development configuration, not a shipped one: the derivative's
     converter (RC_ARM_SYMBOL) run as Gardner with Gardner's own slope;
     1 switches it in place to the derivative at the first lock
     declaration, nothing reset; 2 never switches. `detector` must be
     RATESYNC_TED_DERIVATIVE. */
  int handover;
  /* Non-zero: independent data and noise. The stimulus' data is ONE
     15-bit MLS, so records from different seeds are offsets into the same
     32767 symbols and overlap; dp_cgauss() is a 32-bit xorshift, whose
     streams from different seeds can overlap too. With `indep`, each
     symbol's sign is multiplied by an independent one, and the noise is
     drawn from dp_awgn (xoshiro256++, SplitMix64-seeded), both seeded from
     `indep`. */
  uint64_t indep;
  /* Non-NULL: run on this object, reset (dp_ratesync_reset()) instead of
     built, and kept; it must be the one rs_run() would build. An RRC
     derivative's create runs the converter's eye search, which a sweep of
     data patterns need not repeat. */
  dp_ratesync_state_t *reuse;
  /* Non-zero: the noise's own dp_awgn seed, instead of `indep ^
     0x9e3779b97f4a7c15`. Either way a pair whose generator states share a
     word (rs_seeds_overlap()) is refused, not run. */
  uint64_t noise_seed;
  double   zeta;       /* the loop's damping; 0 is 0.707                  */
  int      noise_only; /* 1: no signal, the noise alone (`noisy` set)     */
  /* 0: dp_tx_make(); 1: wfm_synth's BPSK (a rectangle at a whole sps,
     `tau` 0, its own PN data), its edges checked on the sps grid before
     the run (rs_held_on_grid()). 2: the averaged rectangle
     (`make`, dp_front_test.h): wfm_synth's symbols at `front_u` samples each,
     doppler_channel at `clock_ppm`, the mean of each `front_d` from sample
     `front_o`, after `pad` zeros. `sps` must be front_u / front_d, and the
     data is `indep`'s signs alone. Its noise is set from the clean average
     energy of symbols 0 .. `last`, before any noise is made. */
  int source;
  /* Source 2's maker, rs_front_stimulus() (ratesync_front_test.h). A
     pointer, so only a caller of it links the channel and the average. */
  float _Complex *(*make) (const struct rs_run_s *r, size_t nsym,
                           const int8_t *syms, size_t *n, double *eye,
                           double *per);
  size_t front_u, front_d, front_o;
  size_t pad;       /* zeros before the stream, in RateSync's inputs, 0-7 */
  double clock_ppm; /* positive brings symbols earlier                    */
  size_t last;      /* source 2: the last symbol the run must read        */
  /* A seeded run's clock-rate offset, `sps / true_sps - 1` (symbols a symbol;
     0: the nominal clock), the `rate` of dp_ratesync_seed(). */
  double seed_rate;
} rs_run_t;

/* dp_awgn seeds its four words by SplitMix64, which adds C =
   0x9e3779b97f4a7c15 a draw: seeds a and b share 4 - |k| words when
   b = a + k C, |k| <= 3. 1 when they do. (a ^ C is a + C exactly when
   a & C is 0.) */
static inline int
rs_seeds_overlap (uint64_t a, uint64_t b)
{
  const uint64_t c = 0x9e3779b97f4a7c15ull, d = b - a;
  for (int k = 1; k <= 3; k++)
    if (d == (uint64_t)k * c || d == (uint64_t)0 - (uint64_t)k * c)
      return 1;
  return d == 0;
}

/* Whether `x` holds one value over each of `nsym` runs of `sps` samples
   from sample `at`: a rectangle whose edges are on the sps grid there. */
static inline int
rs_held_on_grid (const float _Complex *x, size_t n, size_t sps, size_t at,
                 size_t nsym)
{
  for (size_t k = 0; k < nsym; k++)
    for (size_t j = 1; j < sps; j++)
      {
        const size_t i = at + k * sps + j;
        if (i >= n || x[i] != x[at + k * sps])
          return 0;
      }
  return 1;
}

/* Source 1's noiseless stream of `nsym` symbols: its samples (heap, `*n`
   of them), each symbol's value in `syms`, symbol 0's center `*eye` and
   the symbol period `*per`, both in its own samples. `flip`, when
   non-NULL, multiplies symbol k by flip[k]. NULL when refused. */
static inline float _Complex *
rs_stimulus (int source, size_t sps, uint32_t seed, size_t nsym,
             const int8_t *flip, int8_t *syms, size_t *n, double *eye,
             double *per)
{
  if (source != 1)
    return NULL;
  dp_wfm_synth_state_t *w
      = dp_wfm_synth_create (WFM_SYNTH_BPSK, 1.0, 0.0, WFM_SYNTH_SNR_CLEAN, 0,
                             seed, (int)sps, 15, 0, 0, 0.0);
  size_t          m = nsym * sps;
  float _Complex *x = w ? (float _Complex *)malloc (m * sizeof *x) : NULL;
  if (x)
    dp_wfm_synth_steps (w, x, m);
  dp_wfm_synth_destroy (w);
  if (!x || !rs_held_on_grid (x, m, sps, 0, nsym))
    {
      free (x);
      return NULL;
    }
  for (size_t k = 0; k < nsym; k++)
    {
      syms[k] = crealf (x[k * sps]) < 0.0f ? -1 : 1;
      if (flip)
        {
          syms[k] = (int8_t)(syms[k] * flip[k]);
          for (size_t j = 0; j < sps; j++)
            x[k * sps + j] *= (float)flip[k];
        }
    }
  *eye = 0.5 * ((double)sps - 1.0);
  *per = (double)sps;
  *n   = m;
  return x;
}

/* The clean stream's average energy over symbols 0 .. `last`, and each
   symbol's in `es` when non-NULL (`nsym` of them). A sample belongs to the
   symbol whose center is nearest, so zeros and start-up are in none. */
static inline double
rs_clean_energy (const float _Complex *x, size_t n, double eye, double per,
                 size_t nsym, size_t last, double *es)
{
  double sum = 0.0;
  for (size_t k = 0; es && k < nsym; k++)
    es[k] = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double kk = floor (((double)i - eye) / per + 0.5);
      if (kk < 0.0 || kk >= (double)nsym)
        continue;
      const double p = (double)(crealf (x[i]) * crealf (x[i])
                                + cimagf (x[i]) * cimagf (x[i]));
      if (kk <= (double)last)
        sum += p;
      if (es)
        es[(size_t)kk] += p;
    }
  return sum / (double)(last + 1u);
}

/* What a run records, each pointer optional except `e`. */
typedef struct
{
  double        *e;          /* timing error, symbols, unwrapped             */
  double        *ted;        /* the detector's normalized output             */
  double        *lstat;      /* the last lock decision's statistic           */
  unsigned char *lflag;      /* the lock flag                                */
  long           locked_at;  /* first declaration, -1 none              */
  long           handoff_at; /* first closed-loop symbol after a seed   */
  double         handoff;    /* its error from its whole symbol         */
  /* Every transmitted symbol (+-1), the run's `want + 40` of them, as
     sent: what an error counter that finds its own alignment takes as its
     truth. */
  signed char *sent;
  /* Each emitted symbol: where it is read against symbol 0's eye, in
     symbols, not wrapped; the transmitted symbol it reads (that place
     rounded); the decision, the sign of its real part; the transmitted
     value there (+-1, 0 outside the record); the lifecycle state and
     `valid` after it. */
  double        *pos;
  long          *sym;
  signed char   *dec;
  signed char   *truth;
  unsigned char *state;
  unsigned char *valid;
  double         esn0_db; /* delivered: the signal's energy a symbol over
                             the noise's power a sample, NAN noiseless   */
  /* The largest |control| of the inputs since the last symbol, this one's
     included: what the readout's rate was, NAN if any was. */
  double *ctrl;
  /* Optional (NULL: not recorded): the loop filter's output at each emitted
     symbol, signed, as a fraction of the terminal stage's rate in ppm
     (`loop.ctrl / loop.term_rate * 1e6`, the proportional-plus-integral
     output scaled the way the loop applies it). After the input that emitted
     the symbol has been stepped. A caller that does not ask leaves it
     NULL: every record is zero-initialized by its owner. */
  double *ctrl_now;
  /* Source 2, both from the clean stream: each transmitted symbol's energy
     (its `want + 40` symbols), and symbols 0 .. `last`'s average, which
     set the noise. A symbol's energy is over the samples nearest its
     center. At a fractional sps their count changes from symbol to symbol,
     so compare averages of many. */
  double *es;
  double  es_avg;
  /* Read after EVERY input, so a loss and return between two symbols is
     in them, which `state` and `valid` can't show (rs_watch()). */
  long valid_in; /* inputs taken when first valid, -1 never               */
  long lost_in;  /* inputs after that one at which it wasn't valid        */
  long flips;    /* lock-flag changes, over the whole run                 */
} rs_rec_t;

/* One input's valid flag, `taken` inputs in. Valid is TRACKING, no seed
   pending and locked, so leaving TRACKING is a loss here too. */
static inline void
rs_watch (rs_rec_t *o, long taken, int valid)
{
  if (o->valid_in >= 0)
    o->lost_in += !valid;
  else if (valid)
    o->valid_in = taken;
}

/* Where the next on-time output is read, on the input's timeline, and in
   `ahead` how many outputs come before it. Call it BEFORE ratesync_step():
   it is the returned symbol's when that step returns one, whether the
   symbol is the first output of that input or the fourth.

   dp_ratesync_next_read() is the next output's, whose interval the stage
   has already set. Each one after it takes the control this input is given,
   which is one value for all of them (ratesync_step_ted()), held at the
   converter's limit. `test_ratesync_readout.c` holds it against a slow
   tone's phase, for a symbol that is each of the four. */
static inline double
rs_strobe_read (const dp_ratesync_state_t *s, size_t *ahead)
{
  const ratesync_loop_t *l = &s->loop;
  const double rate = fmin (l->term_rate + l->ctrl, s->mf->ctrl_rate_max);
  *ahead            = (l->m - l->out_count % l->m) % l->m;
  return dp_ratesync_next_read (s) + (double)*ahead * (s->decim / rate);
}

/* One run: the timing error of the first `want` symbols against the
   stimulus' eye (dp_tx_center(), a rectangle being sample-and-hold,
   doppler#3473), read where the terminal stage reads each on-time output
   (dp_ratesync_next_read()). Returns 1 when all were emitted, 0 otherwise
   (and for a noisy root-raised cosine, whose Es this harness does not
   state: refused, not guessed). */
static inline int
rs_run (const rs_run_t *r, size_t want, rs_rec_t *o)
{
  o->locked_at  = -1;
  o->handoff_at = -1;
  o->handoff    = NAN;
  o->esn0_db    = NAN;
  o->valid_in   = -1;
  o->lost_in    = 0;
  o->flips      = 0;
  o->es_avg     = NAN;
  if (r->noisy && r->pulse != RATESYNC_PULSE_IANDD)
    return 0;
  if (r->noise_only && !r->noisy)
    return 0;
  const int front = r->source == 2;
  if (front
      && (!r->make || r->pulse != RATESYNC_PULSE_IANDD || r->tau != 0.0
          || r->noise_only || !r->front_d || r->front_u < 2u * r->front_d
          || r->front_o >= r->front_d || r->pad > 7u
          || r->sps != (double)r->front_u / (double)r->front_d
          || r->last >= want))
    return 0;
  if (r->source && !front
      && (r->source != 1 || r->pulse != RATESYNC_PULSE_IANDD || r->tau != 0.0
          || r->sps != floor (r->sps) || r->sps < 2.0))
    return 0;
  const uint64_t noise_seed
      = r->noise_seed ? r->noise_seed : r->indep ^ 0x9e3779b97f4a7c15ull;
  if (r->noisy && r->indep && rs_seeds_overlap (r->indep, noise_seed))
    return 0;
  dp_tx_cfg_t c = dp_tx_defaults ();
  c.sps         = r->sps;
  c.beta        = 0.35;
  c.span        = 8;
  c.tau         = r->tau;
  c.seed        = r->seed;
  c.nsym        = want + 40u;
  if (r->pulse == RATESYNC_PULSE_IANDD)
    c.pulse = DP_TX_NRZ;
  double          eye  = dp_tx_center (&c, 0);
  size_t          n    = 0;
  int8_t         *syms = (int8_t *)malloc (c.nsym);
  float _Complex *x    = NULL;
  double  symper = r->sps; /* the symbol period in the stream's samples */
  int8_t *pflip  = NULL;
  if (syms && r->source && r->indep)
    {
      /* the signs, drawn as the old path draws them, applied before the
         channel */
      dp_awgn_state_t *g = dp_awgn_create (r->indep, 1.0f);
      float _Complex v[64];
      size_t kdone = 0;
      pflip        = (int8_t *)malloc (c.nsym);
      while (g && pflip && kdone < c.nsym)
        {
          size_t got = dp_awgn_generate (g, 64, v, 64);
          for (size_t k = 0; k < got && kdone < c.nsym; k++)
            pflip[kdone++] = crealf (v[k]) < 0.0f ? -1 : 1;
        }
      dp_awgn_destroy (g);
    }
  if (syms && front && pflip)
    {
      memcpy (syms, pflip, c.nsym * sizeof *syms);
      x = r->make (r, c.nsym, syms, &n, &eye, &symper);
      if (x)
        o->es_avg
            = rs_clean_energy (x, n, eye, symper, c.nsym, r->last, o->es);
    }
  else if (syms && r->source && !front)
    x = rs_stimulus (r->source, (size_t)r->sps, r->seed, c.nsym, pflip, syms,
                     &n, &eye, &symper);
  else if (syms && !r->source)
    x = dp_tx_make (&c, syms, &n);
  free (pflip);
  int ok = x != NULL;
  if (ok && r->indep && !r->source)
    {
      /* each symbol's span of samples, from the eye: NRZ is the symbol's
         value over it, which is checked, so a layout this misreads fails
         the run rather than mixing two symbols' signs */
      dp_awgn_state_t *g = dp_awgn_create (r->indep, 1.0f);
      float _Complex v[64];
      size_t  kdone = 0;
      int8_t *flip  = (int8_t *)malloc (c.nsym);
      ok            = g && flip && r->pulse == RATESYNC_PULSE_IANDD;
      while (ok && kdone < c.nsym)
        {
          size_t got = dp_awgn_generate (g, 64, v, 64);
          for (size_t k = 0; k < got && kdone < c.nsym; k++)
            flip[kdone++] = crealf (v[k]) < 0.0f ? -1 : 1;
        }
      for (size_t i = 0; ok && i < n; i++)
        {
          const double kk = floor (((double)i - eye) / r->sps + 0.5);
          if (kk < 0.0 || kk >= (double)c.nsym)
            continue;
          const size_t k = (size_t)kk;
          if (crealf (x[i]) != 0.0f && crealf (x[i]) != (float)syms[k])
            ok = 0;
          x[i] *= (float)flip[k];
        }
      for (size_t k = 0; ok && k < c.nsym; k++)
        syms[k] = (int8_t)(syms[k] * flip[k]);
      free (flip);
      dp_awgn_destroy (g);
    }
  if (ok && r->noisy)
    {
      /* complex AWGN at the stated Es/N0: a unit-amplitude NRZ symbol
         carries energy sps in input samples, so sigma^2 = sps / gamma is
         the noise power a sample. Source 2's rectangle carries less, by
         where its edges fall: its own clean average sets it */
      const double sigma = sqrt ((front ? o->es_avg : r->sps)
                                 / pow (10.0, r->esn0_db / 10.0));
      /* the delivered Es/N0, from what is added: the signal's energy over
         its symbols, the noise's power a sample */
      double es = 0.0, pn = 0.0;
      for (size_t i = 0; i < n; i++)
        {
          if (r->noise_only)
            x[i] = 0.0f;
          es += (double)(crealf (x[i]) * crealf (x[i])
                         + cimagf (x[i]) * cimagf (x[i]));
        }
      es = front ? o->es_avg : es / (double)c.nsym;
      if (r->indep)
        {
          /* dp_awgn's amplitude is per component: power 2 a^2 */
          dp_awgn_state_t *g
              = dp_awgn_create (noise_seed, (float)(sigma / sqrt (2.0)));
          ok = g != NULL;
          float _Complex v[256];
          for (size_t i = 0; ok && i < n; i += 256)
            {
              size_t want_n = n - i < 256 ? n - i : 256;
              size_t got    = dp_awgn_generate (g, want_n, v, 256);
              for (size_t k = 0; k < got; k++)
                {
                  x[i + k] += v[k];
                  pn += (double)(crealf (v[k]) * crealf (v[k])
                                 + cimagf (v[k]) * cimagf (v[k]));
                }
            }
          dp_awgn_destroy (g);
        }
      else
        {
          /* the suite's convention: noise stream seed ^ 0x9e3779b9 */
          uint32_t nst = r->seed ^ 0x9e3779b9u;
          for (size_t i = 0; i < n; i++)
            {
              const float _Complex v = (float)sigma * dp_cgauss (&nst);
              x[i] += v;
              pn += (double)(crealf (v) * crealf (v)
                             + cimagf (v) * cimagf (v));
            }
        }
      pn /= (double)n;
      o->esn0_db = 10.0 * log10 (es / pn);
    }
  dp_ratesync_state_t *s = NULL;
  if (ok && r->reuse)
    {
      s = r->reuse;
      dp_ratesync_reset (s);
    }
  else if (ok)
    s = dp_ratesync_create (r->sps, r->pulse, c.beta, c.span, r->m, 1024,
                            r->bn, r->zeta > 0.0 ? r->zeta : 0.707,
                            r->detector);
  double deriv_scale = 0.0;
  if (s && r->handover)
    {
      deriv_scale       = s->loop.ted_scale;
      s->loop.ted       = RATESYNC_TED_GARDNER;
      s->loop.ted_scale = 1.0
                          / dp_symsync_ted_slope (RATESYNC_TED_GARDNER,
                                                  r->pulse, c.beta, c.span);
    }
  /* the seed places the loop at any fraction (the stimulus moves only by
     whole samples); otherwise RateSync's own start */
  if (s && r->seeded)
    (void)dp_ratesync_seed (s, eye + r->start * r->sps, r->seed_rate);
  if (s && r->acq_symbols)
    (void)dp_ratesync_configure_acquisition (s, r->acq_symbols,
                                             r->acq_quality);
  size_t ne   = 0;
  double cmax = 0.0;
  int    flag = s ? (int)s->loop.lock.locked : 0;
  for (size_t i = 0; s && i < n && ne < want; i++)
    {
      /* not fmax(), which drops a NAN */
      if (!(fabs (s->loop.ctrl) <= cmax))
        cmax = isnan (cmax) ? cmax : fabs (s->loop.ctrl);
      size_t       ahead;
      const double at = rs_strobe_read (s, &ahead);
      float _Complex y;
      const int got = ratesync_step (s, x[i], &y);
      rs_watch (o, (long)i + 1, dp_ratesync_get_valid (s));
      o->flips += flag != (int)s->loop.lock.locked;
      flag = (int)s->loop.lock.locked;
      if (got)
        {
          if (o->ctrl)
            o->ctrl[ne] = cmax;
          if (o->ctrl_now)
            o->ctrl_now[ne] = s->loop.ctrl / s->loop.term_rate * 1e6;
          cmax               = 0.0;
          double       d     = (at - eye) / symper;
          const double place = d;
          d -= floor (d + 0.5);
          if (o->pos)
            o->pos[ne] = place;
          {
            const double kk = floor (place + 0.5);
            if (o->sym)
              o->sym[ne] = (long)kk;
            if (o->truth)
              o->truth[ne] = (kk >= 0.0 && kk < (double)c.nsym)
                                 ? (signed char)syms[(size_t)kk]
                                 : 0;
          }
          if (o->dec)
            o->dec[ne] = crealf (y) < 0.0f ? -1 : 1;
          if (o->state)
            o->state[ne] = (unsigned char)s->loop.state;
          if (o->valid)
            o->valid[ne] = (unsigned char)dp_ratesync_get_valid (s);
          if (ne)
            d -= floor (d - o->e[ne - 1] + 0.5);
          if (o->ted)
            o->ted[ne] = dp_ratesync_get_timing_error (s);
          if (o->lstat)
            o->lstat[ne] = s->loop.lock_stat;
          if (o->lflag)
            o->lflag[ne] = (unsigned char)s->loop.lock.locked;
          if (o->locked_at < 0 && s->loop.lock.locked)
            o->locked_at = (long)ne;
          if (r->handover == 1 && s->loop.ted == RATESYNC_TED_GARDNER
              && s->loop.lock.locked)
            {
              s->loop.ted       = RATESYNC_TED_DERIVATIVE;
              s->loop.ted_scale = deriv_scale;
            }
          if (o->handoff_at < 0 && s->loop.state == RATESYNC_TRACKING
              && !s->loop.seed_left && (r->acq_symbols || r->seeded))
            {
              o->handoff    = d - floor (d + 0.5);
              o->handoff_at = (long)ne;
            }
          o->e[ne++] = d;
        }
    }
  if (o->sent && syms)
    memcpy (o->sent, syms, c.nsym);
  free (x);
  free (syms);
  if (!r->reuse)
    dp_ratesync_destroy (s);
  return ok && ne == want;
}

/* rs_run() noiseless from RateSync's own start, with a stated detector. */
static inline int
rs_settle_run_ted (int pulse, double sps, size_t m, double bn, double tau,
                   uint32_t seed, size_t want, double *e, double *ted,
                   int detector)
{
  rs_run_t r = { 0 };
  r.pulse    = pulse;
  r.sps      = sps;
  r.m        = m;
  r.bn       = bn;
  r.tau      = tau;
  r.seed     = seed;
  r.detector = detector;
  rs_rec_t o = { 0 };
  o.e        = e;
  o.ted      = ted;
  return rs_run (&r, want, &o);
}

/* rs_settle_run_ted() on Gardner, the detector the settle figure is
   stated for. */
static inline int
rs_settle_run (int pulse, double sps, size_t m, double bn, double tau,
               uint32_t seed, size_t want, double *e, double *ted)
{
  return rs_settle_run_ted (pulse, sps, m, bn, tau, seed, want, e, ted,
                            RATESYNC_TED_GARDNER);
}

typedef struct
{
  double start; /* mean error at symbol 0, from where it ends       */
  double worst; /* largest |mean residual| in [from, RS_SETTLE_END) */
  int    from;  /* ceil(settle_time) of an object at the defaults   */
  int    over;  /* symbols there over 2% of the start + K se        */
} rs_settle_t;

/* `seeds` data patterns at one offset, the loop at `bn`; `from` is read
   from an object at the default bn, which is the figure under test.
   Returns 1, or 0 when a run came up short. */
static inline int
rs_settle_measure (int pulse, double sps, size_t m, double tau, int seeds,
                   rs_settle_t *r)
{
  static double e[RS_SETTLE_N], sum[RS_SETTLE_N], sq[RS_SETTLE_N];
  memset (sum, 0, sizeof sum);
  memset (sq, 0, sizeof sq);
  dp_ratesync_state_t *s = dp_ratesync_create (
      sps, pulse, 0.35, 8, m, 1024, 0.01, 0.707, RATESYNC_TED_GARDNER);
  if (!s)
    return 0;
  r->from = (int)ceil (dp_ratesync_get_settle_time (s));
  dp_ratesync_destroy (s);
  for (int k = 0; k < seeds; k++)
    {
      if (!rs_settle_run (pulse, sps, m, 0.01, tau, 7u + 31u * (uint32_t)k,
                          RS_SETTLE_N, e, NULL))
        return 0;
      /* each run against where it ends itself, so the noise of that
         reference is in the standard error; this also takes out a run that
         settled a whole symbol over */
      double end = 0.0;
      for (int n = RS_SETTLE_END; n < RS_SETTLE_N; n++)
        end += e[n] / RS_SETTLE_TAIL;
      for (int n = 0; n < RS_SETTLE_N; n++)
        {
          sum[n] += e[n] - end;
          sq[n] += (e[n] - end) * (e[n] - end);
        }
    }
  r->start = sum[0] / seeds;
  r->over  = 0;
  r->worst = 0.0;
  for (int n = r->from; n < RS_SETTLE_END; n++)
    {
      const double mean = sum[n] / seeds;
      const double se   = sqrt (fabs (sq[n] / seeds - mean * mean) / seeds);
      const double left = fabs (mean);
      r->over += left > 0.02 * fabs (r->start) + RS_SETTLE_K * se;
      if (left > r->worst)
        r->worst = left;
    }
  return 1;
}

/* rs_settle_measure() for a stated detector, from a seed: the loop is
   placed `start` symbols from the eye (dp_ratesync_seed()) rather than at
   RateSync's own start, so the start can be put inside the detector's
   linear range on a stimulus at a whole sps. The same measure, the same
   bound and the same `from`, read from an object of that detector at the
   defaults. `obj` non-NULL is that object, built as this would build it
   and left reset by its caller, run and kept; NULL builds one. `from`
   above 0 is where the bound starts instead of ceil(settle_time), for a
   loop whose own settle time is the thing under test. Returns 1, or 0 when
   a run came up short or the settle time isn't finite. */
static inline int
rs_settle_measure_seeded (int pulse, double sps, size_t m, double start,
                          int detector, int seeds, dp_ratesync_state_t *obj,
                          int from, rs_settle_t *r)
{
  static double e[RS_SETTLE_N], sum[RS_SETTLE_N], sq[RS_SETTLE_N];
  memset (sum, 0, sizeof sum);
  memset (sq, 0, sizeof sq);
  dp_ratesync_state_t *s
      = obj ? obj
            : dp_ratesync_create (sps, pulse, 0.35, 8, m, 1024, 0.01, 0.707,
                                  detector);
  if (!s)
    return 0;
  const double st = dp_ratesync_get_settle_time (s);
  if (from <= 0 && !(st < (double)RS_SETTLE_END))
    {
      if (!obj)
        dp_ratesync_destroy (s);
      return 0;
    }
  r->from = from > 0 ? from : (int)ceil (st);
  int ok  = 1;
  for (int k = 0; ok && k < seeds; k++)
    {
      rs_run_t q = { 0 };
      q.reuse    = s;
      q.pulse    = pulse;
      q.sps      = sps;
      q.m        = m;
      q.bn       = 0.01;
      q.seed     = 7u + 31u * (uint32_t)k;
      q.detector = detector;
      q.seeded   = 1;
      q.start    = start;
      rs_rec_t o = { 0 };
      o.e        = e;
      if (!rs_run (&q, RS_SETTLE_N, &o))
        {
          ok = 0;
          break;
        }
      double end = 0.0;
      for (int n = RS_SETTLE_END; n < RS_SETTLE_N; n++)
        end += e[n] / RS_SETTLE_TAIL;
      for (int n = 0; n < RS_SETTLE_N; n++)
        {
          sum[n] += e[n] - end;
          sq[n] += (e[n] - end) * (e[n] - end);
        }
    }
  if (!obj)
    dp_ratesync_destroy (s);
  if (!ok)
    return 0;
  r->start = sum[0] / seeds;
  r->over  = 0;
  r->worst = 0.0;
  for (int n = r->from; n < RS_SETTLE_END; n++)
    {
      const double mean = sum[n] / seeds;
      const double se   = sqrt (fabs (sq[n] / seeds - mean * mean) / seeds);
      const double left = fabs (mean);
      r->over += left > 0.02 * fabs (r->start) + RS_SETTLE_K * se;
      if (left > r->worst)
        r->worst = left;
    }
  return 1;
}

#endif /* RATESYNC_SETTLE_TEST_H */
