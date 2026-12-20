/**
 * @file dft_matrix_certify.c
 * @brief Certification measurements for the matrix DFT object.
 *
 * Measures the claims of docs/design/matrix-dft.md against the long-double
 * direct sum in native/tests/dft_matrix/dft_matrix_oracle.h, and against the
 * stored phasors and kernel rows, read back through dft_matrix_private.h. Each
 * measurement is printed as a CSV block:
 *
 *     # name
 *     col,col,...
 *     row,row,...
 *
 * `src/doppler/dft/tests/validation/dft_matrix/validate.py` reads the blocks,
 * renders them, and asserts the limits. Nothing here decides what is
 * acceptable: every threshold is the design's own bound, computed below from
 * the formulas the design page states, and every row reports measured over
 * bound so the margin is visible.
 *
 * Run:
 *
 *     build/native/validation/validate_dft_matrix_certify --emit
 *     build/native/validation/validate_dft_matrix_certify --check --emit
 *
 * `--check` is the regression subset the report's harness call uses and CI
 * sees; the full run covers more geometries.
 *
 * `--max-side=N` skips every geometry whose Ly or Lx exceeds N, and the
 * environment block records N (0: no cap). The committed sweeps run with
 * `--max-side=512` (record.py's MAX_SIDE): a 1024 x 1024 unit takes hours on
 * aarch64.
 *
 * `--grid` measures nothing: it prints the geometry block's column names and
 * the key of every case the same flags would measure, and the report checks
 * each committed sweep against them.
 *
 * `--case-timeout=S` ends the run with status 3, naming the geometry case on
 * stderr, when one case takes longer than S seconds (default 1800; 0
 * disables). A stalled case then fails loudly instead of holding a sweep for
 * hours with no output.
 *
 * ## The bound (docs/design/matrix-dft.md, Decision 5 and "The phase lemma")
 *
 * Let u = 2^-53 (double), u_f = 2^-24 (float), S = JM_SIMD_WIDTH_F32, and
 * A = sum |x| (every phasor and kernel entry has modulus one, so A bounds
 * every stage's sum of magnitudes). For a section Ly x Lx into R x C bins,
 * the error of one output bin is at most
 *
 *     A [ (1 + c_x) (1 + c_y) - 1 ]
 *
 * the two stages composed as a product, so the second-order term is kept.
 * Each axis, of length L and K bins with centre fc and spacing df, gives
 *
 *     1 + c = (1 + mix) (1 + phasor) (1 + kernel) (1 + acc) (1 + final)
 *
 *     mix    = sqrt(5) u_f      a complex float multiply, x[n] a[n]
 *     phasor = 2 pi u (|fc| (L - 1) + 2)  + sqrt(2) u_f
 *                               the phase lemma, then cos and sin each
 *                               stored as float
 *     kernel = 8 pi u ((K - 1) / 2) |df| (L - 1)  + sqrt(2) u_f
 *                               the phase lemma at the largest offset and
 *                               sample, then the cos and sin rows each
 *                               stored as float
 *     acc    = sqrt(2) g_k,  g_k = k u_f / (1 - k u_f),
 *              k = floor(L / S) + S + (L mod S)
 *                               a bin is assembled from four real dots, each
 *                               part's error at most g_k sum |z| (by
 *                               Cauchy-Schwarz), so the modulus is at most
 *                               sqrt(2) g_k sum |z|; k is the most roundings
 *                               one term passes: its product, floor(L / S)
 *                               lane steps, at most S - 1 horizontal adds,
 *                               and L mod S scalar-tail adds
 *     final  = u_f + 2 u       the pair combine in double, then the float
 *                               store of the stage's output
 *
 * The phase lemma: every double operation rounds once, so a result differs
 * from its exact value by at most u times its magnitude. The kernel's
 * (2 pi) d df n is four roundings (4u|theta|, and |theta| <= 2 pi |d df| n);
 * the phasor's cyc = fc n contributes u |fc| n, the reduction cyc - rint(cyc)
 * is exact, and the 2 pi multiply two more.
 */
#include "dft_matrix/dft_matrix_oracle.h"
#include "dft_matrix_private.h"
#include "doppler/dft_matrix/dft_matrix_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_simd.h"
#include "doppler/dp_thread.h"
#include "doppler/fft2d/fft2d_core.h"
#include "dp_rng_test.h"

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#endif

/** Unit roundoff of double: the phase lemma's u. */
#define U_DBL ldexp (1.0, -53)
/** Unit roundoff of float storage: the output and the stored tables' u_f. */
#define U_STORE ((double)FLT_EPSILON / 2.0)

/** Value written to every guard slot before a call that must not touch them.
 */
#define GUARD_VAL 1234.5f
#define GUARD_LEN 8

static int g_check = 0;

/* --max-side=N: skip a geometry whose Ly or Lx exceeds N (0, the default,
 * skips none). The environment block prints it, so a capped sweep says it
 * was capped. */
static size_t g_max_side = 0;

/** Whether a geometry is past the --max-side cap. */
static int
over_cap (size_t ly, size_t lx)
{
  return g_max_side != 0 && (ly > g_max_side || lx > g_max_side);
}

/* Watchdog for one geometry case. The message is formatted before the alarm
 * is armed, so the handler makes only write(2) and _exit(2) calls, both
 * async-signal-safe. Windows has no alarm(2), so there a case runs
 * unwatched and only the caller's own timeout ends one that hangs. */
static char     g_case_msg[256];
static unsigned g_case_timeout_s = 1800u;

#ifdef _WIN32
static void
watchdog_install (void)
{
}

static void
watchdog_set (unsigned seconds)
{
  (void)seconds;
}
#else
static size_t g_case_len;

static void
on_case_timeout (int sig)
{
  (void)sig;
  (void)!write (STDERR_FILENO, g_case_msg, g_case_len);
  _exit (3);
}

static void
watchdog_install (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_handler = on_case_timeout;
  sigaction (SIGALRM, &sa, NULL);
}

