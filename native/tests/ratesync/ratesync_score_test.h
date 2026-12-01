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
  const rs_score_t none = { -1, 0, 0, 0, 0, 0, 0, NAN, NAN, NAN };
  *o                    = none;
  size_t fv             = 0;
  while (fv < n && !r->valid[fv])
    fv++;
  if (fv == n)
    return 0;
  o->first_valid = (long)fv;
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

#endif /* RATESYNC_SCORE_TEST_H */
