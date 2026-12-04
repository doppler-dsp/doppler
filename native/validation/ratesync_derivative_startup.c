/**
 * @file ratesync_derivative_startup.c
 * @brief Where RateSync's derivative-bank detector ends up from a start
 *        anywhere in the symbol, against Gardner on the same streams, and
 *        with the feedforward estimator seeding it (doppler#3491).
 *
 * DEVELOPMENT RUNS, not certification: the seeds here are development
 * seeds and must never be reused by a validation plan. Everything printed
 * regenerates from the commit with
 *
 *     build/native/validation/validate_ratesync_derivative_startup
 *
 * The stimulus is the settle harness's (ratesync_settle_test.h): BPSK NRZ
 * at sps 8, whole-sample edges, complex AWGN at the stated Es/N0, the
 * timing error of each emitted symbol against truth. It is not the async
 * receiver's input.
 *
 * Each run is labeled from its whole path, never from one end average:
 *   eye       settled at the eye (its end within 0.1 of a whole symbol)
 *   away      settled away from the eye (stable there to the end)
 *   returned  dwelt 1000 symbols or more away from the eye, then settled
 *             at it
 *   moving    still moving at the record's end: not finished, its time
 *             only known to be longer than the record
 * read on the path's 256-symbol running mean, with, for each, the symbol
 * from which that mean stayed within 0.1 of where it ends ("settled
 * from"), the first lock declaration and the error there,
 * and whether it moved a whole symbol after that declaration. No time limit
 * for start-up is set here; times are reported, not judged.
 *
 * Starts of one stream whose last symbol's error is bit-identical are
 * reported as one path ("distinct paths"); that compares position, not the
 * loop's full state (control, filter, lock averages), so they are paths
 * that read the same, not proven merged. The per-start rows are printed
 * too. A stream is the trial: affected streams and distinct paths are
 * counted apart and never added.
 *
 * Usage:  validate_ratesync_derivative_startup
 *             [sweep|handover|seeded|trace]
 */
#include "ratesync/ratesync_settle_test.h"

#include <stdio.h>
#include <string.h>

#define NMAX 20000

static double        e[NMAX];
static unsigned char fl[NMAX];

/* One run of the stimulus at sps 8, m 8, bn 0.005: the record into e/fl. */
static int
run8 (uint32_t seed, int det, int noisy, double esn0, int seeded, double start,
      size_t acq, int handover, uint64_t indep, size_t n, rs_rec_t *o)
{
  rs_run_t r    = { 0 };
  r.pulse       = RATESYNC_PULSE_IANDD;
  r.sps         = 8.0;
  r.m           = 8;
  r.bn          = 0.005;
  r.seed        = seed;
  r.detector    = det;
  r.noisy       = noisy;
  r.esn0_db     = esn0;
  r.seeded      = seeded;
  r.start       = start;
  r.acq_symbols = acq;
  r.acq_quality = 0.05;
  r.handover    = handover;
  r.indep       = indep;
  memset (o, 0, sizeof *o);
  o->e     = e;
  o->lflag = fl;
  return rs_run (&r, n, o);
}

typedef struct
{
  const char *label;
  double      end;      /* the end's offset from its whole symbol      */
  double      whole;    /* the whole symbol it ends on, from the start  */
  int         settled;  /* stayed within 0.08 of the end from here      */
  long        lock;     /* first declaration, -1 none                   */
  double      lock_err; /* the error there, from its whole symbol       */
  int         moved;    /* a whole-symbol move after the declaration    */
  double      last;     /* the last symbol's error: merges trajectories */
} outcome_t;

/* The path's running mean over RS_SMOOTH symbols, centered: the noise's
   own excursions (0.04 rms at 4 dB) would otherwise read as motion. */
#define RS_SMOOTH 256
static double sm[NMAX];

static outcome_t
classify (size_t n, long lock)
{
  outcome_t o;
  double    acc = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      acc += e[i];
      if (i >= RS_SMOOTH)
        acc -= e[i - RS_SMOOTH];
      if (i + 1 >= RS_SMOOTH)
        sm[i + 1 - RS_SMOOTH / 2 - 1] = acc / RS_SMOOTH;
    }
  for (size_t i = 0; i < RS_SMOOTH / 2; i++)
    sm[i] = sm[RS_SMOOTH / 2];
  for (size_t i = n - RS_SMOOTH / 2; i < n; i++)
    sm[i] = sm[n - RS_SMOOTH / 2 - 1];
  double end = 0.0;
  for (size_t i = n - 2000; i < n; i++)
    end += e[i] / 2000.0;
  o.whole   = floor (end + 0.5);
  o.end     = end - o.whole;
  o.settled = 0;
  for (size_t i = n; i-- > 0;)
    if (fabs (sm[i] - end) > 0.1)
      {
        o.settled = (int)i + 1;
        break;
      }
  /* a dwell away: the running mean 1000 symbols in a row more than 0.1
     from every whole symbol, before the settle */
  int run = 0, dwelt = 0;
  for (int i = 0; i < o.settled; i++)
    {
      const double off = sm[i] - floor (sm[i] + 0.5);
      run              = fabs (off) > 0.1 ? run + 1 : 0;
      dwelt |= run >= 1000;
    }
  if ((size_t)o.settled > n - 2000)
    o.label = "moving";
  else if (fabs (o.end) > 0.1)
    o.label = "away";
  else if (dwelt)
    o.label = "returned";
  else
    o.label = "eye";
  o.lock     = lock;
  o.lock_err = NAN;
  o.moved    = 0;
  if (lock >= 0)
    {
      o.lock_err = e[lock] - floor (e[lock] + 0.5);
      o.moved    = floor (e[lock] + 0.5) != o.whole;
    }
  o.last = e[n - 1];
  return o;
}