/* Time the case g_case_msg names; 0 stops the timing. */
static void
watchdog_set (unsigned seconds)
{
  g_case_len = strlen (g_case_msg);
  alarm (seconds);
}
#endif

/** One geometry: the input section Ly x Lx. */
struct geom
{
  size_t ly, lx;
};

/** One bin layout: the output R x C. */
struct bins
{
  size_t r, c;
};

/** One centre placement, off-grid or straddling the Nyquist edge. */
struct centre
{
  const char *name;
  double      fcr, dfr, fcc, dfc;
};

static const struct geom GEOM_FULL[]
    = { { 1, 1 },   { 2, 3 },   { 5, 8 },     { 7, 7 },     { 16, 9 },
        { 31, 32 }, { 33, 17 }, { 128, 256 }, { 512, 512 }, { 1024, 1024 } };
static const struct geom GEOM_CHECK[]
    = { { 1, 1 }, { 2, 3 }, { 7, 7 }, { 16, 9 } };
static const struct bins BINS_FULL[]
    = { { 1, 1 }, { 2, 3 },   { 3, 4 },   { 5, 5 },   { 9, 9 },
        { 8, 7 }, { 10, 10 }, { 32, 32 }, { 64, 64 }, { 10, 3 },
        { 2, 4 }, { 4, 6 },   { 6, 8 },   { 8, 2 } };
static const struct bins   BINS_CHECK[] = { { 1, 1 }, { 3, 4 }, { 9, 9 } };
static const struct centre CENTRES[]
    = { { "off-grid", 0.2345678, 0.0517, -0.3141592, 0.0823 },
        { "straddles-half", 0.4987, 0.0009, 0.4971, 0.0031 },
        { "dyadic", 0.25, 0.125, -0.375, 0.25 } };

/* ── inputs, the bound, and the stage-order formula ─────────────────────── */

/** A uniform complex sample in [-1, 1) per part, from the shared generator. */
static float _Complex rand_cf (uint32_t *st)
{
  const float re = (float)((int32_t)dp_xs32 (st) >> 8) / (float)(1 << 23);
  const float im = (float)((int32_t)dp_xs32 (st) >> 8) / (float)(1 << 23);
  return re + I * im;
}

/** g_k = k u_f / (1 - k u_f): the standard accumulation bound (decision 5). */
static double
gamma_k (double k)
{
  return k * U_STORE / (1.0 - k * U_STORE);
}

/**
 * @brief The most roundings one term of a length-L dot passes (see the file
 * comment): its product, floor(L / S) lane steps, S - 1 horizontal adds at
 * most, and L mod S scalar-tail adds.
 */
static double
dot_depth (size_t L)
{
  const size_t S = (size_t)JM_SIMD_WIDTH_F32;
  return (double)(L / S) + (double)S + (double)(L % S);
}

/**
 * @brief One axis's relative error c, from 1 + c the product of its terms
 * (see the file comment for each term and its reason).
 * @param ax The axis's centre and spacing.
 * @param L  Input length on this axis.
 * @param K  Bins on this axis.
 */
static double
axis_coeff (const dp_dft_axis_t *ax, size_t L, size_t K)
{
  const double fc  = fabs (ax->fc);
  const double df  = fabs (ax->df);
  const double Lm1 = (double)(L - 1);
  const double mix = sqrt (5.0) * U_STORE;
  const double phasor
      = 2.0 * M_PI * U_DBL * (fc * Lm1 + 2.0) + sqrt (2.0) * U_STORE;
  const double kernel = 8.0 * M_PI * U_DBL * ((double)(K - 1) / 2.0) * df * Lm1
                        + sqrt (2.0) * U_STORE;
  const double acc    = sqrt (2.0) * gamma_k (dot_depth (L));
  const double final  = U_STORE + 2.0 * U_DBL;
  return (1.0 + mix) * (1.0 + phasor) * (1.0 + kernel) * (1.0 + acc)
             * (1.0 + final)
         - 1.0;
}

/**
 * @brief The bound of decision 5 for one output bin of an Ly x Lx section into
 * R x C bins, with a = sum |x|: the two stages composed as a product.
 */
static double
dec5_bound (size_t ly, size_t lx, double a, const dp_dft_axis_t *ar, size_t R,
            const dp_dft_axis_t *ac, size_t C)
{
  const double cy = axis_coeff (ar, ly, R);
  const double cx = axis_coeff (ac, lx, C);
  return a * ((1.0 + cx) * (1.0 + cy) - 1.0);
}

/**
 * @brief The stage order the cost formula picks (decision 4).
 * @return 1 for x first (ties go to x), 0 for y first.
 */
static int
formula_x_first (size_t ly, size_t lx, size_t r, size_t c)
{
  const double x = (double)ly * (double)lx * (double)c
                   + (double)r * (double)ly * (double)c;
  const double y = (double)lx * (double)ly * (double)r
                   + (double)r * (double)lx * (double)c;
  return x <= y;
}

/** The modulus of one bin's error against the oracle, in double. */
static double
bin_err (float _Complex h, long double yr, long double yi)
{
  const long double dr = (long double)crealf (h) - yr;
  const long double di = (long double)cimagf (h) - yi;
  return (double)sqrtl (dr * dr + di * di);
}

/**
 * @brief Run one execute with the given stage order.
 * @param order -1 for the object's own choice (the formula), 0 for y first,
 *              1 for x first.
 * @return The number of outputs written.
 */
static size_t
run_dft (dp_dft_matrix_state_t *s, const float _Complex *in, size_t ly,
         size_t lx, int order, float _Complex *out, size_t cap)
{
  if (order < 0)
    return dp_dft_matrix_execute (s, in, ly * lx, 0, out, cap);
  return dp_dft_matrix_execute_order (s, in, ly * lx, 0, out, cap, order);
}

/** Axis from a centre, spacing and count, as the object's create takes it. */
static dp_dft_axis_t
axis (double fc, double df, size_t count)
{
  dp_dft_axis_t a = { fc, df, count };
  return a;
}

