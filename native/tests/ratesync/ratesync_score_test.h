/* ratesync_score_test.h -- one run's verdict, from what rs_run() recorded.
 *
 * rs_score() reads the record and nothing else, so every caller scores a
 * run the same way, and its checks are held on records built by hand
 * (test_ratesync_score.c).
 *
 * From the first valid output, output `fv + j` must read symbol
 * `sym[fv] + j`. Its timing error is its place less THAT symbol, never
 * less the nearest one: a slip reads as a symbol of error, not as none.
 * No mean is removed, so a steady offset is in the rms.
 *
 * What it can't see: anything the record doesn't hold. `sym[fv]` is the
 * place rounded, so a first valid place more than half a symbol wrong
 * starts the count on the wrong symbol; the caller's `first` holds that.
 * A place is only as good as the readout, which is held at the controls
 * test_ratesync_readout.c forces: `unknown` counts the timed symbols
 * whose control is outside the caller's range or wasn't recorded.
 */
#ifndef RATESYNC_SCORE_TEST_H
#define RATESYNC_SCORE_TEST_H

#include "ratesync/ratesync_settle_test.h"

/* What one run measured. The counts are from the first valid output to
   the end of the record, except `unknown`, over the timed ones alone. */
typedef struct
{
  long   first_valid; /* the first valid output, -1 none                  */
  long   slips;       /* outputs whose symbol isn't the last one's + 1    */
  long   lost;        /* outputs not TRACKING, or no longer valid         */
  long   whole;       /* the last output's symbol less the one due there  */
  long   missing;     /* symbols to `last` that no output read            */
  long   unknown;     /* timed outputs whose readout isn't held           */
  long   early;       /* before the first valid one, steps that aren't +1 */
  size_t n;           /* outputs in the timing error                      */
  double rms;         /* sqrt (mean e^2), symbols, its offset included    */
  double mean;        /* mean e: the steady offset                        */
  double worst;       /* max |e|                                          */
} rs_score_t;

/* Score the `n` outputs of `r`, whose `pos`, `sym`, `state` and `valid`
   must be set. `settle` outputs after the first valid one are left out of
   the timing error, and out of nothing else. `last` is the last
   transmitted symbol the run must read, `ctrl_max` the largest |control|
   the readout is held at. Returns 0, with no error measured, when no
   output is valid or none is left to time. */
static inline int
rs_score (const rs_rec_t *r, size_t n, size_t settle, long last,
          double ctrl_max, rs_score_t *o)
{
  const rs_score_t none = { -1, 0, 0, 0, 0, 0, 0, 0, NAN, NAN, NAN };
  *o                    = none;
  size_t fv             = 0;
  while (fv < n && !r->valid[fv])
    fv++;
  if (fv == n)
    return 0;
  o->first_valid = (long)fv;
  for (size_t i = 1; i <= fv; i++)
    o->early += r->sym[i] != r->sym[i - 1] + 1;
  double s = 0.0, ss = 0.0, worst = 0.0;
  long   top = r->sym[fv], read = 1;
  for (size_t i = fv; i < n; i++)
    {
      const long due = r->sym[fv] + (long)(i - fv);
      o->lost += r->state[i] != RATESYNC_TRACKING || !r->valid[i];
      if (i > fv)
        o->slips += r->sym[i] != r->sym[i - 1] + 1;
      /* symbols read, each once, up to `last` */
      if (i > fv && r->sym[i] > top)
        {
          top = r->sym[i];
          read += r->sym[i] <= last;
        }
      if (i - fv < settle)
        continue;
      const double e = r->pos[i] - (double)due;
      s += e;
      ss += e * e;
      worst = fmax (worst, fabs (e));
      /* a NAN control is unknown too */
      o->unknown += !r->ctrl || !(r->ctrl[i] <= ctrl_max);
      o->n++;
    }
  o->whole   = r->sym[n - 1] - (r->sym[fv] + (long)(n - 1 - fv));
  o->missing = last - r->sym[fv] + 1 - read;
  if (!o->n)
    return 0;
  o->mean  = s / (double)o->n;
  o->rms   = sqrt (ss / (double)o->n);
  o->worst = worst;
  return 1;
}

/* What one run must do, apart from its timing error, which is judged over
   the runs (and is undecided when `unknown` isn't 0): valid within
   `within` inputs, the first valid output's symbol the one due there
   (`first`, or any when negative), valid after every input from then on,
   TRACKING and valid at every output, no slip, and every symbol to `last`
   read. The run then ends on the right symbol: `whole` is the sum of the
   slips' steps, so it is 0 when there are none, and is reported, not
   judged. */
