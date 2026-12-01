/* ratesync_score_test.h -- one run's verdict, from what rs_run() recorded.
 *
 * rs_score() reads the record and nothing else: each output's place and
 * the transmitted symbol nearest it (rs_rec_t's `pos` and `sym`), and its
 * state and valid flag. It holds no signal and no loop, so every caller
 * scores a run the same way, and its checks are held on records built by
 * hand (test_ratesync_score.c).
 *
 * From the first valid output, output `fv + j` must read symbol
 * `sym[fv] + j`. Its timing error is its place less THAT symbol, never
 * less the nearest one: a slip reads as a symbol of error, not as none.
 * No mean is removed, so a steady offset is in the rms.
 *
 * What it can't see: anything the record doesn't hold. The state is
 * sampled once an output, so an exit and return between two outputs isn't
 * in it. A slip between the first valid output and the true symbol there
 * isn't either: `sym[fv]` is the place rounded, so a place more than half a
 * symbol wrong starts the count on the wrong symbol. `first` and `last`
 * hold that: the caller states which symbols the run must read.
 */
#ifndef RATESYNC_SCORE_TEST_H
#define RATESYNC_SCORE_TEST_H

#include "doppler/ratesync/ratesync_core.h"

#include <math.h>
#include <stddef.h>

/* What one run measured. Every count is over outputs from the first valid
   one to the end of the record. */
typedef struct
{
  long   first_valid; /* the first valid output, -1 none                  */
  long   slips;       /* outputs whose symbol isn't the last one's + 1    */
  long   lost;        /* outputs not TRACKING, or no longer valid         */
  long   whole;       /* the last output's symbol less the one due there  */
  long   missing;     /* symbols to `last` that no output read            */
  size_t n;           /* outputs in the timing error                      */
  double rms;         /* sqrt (mean e^2), symbols, its offset included    */
  double mean;        /* mean e: the steady offset                        */
  double worst;       /* max |e|                                          */
} rs_score_t;

/* Score `n` outputs. `settle` outputs after the first valid one are left
   out of the timing error, and out of nothing else. `last` is the last
   transmitted symbol the run must read. Returns 0, with nothing measured,
   when no output is valid or none is left to time. */
static inline int
rs_score (const double *pos, const long *sym, const unsigned char *state,
          const unsigned char *valid, size_t n, size_t settle, long last,
          rs_score_t *o)
{
  const rs_score_t none = { -1, 0, 0, 0, 0, 0, NAN, NAN, NAN };
  *o                    = none;
  size_t fv             = 0;
  while (fv < n && !valid[fv])
    fv++;
  if (fv == n)
    return 0;
  o->first_valid = (long)fv;
  double s = 0.0, ss = 0.0, worst = 0.0;
  long   top = sym[fv], read = 1;
  for (size_t i = fv; i < n; i++)
    {
      const long due = sym[fv] + (long)(i - fv);
      o->lost += state[i] != RATESYNC_TRACKING || !valid[i];
      if (i > fv)
        o->slips += sym[i] != sym[i - 1] + 1;
      /* symbols read, each once, up to `last` */
      if (i > fv && sym[i] > top)
        {
          top = sym[i];
          read += sym[i] <= last;
        }
      if (i - fv < settle)
        continue;
      const double e = pos[i] - (double)due;
      s += e;
      ss += e * e;
      worst = fmax (worst, fabs (e));
      o->n++;
    }
  o->whole   = sym[n - 1] - (sym[fv] + (long)(n - 1 - fv));
  o->missing = last - sym[fv] + 1 - read;
  if (!o->n)
    return 0;
  o->mean  = s / (double)o->n;
  o->rms   = sqrt (ss / (double)o->n);
  o->worst = worst;
  return 1;
}

/* What one run must do, apart from its timing error, which is judged over
   the runs: valid by output `by`, its first valid
   symbol the one due there (`first`, or any when negative), TRACKING and
   valid to the end, no slip, and every symbol to `last` read. The
   run then ends on the right symbol: `whole` is the sum of the slips'
   steps, so it is 0 when there are none, and is reported, not judged. */
static inline int
rs_score_held (const rs_score_t *o, const long *sym, long by, long first)
{
  return o->n && o->first_valid >= 0 && o->first_valid <= by
         && (first < 0 || sym[o->first_valid] == first) && !o->lost
         && !o->slips && !o->missing;
}

#endif /* RATESYNC_SCORE_TEST_H */