/* ── §1 geometry: measured error over the bound, both orders ───────────────
 */

/** The geometry block's column names: its header, and what `--grid` prints
 * as the columns a committed sweep must carry. One declaration for both. */
static const char GEOM_COLUMNS[]
    = "ly,lx,R,C,centre,order,formula_x_first,max_err,bound,ratio,bad_bins,"
      "auto_equals_formula,peak,rms_err,rms_out";

/** The order labels of the geometry block, in the order it prints them. */
static const char *const GEOM_ORDERS[3] = { "y", "x", "auto" };

/**
 * @brief The cases and columns the geometry block would emit, unmeasured.
 *
 * `--grid` prints two blocks and nothing else: `geometry_columns`, one row
 * per column name of the geometry block, and `geometry_cases`, the key
 * (`ly,lx,R,C,centre,order`) of every row the same flags would measure,
 * `--max-side` and `--check` included. The report compares each committed
 * sweep against them, so a sweep recorded before the grid or the columns
 * changed is refused rather than rendered (see validate.py,
 * record_coverage).
 */
static void
grid (void)
{
  const struct geom *gs = g_check ? GEOM_CHECK : GEOM_FULL;
  const size_t       ng = g_check ? sizeof GEOM_CHECK / sizeof *GEOM_CHECK
                                  : sizeof GEOM_FULL / sizeof *GEOM_FULL;
  const struct bins *bs = g_check ? BINS_CHECK : BINS_FULL;
  const size_t       nb = g_check ? sizeof BINS_CHECK / sizeof *BINS_CHECK
                                  : sizeof BINS_FULL / sizeof *BINS_FULL;

  printf ("# geometry_columns\nname\n");
  for (const char *c = GEOM_COLUMNS; *c != '\0';)
    {
      const size_t len = strcspn (c, ",");
      printf ("%.*s\n", (int)len, c);
      c += len + (c[len] == ',');
    }
  printf ("\n# geometry_cases\nly,lx,R,C,centre,order\n");
  for (size_t gi = 0; gi < ng; gi++)
    if (!over_cap (gs[gi].ly, gs[gi].lx))
      for (size_t bi = 0; bi < nb; bi++)
        for (size_t ci = 0; ci < sizeof CENTRES / sizeof *CENTRES; ci++)
          for (int k = 0; k < 3; k++)
            printf ("%zu,%zu,%zu,%zu,%s,%s\n", gs[gi].ly, gs[gi].lx, bs[bi].r,
                    bs[bi].c, CENTRES[ci].name, GEOM_ORDERS[k]);
}

/**
 * @brief Measured error and the bound, for every (geometry, bins, centres,
 * order). Each row is one such case; `ratio` is measured over bound, and
 * `bad_bins` counts bins above the bound (a limit requires zero).
 */
static void
geometry (void)
{
  const struct geom *gs = g_check ? GEOM_CHECK : GEOM_FULL;
  const size_t       ng = g_check ? sizeof GEOM_CHECK / sizeof *GEOM_CHECK
                                  : sizeof GEOM_FULL / sizeof *GEOM_FULL;
  const struct bins *bs = g_check ? BINS_CHECK : BINS_FULL;
  const size_t       nb = g_check ? sizeof BINS_CHECK / sizeof *BINS_CHECK
                                  : sizeof BINS_FULL / sizeof *BINS_FULL;

  printf ("# geometry\n");
  printf ("%s\n", GEOM_COLUMNS);
  uint32_t seed = 1000u;
  for (size_t gi = 0; gi < ng; gi++)
    if (!over_cap (gs[gi].ly, gs[gi].lx))
      for (size_t bi = 0; bi < nb; bi++)
        for (size_t ci = 0; ci < sizeof CENTRES / sizeof *CENTRES; ci++)
          {
            const size_t         ly = gs[gi].ly, lx = gs[gi].lx;
            const size_t         R = bs[bi].r, C = bs[bi].c;
            const struct centre *ce = &CENTRES[ci];
            const dp_dft_axis_t  ar = axis (ce->fcr, ce->dfr, R);
            const dp_dft_axis_t  ac = axis (ce->fcc, ce->dfc, C);
            const size_t         n = ly * lx, nout = R * C;

            snprintf (g_case_msg, sizeof g_case_msg,
                      "validate_dft_matrix_certify: case exceeded %u s: "
                      "geometry %zux%zu, bins %zux%zu, centre %s\n",
                      g_case_timeout_s, ly, lx, R, C, ce->name);
            if (g_case_timeout_s)
              watchdog_set (g_case_timeout_s);

            float _Complex *x   = malloc (n * sizeof *x);
            float _Complex *yx  = malloc (nout * sizeof *yx);
            float _Complex *yy  = malloc (nout * sizeof *yy);
            float _Complex *ya  = malloc (nout * sizeof *ya);
            long double    *orr = malloc (nout * sizeof *orr);
            long double    *oi  = malloc (nout * sizeof *oi);
            long double    *oa  = malloc (nout * sizeof *oa);
            for (size_t i = 0; i < n; i++)
              x[i] = rand_cf (&seed);
            oracle (x, lx, ly, lx, ar.fc, ar.df, R, ac.fc, ac.df, C, -1, orr,
                    oi, oa);
            const double A     = (double)oa[0];
            const double bound = dec5_bound (ly, lx, A, &ar, R, &ac, C);
            const int    fx    = formula_x_first (ly, lx, R, C);

            dp_dft_matrix_state_t *s
                = dp_dft_matrix_create (ly, lx, ar, ac, -1, 1);
            if (!s)
              {
                printf ("# ERROR create failed at %zux%zu\n", ly, lx);
                exit (1);
              }
            const char *const *names   = GEOM_ORDERS;
            const int          ords[3] = { 0, 1, -1 };
            for (int k = 0; k < 3; k++)
              {
                float _Complex *out = (k == 1) ? yx : (k == 0) ? yy : ya;
                if (run_dft (s, x, ly, lx, ords[k], out, nout) != nout)
                  {
                    printf ("# ERROR execute wrote short at %zux%zu\n", ly,
                            lx);
                    exit (1);
                  }
              }
            /* The object's own choice must be the formula's, bit for bit. */
            const float _Complex *fpick = fx ? yx : yy;
            const int auto_eq = memcmp (ya, fpick, nout * sizeof *ya) == 0;

            for (int k = 0; k < 3; k++)
              {
                const float _Complex *out = (k == 1) ? yx : (k == 0) ? yy : ya;
                double maxe = 0.0, sse = 0.0, peak = 0.0, sso = 0.0;
                size_t bad = 0;
                for (size_t b = 0; b < nout; b++)
                  {
                    const double e = bin_err (out[b], orr[b], oi[b]);
                    const double m = sqrt ((double)orr[b] * (double)orr[b]
                                           + (double)oi[b] * (double)oi[b]);
                    if (e > maxe)
                      maxe = e;
                    if (m > peak)
                      peak = m;
                    sse += e * e;
                    sso += m * m;
                    if (e > bound)
                      bad++;
                  }
                printf (
                    "%zu,%zu,%zu,%zu,%s,%s,%d,%.6e,%.6e,%.6e,%zu,%d,%.6e,%."
                    "6e,%.6e\n",
                    ly, lx, R, C, ce->name, names[k], fx, maxe, bound,
                    bound > 0 ? maxe / bound : 0.0, bad, k == 2 ? auto_eq : -1,
                    peak, sqrt (sse / (double)nout),
                    sqrt (sso / (double)nout));
              }
            watchdog_set (0);
            dp_dft_matrix_destroy (s);
            free (x);
            free (yx);
            free (yy);
            free (ya);
            free (orr);
            free (oi);
            free (oa);
          }
}