static inline int
rs_score_held (const rs_score_t *o, const rs_rec_t *r, long within, long first)
{
  return o->n && o->first_valid >= 0 && r->valid_in >= 0
         && r->valid_in <= within
         && (first < 0 || r->sym[o->first_valid] == first) && !r->lost_in
         && !o->lost && !o->slips && !o->missing;
}

/* The wrong decisions in the last `w` of `n` outputs, each against the
   symbol its place says it read. It doesn't use the places' own error: a
   readout a whole symbol out reads another symbol's data, and about half
   are wrong. -1 when there are fewer than `w`. */
static inline long
rs_end_errors (const rs_rec_t *r, size_t n, size_t w)
{
  long bad = 0;
  if (!w || n < w)
    return -1;
  for (size_t i = n - w; i < n; i++)
    bad += r->dec[i] != r->truth[i];
  return bad;
}

/* Whether the run ended on the symbol its place says: at most a quarter of
   the last `w` decisions wrong, between a wrong symbol's half and the
   received signal's few percent. */
static inline int
rs_end_held (const rs_rec_t *r, size_t n, size_t w)
{
  const long bad = rs_end_errors (r, n, w);
  return bad >= 0 && 4u * (size_t)bad <= w;
}

/* The scored symbols' clean energy, against the average that set the
   noise. Only reported or judged: nothing here moves the noise. */
typedef struct
{
  double avg;     /* the scored symbols' average                      */
  double lo, hi;  /* the least and most average of ten equal parts    */
  double diff_db; /* `avg` over the preset range's average            */
} rs_level_t;

/* Over transmitted symbols `from` .. `last`, whose energies are `r->es`.
   0 when there are fewer than ten. */
static inline int
rs_level (const rs_rec_t *r, long from, long last, rs_level_t *o)
{
  const rs_level_t none = { NAN, NAN, NAN, NAN };
  *o                    = none;
  if (!r->es || from < 0 || last - from + 1 < 10)
    return 0;
  const long n   = last - from + 1;
  double     sum = 0.0;
  for (int p = 0; p < 10; p++)
    {
      const long a = from + n * p / 10, b = from + n * (p + 1) / 10;
      double     part = 0.0;
      for (long k = a; k < b; k++)
        part += r->es[k];
      sum += part;
      part /= (double)(b - a);
      o->lo = p ? fmin (o->lo, part) : part;
      o->hi = p ? fmax (o->hi, part) : part;
    }
  o->avg     = sum / (double)n;
  o->diff_db = 10.0 * log10 (o->avg / r->es_avg);
  return 1;
}

/* The most the two averages may differ by, in dB, with at most `out` of
   the preset range's `n` symbols left out of the score. The preset average
   is the scored and left-out ones' together, so the two differ by the
   share left out times the difference of those averages; a rectangle's
   edge takes at most one sample's energy from a symbol, so that is at
   most 1 of at least `sps - 1`. */
static inline double
rs_level_tol_db (double out, double n, double sps)
{
  return 10.0 * log10 (1.0 + out / n / (sps - 1.0));
}

typedef enum
{
  RS_FAIL      = 0,
  RS_PASS      = 1,
  RS_UNDECIDED = 2
} rs_verdict_t;

/* The timing error over `n` signals, each one sample: its mean square
   error `ms`, offset included. `lo` and `hi` are the one-sided 95% bounds
   on the rms, from Student's t on the mean of `ms` (`t` is its 0.95
   quantile at n - 1). Symbols inside a signal are related, signals aren't.
   `b` is the most the truth and the readout can move an rms by (an error
   of at most b moves an rms by at most b). Undecided when any timed
   symbol's readout isn't held (`unknown`), or a value isn't finite. */
static inline rs_verdict_t
rs_verdict (const double *ms, size_t n, long unknown, double t, double b,
            double limit, double *rms, double *lo, double *hi)
{
  double m = 0.0, v = 0.0;
  *rms = *lo = *hi = NAN;
  if (n < 2)
    return RS_UNDECIDED;
  for (size_t i = 0; i < n; i++)
    m += ms[i] / (double)n;
  for (size_t i = 0; i < n; i++)
    v += (ms[i] - m) * (ms[i] - m) / (double)(n - 1u);
  const double h = t * sqrt (v / (double)n);
  *rms           = sqrt (m);
  *lo            = sqrt (fmax (m - h, 0.0));
  *hi            = sqrt (m + h);
  if (unknown || !isfinite (*hi) || !isfinite (*lo))
    return RS_UNDECIDED;
  return *hi + b <= limit ? RS_PASS : *lo - b > limit ? RS_FAIL : RS_UNDECIDED;
}

#endif /* RATESYNC_SCORE_TEST_H */