static void
print_outcome (const char *tag, const outcome_t *o)
{
  printf ("%s %-8s end %+.3f (symbol %+.0f), settled from %5d, ", tag,
          o->label, o->end, o->whole, o->settled);
  if (o->lock >= 0)
    printf ("lock %5ld at %+.3f%s\n", o->lock, o->lock_err,
            o->moved ? ", MOVED a symbol after" : "");
  else
    printf ("never declared\n");
}

/* Starts across the whole symbol, seeded (dp_ratesync_seed()), both
   detectors on the same streams. */
static void
sweep (double esn0, int seeds, size_t n)
{
  const char *name[3] = { "gardner", "", "derivative" };
  for (int det = 0; det <= 2; det += 2)
    {
      int bad_streams = 0, outcomes = 0;
      printf ("== %s, rect sps 8 m 8, bn 0.005, Es/N0 %g dB, %d streams "
              "x 50 starts, %zu symbols\n",
              name[det], esn0, seeds, n);
      for (int si = 0; si < seeds; si++)
        {
          const uint32_t seed = 1001u + 31u * (uint32_t)si;
          double         lasts[50];
          int            nl = 0, bad = 0;
          for (int k = -49; k <= 49; k += 2)
            {
              rs_rec_t rec;
              run8 (seed, det, isfinite (esn0), esn0, 1, k / 100.0, 0, 0, 0, n,
                    &rec);
              outcome_t o = classify (n, rec.locked_at);
              char      tag[64];
              snprintf (tag, sizeof tag, "  seed %u start %+.2f:", seed,
                        k / 100.0);
              print_outcome (tag, &o);
              bad += strcmp (o.label, "eye") != 0 || o.moved;
              int seen = 0;
              for (int j = 0; j < nl; j++)
                seen |= lasts[j] == o.last;
              if (!seen)
                lasts[nl++] = o.last;
            }
          printf ("  seed %u: %d distinct paths (by position), %d starts not "
                  "'eye'\n",
                  seed, nl, bad);
          outcomes += nl;
          bad_streams += bad > 0;
        }
      printf ("  %s: %d of %d streams with a start not 'eye'; %d distinct "
              "paths over all streams\n",
              name[det], bad_streams, seeds, outcomes);
    }
}

/* Gardner on the derivative's arms (RC_ARM_SYMBOL): alone (`mode` 2), and
   handing over to the derivative in place at its first lock declaration
   (`mode` 1), on the start sweep's streams and starts. The error at the
   declaration is where Gardner is at the switch. */
static void
handover (double esn0, int seeds, size_t n, int mode)
{
  int bad_streams = 0;
  printf ("== %s, rect sps 8 m 8 on RC_ARM_SYMBOL, bn 0.005, Es/N0 %g dB, "
          "%d streams x 50 starts, %zu symbols\n",
          mode == 1 ? "gardner -> derivative at first lock" : "gardner alone",
          esn0, seeds, n);
  for (int si = 0; si < seeds; si++)
    {
      const uint32_t seed = 1001u + 31u * (uint32_t)si;
      int            bad  = 0;
      for (int k = -49; k <= 49; k += 2)
        {
          rs_rec_t rec;
          run8 (seed, RATESYNC_TED_DERIVATIVE, isfinite (esn0), esn0, 1,
                k / 100.0, 0, mode, 0, n, &rec);
          outcome_t o = classify (n, rec.locked_at);
          char      tag[64];
          snprintf (tag, sizeof tag, "  seed %u start %+.2f:", seed,
                    k / 100.0);
          print_outcome (tag, &o);
          bad += strcmp (o.label, "eye") != 0 || o.moved;
        }
      printf ("  seed %u: %d starts not 'eye'\n", seed, bad);
      bad_streams += bad > 0;
    }
  printf ("  %d of %d streams with a start not 'eye'\n", bad_streams, seeds);
}