/* ── §2 control: the comparison can fail ───────────────────────────────── */

/**
 * @brief Inject an error of four bounds into one bin and check the comparison
 * flags it. A limit that never fails is a comment.
 */
static void
control (void)
{
  printf ("# control\n");
  printf ("ly,lx,R,C,injected,flagged\n");
  const struct geom *gs   = g_check ? GEOM_CHECK : GEOM_FULL;
  const size_t       ng   = g_check ? sizeof GEOM_CHECK / sizeof *GEOM_CHECK
                                    : sizeof GEOM_FULL / sizeof *GEOM_FULL;
  uint32_t           seed = 5000u;
  for (size_t gi = 0; gi < ng; gi++)
    {
      if (over_cap (gs[gi].ly, gs[gi].lx))
        continue;
      const size_t    ly = gs[gi].ly, lx = gs[gi].lx, R = 3, C = 4;
      const size_t    n = ly * lx, nout = R * C;
      float _Complex *x   = malloc (n * sizeof *x);
      float _Complex *y   = malloc (nout * sizeof *y);
      long double    *orr = malloc (nout * sizeof *orr);
      long double    *oi  = malloc (nout * sizeof *oi);
      long double    *oa  = malloc (nout * sizeof *oa);
      for (size_t i = 0; i < n; i++)
        x[i] = rand_cf (&seed);
      const dp_dft_axis_t ar = axis (0.2345678, 0.0517, R);
      const dp_dft_axis_t ac = axis (-0.3141592, 0.0823, C);
      oracle (x, lx, ly, lx, ar.fc, ar.df, R, ac.fc, ac.df, C, -1, orr, oi,
              oa);
      const double bound = dec5_bound (ly, lx, (double)oa[0], &ar, R, &ac, C);
      dp_dft_matrix_state_t *s = dp_dft_matrix_create (ly, lx, ar, ac, -1, 1);
      run_dft (s, x, ly, lx, -1, y, nout);
      /* The injected error is four bounds, in bin 0, on the real part. */
      y[0] += (float)(4.0 * bound);
      const int flagged = bin_err (y[0], orr[0], oi[0]) > bound;
      printf ("%zu,%zu,%zu,%zu,%.6e,%d\n", ly, lx, R, C, 4.0 * bound, flagged);
      dp_dft_matrix_destroy (s);
      free (x);
      free (y);
      free (orr);
      free (oi);
      free (oa);
    }
}

/* ── §3 phase: the stored phasors and kernel rows against the exact phase ─ */

/**
 * @brief The phase lemma, measured. Reads the stored phasor of the column axis
 * and its kernel rows through dft_matrix_private.h, and compares each stored
 * complex value with exp(j theta_exact) computed in long double. The bounds
 * are the lemma's: 2 pi u (|fc| n + 2) for the phasor, 4u |theta| for the
 * kernel, each plus the float storage sqrt(2) u_f. A float phase fails both.
 *
 * Nothing the object computes is trusted for the reference: the offset of
 * kernel row p comes from the bin grid itself (bin m sits at offset
 * m - (K - 1)/2, and row p holds the p-th smallest positive offset,
 * (K - 1)/2 - (P - p)), not from the pair_offset under test, and pi is a
 * long-double literal. An odd and an even K are both measured, so the
 * even-K half-bin offsets are on the check.
 */