/* The built-in acquisition seeding the loop: one start, one stream a
   trial, fresh seeds. The three block lengths reuse the same streams. */
static void
seeded (double esn0, int streams, size_t n, uint64_t indep)
{
  const size_t blocks[3] = { 64, 128, 256 };
  for (int b = 0; b < 3; b++)
    for (int det = 0; det <= 2; det += 2)
      {
        int    nohand = 0, notlab = 0, moved = 0, nolock = 0;
        long   hmax = 0, lmax = 0, smax = 0;
        double hsum = 0, hworst = 0;
        for (int si = 0; si < streams; si++)
          {
            rs_rec_t rec;
            run8 (5001u + 31u * (uint32_t)si, det, 1, esn0, 1, 0.45, blocks[b],
                  0, indep ? indep + (uint64_t)si : 0, n, &rec);
            const long   lk = rec.locked_at, ha = rec.handoff_at;
            const double ho = rec.handoff;
            outcome_t    o  = classify (n, lk);
            if (strcmp (o.label, "eye") != 0)
              {
                notlab++;
                char tag[64];
                snprintf (tag, sizeof tag,
                          "  stream %u:", 5001u + 31u * (uint32_t)si);
                print_outcome (tag, &o);
              }
            moved += o.moved;
            nolock += lk < 0;
            if (lk > lmax)
              lmax = lk;
            if (o.settled > smax)
              smax = o.settled;
            if (ha < 0)
              {
                nohand++;
                continue;
              }
            hsum += (double)ha;
            if (ha > hmax)
              hmax = ha;
            if (fabs (ho) > hworst)
              hworst = fabs (ho);
          }
        printf ("%-10s Es/N0 %g, block %3zu, %d streams: no hand-off %d; "
                "hand-off at symbol mean %.0f max %ld, |error| max %.3f; "
                "not 'eye' %d; never declared %d; first lock max %ld; "
                "settled from max %ld; moved a symbol after lock %d\n",
                det ? "derivative" : "gardner", esn0, blocks[b], streams,
                nohand, hsum / (streams - nohand), hmax, hworst, notlab,
                nolock, lmax, smax, moved);
      }
}

/* The three trajectories the 4 dB sweep found away from the eye, to the
   20000-symbol limit set before it was run; up to 8000 each matches its
   sweep run exactly (the stimulus and noise are drawn in order). */
static void
trace (void)
{
  const uint32_t seeds[3]  = { 1001u, 1125u, 1125u };
  const double   starts[3] = { -0.43, -0.45, +0.41 };
  for (int r = 0; r < 3; r++)
    {
      rs_rec_t rec;
      run8 (seeds[r], RATESYNC_TED_DERIVATIVE, 1, 4.0, 1, starts[r], 0, 0, 0,
            NMAX, &rec);
      outcome_t o = classify (NMAX, rec.locked_at);
      char      tag[64];
      snprintf (tag, sizeof tag, "seed %u start %+.2f:", seeds[r], starts[r]);
      print_outcome (tag, &o);
      printf ("   position every 1000:");
      for (int i = 0; i < NMAX; i += 1000)
        printf (" %+.3f", e[i]);
      printf ("\n   lock flag changes:");
      for (int i = 1; i < NMAX; i++)
        if (fl[i] != fl[i - 1])
          printf (" %s at %d (%+.3f)", fl[i] ? "up" : "down", i, e[i]);
      printf ("\n");
    }
}

int
main (int argc, char **argv)
{
  const char *what = argc > 1 ? argv[1] : "all";
  if (!strcmp (what, "sweep") || !strcmp (what, "all"))
    {
      sweep (INFINITY, 2, 8000);
      sweep (4.0, 8, 8000);
      sweep (7.0, 4, 8000);
    }
  if (!strcmp (what, "handover") || !strcmp (what, "all"))
    for (int mode = 2; mode >= 1; mode--)
      {
        handover (INFINITY, 2, 8000, mode);
        handover (4.0, 8, 8000, mode);
        handover (7.0, 4, 8000, mode);
      }
  if (!strcmp (what, "seeded") || !strcmp (what, "all"))
    {
      /* the first set: dp_tx's one MLS and dp_cgauss, whose streams
         overlap across seeds (rs_run_t::indep), kept and labeled */
      printf ("== seeded, SHARED data sequence and 32-bit noise "
              "(streams overlap)\n");
      seeded (4.0, 1000, 9000, 0);
      /* independent data and noise, fresh seeds */
      printf ("== seeded, INDEPENDENT data and noise (xoshiro256++)\n");
      seeded (4.0, 1000, 9000, 0x5eed000100000000ull);
    }
  if (!strcmp (what, "trace") || !strcmp (what, "all"))
    trace ();
  return 0;
}