static void
phase (void)
{
  /* pi to long-double precision, spelled out: M_PI is a double. */
  const long double PI_L = 3.141592653589793238462643383279502884L;
  printf ("# phase\n");
  printf ("site,L,K,fc,n_samples,max_err,max_ratio,bad\n");
  const size_t Ls[]  = { 800, 4096 };
  const size_t nL    = g_check ? 1 : 2;
  const double fcs[] = { 0.1234567, 0.4987 };
  const size_t Ks[]  = { 5, 4 };
  const int    sign  = -1;
  for (size_t li = 0; li < nL; li++)
    for (size_t ki = 0; ki < sizeof Ks / sizeof *Ks; ki++)
      for (size_t fi = 0; fi < 2; fi++)
        {
          const size_t  K  = Ks[ki];
          const size_t  L  = Ls[li];
          const double  fc = fcs[fi];
          dp_dft_axis_t ar = axis (0.5, 0.5, 1);
          dp_dft_axis_t ac
              = axis (fc, 0.0517, K); /* non-dyadic: a dyadic df makes every
                                         kernel angle exact in float */
          dp_dft_matrix_state_t *s
              = dp_dft_matrix_create (1, L, ar, ac, sign, 1);
          if (!s)
            {
              printf ("# ERROR create failed for the phase block\n");
              exit (1);
            }
          const size_t P = s->ax.P;

          /* Sample: every n up to 800, else the endpoints and a seeded spread.
           */
          const size_t ns_full = L <= 800 ? L : 256;
          uint32_t     seed    = 77u;

          double pmax = 0.0, pratio = 0.0;
          size_t pbad = 0, pn = 0;
          double kmax = 0.0, kratio = 0.0;
          size_t kbad = 0, kn = 0;
          for (size_t k = 0; k < ns_full; k++)
            {
              size_t n;
              if (L <= 800)
                n = k;
              else if (k == 0)
                n = 0;
              else if (k == 1)
                n = L - 1;
              else
                n = dp_xs32 (&seed) % L;

              /* The phasor: a[n] stored as float, against exp(sign j 2 pi fc
               * n).
               */
              {
                long double ph = (long double)fc * (long double)n;
                ph -= floorl (ph);
                const long double th = 2.0L * PI_L * ph;
                const long double er = cosl (th);
                const long double ei = (long double)sign * sinl (th);
                const long double dr = (long double)s->ax.a_re[n] - er;
                const long double di = (long double)s->ax.a_im[n] - ei;
                const double      e  = (double)sqrtl (dr * dr + di * di);
                const double      b
                    = 2.0 * M_PI * U_DBL * (fabs (fc) * (double)n + 2.0)
                      + sqrt (2.0) * U_STORE;
                if (e > pmax)
                  pmax = e;
                if (e / b > pratio)
                  pratio = e / b;
                if (e > b)
                  pbad++;
                pn++;
              }

              /* The kernel rows: cos and sin of 2 pi d df n for every pair. */
              for (size_t p = 1; p <= P; p++)
                {
                  const long double d
                      = (long double)(K - 1) / 2.0L - (long double)(P - p);
                  const long double th
                      = 2.0L * PI_L * d * (long double)ac.df * (long double)n;
                  const long double er = cosl (th), ei = sinl (th);
                  const float      *cr = s->ax.kern + (p - 1) * L;
                  const float      *si = s->ax.kern + (P + p - 1) * L;
                  const long double dr = (long double)cr[n] - er;
                  const long double di = (long double)si[n] - ei;
                  const double      e  = (double)sqrtl (dr * dr + di * di);
                  const double      b
                      = 4.0 * U_DBL * fabs ((double)th) + sqrt (2.0) * U_STORE;
                  if (e > kmax)
                    kmax = e;
                  if (e / b > kratio)
                    kratio = e / b;
                  if (e > b)
                    kbad++;
                  kn++;
                }
            }
          printf ("phasor,%zu,%zu,%.7f,%zu,%.6e,%.6e,%zu\n", L, K, fc, pn,
                  pmax, pratio, pbad);
          printf ("kernel,%zu,%zu,%.7f,%zu,%.6e,%.6e,%zu\n", L, K, fc, kn,
                  kmax, kratio, kbad);
          dp_dft_matrix_destroy (s);
        }
}

/* ── §4 independence: every bin, alone and at every position of every size ─
 */

/** The request sizes the independence check uses, odd so a bin has offset 0.
 */
static const size_t IND_KS[] = { 1, 3, 5, 7, 9 };
#define IND_NK (sizeof IND_KS / sizeof *IND_KS)

/** Sum of |x| over the input section: the A of the decision-5 bound. */
static double
sum_abs (const float _Complex *x, size_t n)
{
  double a = 0.0;
  for (size_t i = 0; i < n; i++)
    a += cabs ((double)crealf (x[i]) + I * (double)cimagf (x[i]));
  return a;
}

/**
 * @brief Every output bin of a K-bin request equals the same frequency
 * requested alone, and equals it at every position of a request of every
 * other size in IND_KS, on both axes and both stage orders.
 *
 * A bin at frequency f has the same phasor whatever the request, but its
 * kernel row, its place in the +/- pairs and its group of four depend on the
 * request, so the dot-product grouping can differ and the bytes need not. The
 * claim checked here is the one that holds: the bytes are equal, or the
 * difference is within the decision-5 bound of the request. The bit count is
 * reported beside the bound, not folded into it.
 *
 * Output columns: axis, K (the bin's request), K2 (the request it sits in,
 * K2 = 1 for the alone reference), order, comparisons, bit_equal, max_diff,
 * worst ratio (difference over bound), bad (comparisons over the bound).
 */
static void
independence_block (const char *name, const struct centre *ce)
{
  printf ("# %s\n", name);
  printf ("axis,K,K2,order,comparisons,bit_equal,max_diff,worst_ratio,bad\n");
  const size_t    ly = 7, lx = 9;
  uint32_t        seed = 9000u;
  const size_t    n    = ly * lx;
  float _Complex *x    = malloc (n * sizeof *x);
  for (size_t i = 0; i < n; i++)
    x[i] = rand_cf (&seed);
  const double A = sum_abs (x, n);

  for (int which = 0; which < 2; which++)
    for (size_t ki = 0; ki < IND_NK; ki++)
      for (int ord = 0; ord < 2; ord++)
        for (size_t k2i = 0; k2i < IND_NK; k2i++)
          {
            const size_t K = IND_KS[ki], K2 = IND_KS[k2i];
            const double fc0   = which ? ce->fcc : ce->fcr;
            const double df    = which ? ce->dfc : ce->dfr;
            const double fcf   = which ? ce->fcr : ce->fcc; /* fixed axis */
            const double dff   = which ? ce->dfr : ce->dfc;
            size_t       comps = 0, bit_eq = 0, bad = 0;
            double       maxd = 0.0, worst = 0.0;

            for (size_t b = 0; b < K; b++)
              {
                /* The bin's frequency in the K-bin request. */
                const double off = (double)b - (double)(K - 1) / 2.0;
                const double fb  = fc0 + off * df;

                /* The reference: the same frequency requested alone. */
                const dp_dft_axis_t    lone_v = axis (fb, df, 1);
                const dp_dft_axis_t    lone_f = axis (fcf, dff, 1);
                dp_dft_matrix_state_t *lo
                    = which ? dp_dft_matrix_create (ly, lx, lone_f, lone_v, -1,
                                                    1)
                            : dp_dft_matrix_create (ly, lx, lone_v, lone_f, -1,
                                                    1);
                float _Complex ref;
                run_dft (lo, x, ly, lx, ord, &ref, 1);
                dp_dft_matrix_destroy (lo);

                /* Every position j of a K2-bin request that holds fb. */
                for (size_t j = 0; j < K2; j++)
                  {
                    const double offj = (double)j - (double)(K2 - 1) / 2.0;
                    const double fc2  = fb - offj * df;
                    const dp_dft_axis_t    req_v = axis (fc2, df, K2);
                    dp_dft_matrix_state_t *rq
                        = which ? dp_dft_matrix_create (ly, lx, lone_f, req_v,
                                                        -1, 1)
                                : dp_dft_matrix_create (ly, lx, req_v, lone_f,
                                                        -1, 1);
                    float _Complex *out = malloc (K2 * sizeof *out);
                    run_dft (rq, x, ly, lx, ord, out, K2);
                    const float _Complex got = out[j];
                    dp_dft_matrix_destroy (rq);
                    free (out);

                    const double d = cabs (
                        (double)crealf (got) - (double)crealf (ref)
                        + I * ((double)cimagf (got) - (double)cimagf (ref)));
                    /* Rows are the first axis: the varied axis has K2 bins
                     * and the fixed axis one. */
                    const double bnd = dec5_bound (
                        ly, lx, A, which ? &lone_f : &req_v, which ? 1 : K2,
                        which ? &req_v : &lone_f, which ? K2 : 1);
                    if (d > maxd)
                      maxd = d;
                    if (bnd > 0 && d / bnd > worst)
                      worst = d / bnd;
                    if (d > bnd)
                      bad++;
                    if (memcmp (&got, &ref, sizeof got) == 0)
                      bit_eq++;
                    comps++;
                  }
              }
            printf ("%s,%zu,%zu,%s,%zu,%zu,%.6e,%.6e,%zu\n",
                    which ? "cols" : "rows", K, K2, ord ? "x" : "y", comps,
                    bit_eq, maxd, worst, bad);
          }
  free (x);
}

/* ── §5 retune and state: the blob carries the centres, and nothing else ── */

/** Number of complex outputs whose bits differ between a and b. */
static size_t
bit_mismatch (const float _Complex *a, const float _Complex *b, size_t n)
{
  size_t bad = 0;
  for (size_t i = 0; i < n; i++)
    if (memcmp (&a[i], &b[i], sizeof *a) != 0)
      bad++;
  return bad;
}

/**
 * @brief Retune then execute equals a fresh object at the new centres, and a
 * get/set across an execute resumes the same output, bit for bit.
 */
static void
retune_state (void)
{
  printf ("# retune_state\n");
  printf ("check,mismatched_outputs,outputs\n");
  const size_t    ly = 6, lx = 5, R = 3, C = 4, n = ly * lx, nout = R * C;
  uint32_t        seed = 3100u;
  float _Complex *x    = malloc (n * sizeof *x);
  float _Complex *y1   = malloc (nout * sizeof *y1);
  float _Complex *y2   = malloc (nout * sizeof *y2);
  for (size_t i = 0; i < n; i++)
    x[i] = rand_cf (&seed);

  const dp_dft_axis_t a1r = axis (0.2345678, 0.0517, R);
  const dp_dft_axis_t a1c = axis (-0.3141592, 0.0823, C);
  const double        nfr = 0.31, nfc = -0.12;

  /* Retune, then compare with a fresh object built at the new centres. */
  dp_dft_matrix_state_t *s  = dp_dft_matrix_create (ly, lx, a1r, a1c, -1, 1);
  const int              rc = dp_dft_matrix_retune (s, nfr, nfc);
  run_dft (s, x, ly, lx, -1, y1, nout);
  dp_dft_matrix_state_t *f = dp_dft_matrix_create (
      ly, lx, axis (nfr, a1r.df, R), axis (nfc, a1c.df, C), -1, 1);
  run_dft (f, x, ly, lx, -1, y2, nout);
  printf ("retune_equals_fresh,%zu,%zu\n", bit_mismatch (y1, y2, nout), nout);
  printf ("retune_rc,%d,0\n", rc);
  dp_dft_matrix_destroy (f);

  /* A get/set across the object: the restored object resumes identically. */
  /* The source is retuned away from its create-time centres first, so the
   * restored object can match it only if the blob carries the centres. */
  dp_dft_matrix_state_t *g = dp_dft_matrix_create (ly, lx, a1r, a1c, -1, 1);
  dp_dft_matrix_retune (g, nfr, nfc);
  run_dft (g, x, ly, lx, -1, y1, nout);
  const size_t nb   = dp_dft_matrix_state_bytes (g);
  void        *blob = malloc (nb);
  dp_dft_matrix_get_state (g, blob);
  dp_dft_matrix_state_t *h   = dp_dft_matrix_create (ly, lx, a1r, a1c, -1, 1);
  const int              src = dp_dft_matrix_set_state (h, blob);
  run_dft (h, x, ly, lx, -1, y2, nout);
  printf ("state_round_trip,%zu,%zu\n", bit_mismatch (y1, y2, nout), nout);
  printf ("state_set_rc,%d,0\n", src);

  /* Limit (i): the same configuration and the same input give the same bytes
   * whatever ran before. Run a different input through the same object, then
   * the first input again, and compare with the first run. */
  float _Complex *other = malloc (n * sizeof *other);
  float _Complex *y3    = malloc (nout * sizeof *y3);
  for (size_t i = 0; i < n; i++)
    other[i] = rand_cf (&seed);
  run_dft (g, other, ly, lx, -1, y2, nout);
  run_dft (g, x, ly, lx, -1, y3, nout);
  printf ("repeat_after_other_call,%zu,%zu\n", bit_mismatch (y1, y3, nout),
          nout);
  free (other);
  free (y3);
  dp_dft_matrix_destroy (g);
  dp_dft_matrix_destroy (h);
  dp_dft_matrix_destroy (s);
  free (blob);
  free (x);
  free (y1);
  free (y2);
}

/* ── §6 the padded FFT2D on the grid: a labelled cross-check ───────────── */

/**
 * @brief On-grid centres with R = C = N and spacing 1/N reproduce the bins of
 * an N x N FFT2D of the zero-padded section. Cross-check only: the bound is
 * the object's own plus the FFT's rounding, labelled as such.
 */
static void
fft2d_crossover (void)
{
  printf ("# fft2d_cross_check\n");
  printf ("N,ly,lx,max_diff,bound,bad\n");
  const size_t    N = 16, ly = 9, lx = 9;
  const size_t    n = ly * lx, nout = N * N;
  uint32_t        seed = 4200u;
  float _Complex *x    = malloc (n * sizeof *x);
  float _Complex *pad  = calloc (nout, sizeof *pad);
  float _Complex *fo   = malloc (nout * sizeof *fo);
  float _Complex *my   = malloc (nout * sizeof *my);
  for (size_t i = 0; i < n; i++)
    x[i] = rand_cf (&seed);
  for (size_t y = 0; y < ly; y++)
    for (size_t xx = 0; xx < lx; xx++)
      pad[y * N + xx] = x[y * lx + xx];

  /* Bin m sits at fc + (m - (N-1)/2) / N; with fc = (N-1)/(2N) that is m/N. */
  const double           fc = ((double)N - 1.0) / (2.0 * (double)N);
  const dp_dft_axis_t    ar = axis (fc, 1.0 / (double)N, N);
  dp_dft_matrix_state_t *s  = dp_dft_matrix_create (ly, lx, ar, ar, -1, 1);
  run_dft (s, x, ly, lx, -1, my, nout);
  dp_fft2d_state_t *f = dp_fft2d_create (N, N, -1, 1);
  dp_fft2d_execute_cf32 (f, pad, nout, fo, nout);

  long double *orr = malloc (nout * sizeof *orr);
  long double *oi  = malloc (nout * sizeof *oi);
  long double *oa  = malloc (nout * sizeof *oa);
  oracle (x, lx, ly, lx, fc, 1.0 / (double)N, N, fc, 1.0 / (double)N, N, -1,
          orr, oi, oa);
  const double A     = (double)oa[0];
  const double bound = dec5_bound (ly, lx, A, &ar, N, &ar, N)
                       + 2.0 * log2 ((double)N) * U_STORE * A;
  double       maxd  = 0.0;
  size_t       bad   = 0;
  for (size_t b = 0; b < nout; b++)
    {
      const double d = bin_err (my[b], crealf (fo[b]), cimagf (fo[b]));
      if (d > maxd)
        maxd = d;
      if (d > bound)
        bad++;
    }
  printf ("%zu,%zu,%zu,%.6e,%.6e,%zu\n", N, ly, lx, maxd, bound, bad);

  dp_fft2d_destroy (f);
  dp_dft_matrix_destroy (s);
  free (x);
  free (pad);
  free (fo);
  free (my);
  free (orr);
  free (oi);
  free (oa);
}

/* ── §7 refusals: each refusal returns its code and writes nothing ──────── */

static void
refusals (void)
{
  printf ("# refusals\n");
  printf ("case,observed,expected,guard_ok\n");

  /* A zero-length axis is refused at create. */
  dp_dft_matrix_state_t *z = dp_dft_matrix_create (0, 4, axis (0.1, 0.1, 2),
                                                   axis (0.1, 0.1, 2), -1, 1);
  printf ("create_zero_ly,%d,1,1\n", z == NULL);

  /* A non-finite centre is refused by retune and the centres stay. */
  const size_t ly = 3, lx = 4, R = 2, C = 2, nout = R * C, n = ly * lx;
  uint32_t     seed = 6300u;
  float _Complex x[12];
  for (size_t i = 0; i < n; i++)
    x[i] = rand_cf (&seed);
  dp_dft_matrix_state_t *s = dp_dft_matrix_create (ly, lx, axis (0.2, 0.1, R),
                                                   axis (0.3, 0.1, C), -1, 1);
  float _Complex before[4], after[4];
  run_dft (s, x, ly, lx, -1, before, nout);
  const int rc = dp_dft_matrix_retune (s, NAN, 0.1);
  run_dft (s, x, ly, lx, -1, after, nout);
  printf ("retune_nonfinite_rc,%d,-4,1\n", rc);
  printf ("retune_nonfinite_kept,%zu,0,1\n",
          bit_mismatch (before, after, nout));

  /* A short output room is refused, and the guard slots are untouched. */
  /* The room is nout - 1, so the first slot past it is index nout - 1: the
   * guard starts there, not at nout, or a write at the boundary is missed. */
  const size_t room = nout - 1;
  float _Complex guarded[4 + GUARD_LEN];
  for (size_t i = 0; i < 4 + GUARD_LEN; i++)
    guarded[i] = GUARD_VAL + 0.0f * I;
  const size_t got      = dp_dft_matrix_execute (s, x, n, 0, guarded, room);
  int          guard_ok = 1;
  for (size_t i = room; i < 4 + GUARD_LEN; i++)
    if (crealf (guarded[i]) != GUARD_VAL)
      guard_ok = 0;
  printf ("short_room_returns_size_max,%d,1,%d\n", got == (size_t)-1,
          guard_ok);
  dp_dft_matrix_destroy (s);
}

/* ── §8 crossover, as an operation count: reported, not gated ───────────── */

/**
 * @brief Multiplies for the direct object (the cheaper stage order) against a
 * padded FFT2D at the same spacing, both counted, never timed. Wall-clock
 * numbers are the bench's, and they are not in a report that must be stable.
 */
static void
crossover (void)
{
  printf ("# crossover\n");
  printf (
      "ly,lx,R,C,df_r,df_c,matrix_mults,fft2d_model_flops,fft_over_matrix\n");
  const struct geom *gs  = g_check ? GEOM_CHECK : GEOM_FULL;
  const size_t       ng  = g_check ? sizeof GEOM_CHECK / sizeof *GEOM_CHECK
                                   : sizeof GEOM_FULL / sizeof *GEOM_FULL;
  const double       dfr = 0.0517, dfc = 0.0823;
  const size_t       R = 9, C = 9;
  for (size_t gi = 0; gi < ng; gi++)
    {
      if (over_cap (gs[gi].ly, gs[gi].lx))
        continue;
      const double ly = (double)gs[gi].ly, lx = (double)gs[gi].lx;
      const double x_cost = ly * lx * C + R * ly * C;
      const double y_cost = lx * ly * R + R * lx * C;
      const double mm     = x_cost < y_cost ? x_cost : y_cost;
      /* The FFT grid that gives this spacing: the next power of two of 1/df.
       */
      const double Pr = exp2 (ceil (log2 (1.0 / dfr)));
      const double Pc = exp2 (ceil (log2 (1.0 / dfc)));
      const double P  = Pr * Pc;
      const double ff = 5.0 * P * log2 (P);
      printf ("%zu,%zu,%zu,%zu,%.4f,%.4f,%.0f,%.0f,%.3f\n", gs[gi].ly,
              gs[gi].lx, R, C, dfr, dfc, mm, ff, ff / mm);
    }
}

/* The identity a record is filed under, hostname-free: the architecture,
 * the logical processors, the compiler and its version, and whether the build
 * was -march=native (DP_BUILD_NATIVE, from CMake). The cpu model and the
 * commit are passed in with --cpu-model= and --commit=, read by the caller
 * from the record stamp, so no second cpu_model is ever written in C. */
#ifndef DP_BUILD_NATIVE
#define DP_BUILD_NATIVE 0
#endif
#if defined(__aarch64__)
#define DP_ARCH "aarch64"
#elif defined(__x86_64__)
#define DP_ARCH "x86_64"
#else
#define DP_ARCH "unknown"
#endif
#if defined(__clang__)
#define DP_COMPILER "clang " __clang_version__
#elif defined(__GNUC__)
#define DP_COMPILER "gcc " __VERSION__
#else
#define DP_COMPILER "unknown"
#endif

static const char *g_cpu_model = "unknown";
static const char *g_commit    = "unknown";

int
main (int argc, char **argv)
{
  int emit = 0, list_grid = 0;
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--check") == 0)
        g_check = 1;
      else if (strcmp (argv[i], "--emit") == 0)
        emit = 1;
      else if (strcmp (argv[i], "--grid") == 0)
        list_grid = 1;
      else if (strncmp (argv[i], "--cpu-model=", 12) == 0)
        g_cpu_model = argv[i] + 12;
      else if (strncmp (argv[i], "--commit=", 9) == 0)
        g_commit = argv[i] + 9;
      else if (strncmp (argv[i], "--case-timeout=", 15) == 0)
        g_case_timeout_s = (unsigned)strtoul (argv[i] + 15, NULL, 10);
      else if (strncmp (argv[i], "--max-side=", 11) == 0)
        g_max_side = (size_t)strtoul (argv[i] + 11, NULL, 10);
      else
        {
          fprintf (stderr,
                   "usage: %s [--check] [--emit | --grid] "
                   "[--cpu-model=STR] [--commit=STR] [--case-timeout=S] "
                   "[--max-side=N]\n",
                   argv[0]);
          return 2;
        }
    }
  if (list_grid)
    {
      grid ();
      return 0;
    }
  if (!emit)
    {
      fprintf (stderr, "%s: pass --emit to print the measurement blocks\n",
               argv[0]);
      return 2;
    }
  /* A comma would split a field in the validator's reader; refuse it here
   * rather than emit a row that reads as the wrong number of cells. */
  if (strchr (g_cpu_model, ',') != NULL || strchr (g_commit, ',') != NULL)
    {
      fprintf (stderr,
               "%s: --cpu-model and --commit may not contain a comma\n",
               argv[0]);
      return 2;
    }
  /* Line-buffered even into a file or a pipe: a sweep that runs for hours
   * shows each row as it is measured, so a slow case reads as progress and
   * a stalled one as silence, not both as silence. Not a size of 0: the
   * Windows runtime refuses it as an invalid argument. */
  setvbuf (stdout, NULL, _IOLBF, BUFSIZ);
  watchdog_install ();
  printf ("# environment\n");
  /* oracle_mant_dig: the long double's significand bits, the precision of
   * the reference every error here is measured against (64 on x86, 113 on
   * aarch64 Linux, 53 where long double is double). */
  printf ("simd_width,check_subset,architecture,logical_processors,"
          "compiler,flags,cpu_model,commit,oracle_mant_dig,max_side\n");
  printf ("%d,%d,%s,%d,%s,%s,%s,%s,%d,%zu\n", (int)JM_SIMD_WIDTH_F32, g_check,
          DP_ARCH, dp_cpu_count (), DP_COMPILER,
          DP_BUILD_NATIVE ? "native" : "portable", g_cpu_model, g_commit,
          LDBL_MANT_DIG, g_max_side);
  geometry ();
  control ();
  phase ();
  /* The off-grid centre is the claim; the dyadic centre is the diagnostic
   * that shows the cause is the factoring of the frequency, not the rounding
   * of its angle: with every angle exact, the bits still differ. */
  independence_block ("independence", &CENTRES[0]);
  independence_block ("independence_dyadic", &CENTRES[2]);
  retune_state ();
  fft2d_crossover ();
  refusals ();
  crossover ();
  return 0;
}
