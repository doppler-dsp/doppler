#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The specification's geometry (docs/design/async-dsss-receiver.md §1):
   3.069 Mcps at spc=2, a 2.5 GHz carrier, and the +/-50 kHz uncertainty
   expressed as what it physically is — 20 ppm of the time base. */
#define T_FS 6.138e6
#define T_FC 2.5e9
#define T_PPM 20.0
#define T_RATE 0.2 /* ppm/s == 500 Hz/s at 2.5 GHz */
#define T_N 65536u
#define T_CHUNK 65536u /* CTRL_CHUNK in doppler_channel_core.c */

/* The channel as a chunk-invariance subject (dp_chunk_inv.h). `create` makes
   a FRESH channel with the same config each time, so every partition starts
   from the same state. */
static void *
chan_create (void *arg)
{
  (void)arg;
  return dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
}

static void
chan_destroy (void *o)
{
  dp_doppler_channel_destroy (o);
}

static size_t
chan_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  return dp_doppler_channel_execute (o, in, n, out, out_cap);
}

/* The same, driven by a ppm profile aligned to the input: the profile rides
   in the object so `process` sees only (in, n), and `off` tracks how much of
   the stream has gone by. */
typedef struct
{
  dp_doppler_channel_state_t *ch;
  const double               *ppm;
  size_t                      off;
} prof_t;

static void *
prof_create (void *arg)
{
  prof_t *p = calloc (1, sizeof *p);
  p->ch     = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
  p->ppm    = arg;
  return p;
}

static void
prof_destroy (void *o)
{
  prof_t *p = o;
  dp_doppler_channel_destroy (p->ch);
  free (p);
}

static size_t
prof_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  prof_t *p   = o;
  int64_t got = dp_doppler_channel_execute_profile (
      p->ch, in, n, p->ppm + p->off, n, out, out_cap);
  p->off += n;
  /* An error is an error, not a count that happens to disagree with the
     one-shot run. */
  DP_CHECK (got >= 0);
  return got < 0 ? 0 : (size_t)got;
}

/* Dominant frequency of a block, by peak of a naive DFT evaluated only near
   the expected bin — enough to confirm the offset without pulling in an FFT
   dependency for one test. */
static double
_peak_hz (const float _Complex *y, size_t n, double fs, double lo, double hi,
          double step)
{
  double best = 0.0, best_mag = -1.0;
  for (double f = lo; f <= hi; f += step)
    {
      double sr = 0.0, si = 0.0;
      double w = -2.0 * 3.14159265358979323846 * f / fs;
      for (size_t k = 0; k < n; k++)
        {
          double ph = w * (double)k;
          sr += crealf (y[k]) * cos (ph) - cimagf (y[k]) * sin (ph);
          si += crealf (y[k]) * sin (ph) + cimagf (y[k]) * cos (ph);
        }
      double mag = sr * sr + si * si;
      if (mag > best_mag)
        {
          best_mag = mag;
          best     = f;
        }
    }
  return best;
}

/* One stream, long enough for two passes of the inner loop and more, and
   every way a Doppler can move through it. At 1 MSa/s the ramps below cross
   zero in the middle of it. */
#define L_FS 1.0e6
#define L_N 150001u

typedef struct
{
  const char *name;
  double      ppm;   /* at the first sample */
  double      ppm_s; /* the ramp */
} motion_t;

static const motion_t MOTIONS[] = {
  { "closing", 1000.0, 0.0 },
  { "opening", -1000.0, 0.0 },
  { "opening, 20 ppm", -20.0, 0.0 },
  { "opening to closing", -1000.0, 2.0e6 / 150.0 },
  { "closing to opening", 1000.0, -2.0e6 / 150.0 },
};
#define N_MOTIONS (sizeof MOTIONS / sizeof MOTIONS[0])

static void *
move_create (void *arg)
{
  const motion_t *m = arg;
  return dp_doppler_channel_create (L_FS, 2.0e8, m->ppm, m->ppm_s);
}

/* Gives each call exactly the room the size call names, and not the test's
   own larger buffer: a size call that is short loses samples here. */
static size_t
move_execute (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  const size_t room = dp_doppler_channel_execute_max_out (o, n);
  return dp_doppler_channel_execute (o, in, n, out,
                                     room < out_cap ? room : out_cap);
}

/* doppler#4271: one call took 65,536 samples' worth of room whatever it got,
   so an opening Doppler lost the end of a longer one. */
static int
test_every_length_in_one_call (void)
{
  float _Complex *x   = malloc (L_N * sizeof *x);
  double         *ppm = malloc (L_N * sizeof *ppm);
  DP_REQUIRE (x && ppm);
  uint32_t st = 0x4271u;
  for (size_t i = 0; i < L_N; i++)
    {
      /* one draw a statement: the order inside one is the compiler's */
      const float re = (float)dp_uni (&st);
      const float im = (float)dp_uni (&st);
      x[i]           = re + im * I;
    }

  static const size_t cuts[] = { T_CHUNK - 1u, T_CHUNK, T_CHUNK + 1u, 0u };
  for (size_t k = 0; k < N_MOTIONS; k++)
    {
      motion_t m = MOTIONS[k];
      /* the whole stream in one call, with exactly the room named for it */
      dp_doppler_channel_state_t *ch = move_create (&m);
      DP_REQUIRE (ch != NULL);
      const size_t    room = dp_doppler_channel_execute_max_out (ch, L_N);
      float _Complex *y    = malloc (room * sizeof *y);
      DP_REQUIRE (y != NULL);
      const size_t got = dp_doppler_channel_execute (ch, x, L_N, y, room);
      DP_CHECK_MSG (dp_doppler_channel_consumed (ch) == L_N, m.name);
      /* counted from the geometry alone: the input lasts L_N, the output
         runs ahead of it by the excess, both in samples */
      const double want
          = (double)L_N - dp_doppler_channel_excess (ch, L_N / L_FS) * L_FS;
      DP_CHECK_MSG (fabs ((double)got - want) <= 2.0, m.name);
      free (y);
      dp_doppler_channel_destroy (ch);

      dp_ci_spec_t spec = {
        .name        = m.name,
        .create      = move_create,
        .destroy     = chan_destroy,
        .process     = move_execute,
        .arg         = &m,
        .in_size     = sizeof (float _Complex),
        .out_size    = sizeof (float _Complex),
        .out_cap     = room,
        .extra_sizes = cuts,
      };
      DP_CHECK (dp_chunk_invariance (&spec, x, L_N) == 0);

      /* the same motion as a profile */
      for (size_t i = 0; i < L_N; i++)
        ppm[i] = m.ppm + m.ppm_s * (double)i / L_FS;
      dp_ci_spec_t prof = {
        .name        = m.name,
        .create      = prof_create,
        .destroy     = prof_destroy,
        .process     = prof_execute,
        .arg         = ppm,
        .in_size     = sizeof (float _Complex),
        .out_size    = sizeof (float _Complex),
        .out_cap     = 2u * L_N + 2u,
        .extra_sizes = cuts,
      };
      DP_CHECK (dp_chunk_invariance (&prof, x, L_N) == 0);
    }

  /* Room for the last input too when it owes no output: the resampler takes
     none once the buffer is full. At +990 ppm that is one length in about
     1,010, so every length up to 1,200 is tried. */
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create (L_FS, 0.0, 990.0, 0.0);
  float _Complex *y = malloc (1300u * sizeof *y);
  DP_REQUIRE (ch && y);
  DP_CHECK (dp_doppler_channel_execute_max_out (ch, 0) == 0u);
  size_t short_of = 0;
  for (size_t n = 1; n <= 1200u; n++)
    {
      dp_doppler_channel_reset (ch);
      const size_t room = dp_doppler_channel_execute_max_out (ch, n);
      DP_REQUIRE (room <= 1300u);
      (void)dp_doppler_channel_execute (ch, x, n, y, room);
      if (dp_doppler_channel_consumed (ch) != n)
        short_of++;
    }
  DP_CHECK (short_of == 0);
  free (y);
  dp_doppler_channel_destroy (ch);
  free (ppm);
  free (x);
  return 0;
}

int
main (void)
{
  DP_CHECK (test_every_length_in_one_call () == 0);

  float _Complex *x = malloc (T_N * sizeof *x);
  DP_CHECK (x != NULL);
  if (!x)
    return 1;
  for (size_t i = 0; i < T_N; i++)
    x[i]
        = 1.0f + 0.0f * I; /* DC — any offset in the output is the channel's */

  /* ---- 0. a ratio the resampler refuses fails the create -------------
     NaN and +inf pass the scale test (NaN compares false, +inf is > 0) and
     reach dp_resamp_create() as a NaN or zero ratio, which it refuses. The
     create used to wrap that in dp_xnn() and abort the process
     (doppler#2640); it returns NULL like any refused configuration. */
  DP_CHECK (dp_doppler_channel_create (T_FS, 0.0, NAN, 0.0) == NULL);
  DP_CHECK (dp_doppler_channel_create (T_FS, 0.0, INFINITY, 0.0) == NULL);
  DP_CHECK (dp_doppler_channel_create (T_FS, 0.0, -INFINITY, 0.0) == NULL);

  /* ---- 1. carrier offset is fc * d ------------------------------------ */
  {
    dp_doppler_channel_state_t *ch
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, 0.0);
    DP_CHECK (ch != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (ch, T_N);
    float _Complex *y   = malloc (cap * sizeof *y);
    DP_CHECK (y != NULL);
    size_t n = dp_doppler_channel_execute (ch, x, T_N, y, cap);
    DP_CHECK (n > 0);

    /* +/-2 kHz around the expected 50 kHz, 50 Hz resolution. */
    double f = _peak_hz (y, n < 4096 ? n : 4096, T_FS, 48000.0, 52000.0, 50.0);
    DP_CHECK (dp_nearf (f, T_FC * T_PPM * 1e-6, 200.0f));
    DP_CHECK (dp_nearf (dp_doppler_channel_get_offset_hz (ch), 50000.0, 1.0f));

    /* ---- 2. the time base dilates: n_out ~= n_in / (1 + d) --------- */
    double expect = (double)T_N / (1.0 + T_PPM * 1e-6);
    DP_CHECK (fabs ((double)n - expect) <= 2.0);

    free (y);
    dp_doppler_channel_destroy (ch);
  }

  /* ---- 3. d = 0 is a pass-through in rate and carrier alike ----------- */
  {
    dp_doppler_channel_state_t *ch
        = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
    DP_CHECK (ch != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (ch, T_N);
    float _Complex *y   = malloc (cap * sizeof *y);
    size_t          n   = dp_doppler_channel_execute (ch, x, T_N, y, cap);
    DP_CHECK (n == T_N);
    DP_CHECK (dp_nearf (dp_doppler_channel_get_offset_hz (ch), 0.0, 1e-9f));
    free (y);
    dp_doppler_channel_destroy (ch);
  }

  /* ---- 4. the ramp is the INTEGRAL, not t*d(t) ------------------------ */
  /* The distinguishing test: offset(t) must be fc*d_dot*t, NOT twice that.
     A t*d(t) implementation passes every static-Doppler check above and
     fails only here, which is exactly why this case exists. */
  {
    dp_doppler_channel_state_t *ch
        = dp_doppler_channel_create (T_FS, T_FC, 0.0, T_RATE);
    DP_CHECK (ch != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (ch, T_N);
    float _Complex *y   = malloc (cap * sizeof *y);
    for (int b = 0; b < 16; b++)
      (void)dp_doppler_channel_execute (ch, x, T_N, y, cap);
    double t = dp_doppler_channel_get_elapsed_s (ch);
    DP_CHECK (t > 0.0);
    DP_CHECK (dp_nearf (dp_doppler_channel_get_offset_hz (ch),
                        T_FC * T_RATE * 1e-6 * t, 0.01f));
    free (y);
    dp_doppler_channel_destroy (ch);
  }

  /* ---- 5. blockwise == one big call (chunk invariance) ---------------- */
  /* Every partition (single samples, 7, 64, a prime, random splits), bit for
     bit -- this was one 4096-block partition at a 1e-4 tolerance
     (dp_chunk_inv.h now owns the partitions and the comparison). */
  {
    dp_doppler_channel_state_t *probe
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    DP_CHECK (probe != NULL);
    dp_ci_spec_t spec = {
      .name     = "doppler_channel execute",
      .create   = chan_create,
      .destroy  = chan_destroy,
      .process  = chan_execute,
      .in_size  = sizeof (float _Complex),
      .out_size = sizeof (float _Complex),
      .out_cap  = dp_doppler_channel_execute_max_out (probe, T_N),
      /* the 4096-sample partition this test used before the harness */
      .extra_sizes = (const size_t[]){ 4096u, 0u },
    };
    dp_doppler_channel_destroy (probe);
    DP_CHECK (dp_chunk_invariance (&spec, x, T_N) == 0);
  }

  /* ---- 6. mid-stream resume is bit-exact ------------------------------ */
  {
    dp_doppler_channel_state_t *a
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    dp_doppler_channel_state_t *b
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    DP_CHECK (a != NULL && b != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (a, T_N);
    float _Complex *ya  = malloc (cap * sizeof *ya);
    float _Complex *yb  = malloc (cap * sizeof *yb);

    /* Run `a` through one block, hand its state to `b`, then run both
       over an identical second block: the outputs must agree exactly. */
    (void)dp_doppler_channel_execute (a, x, 8192, ya, cap);
    size_t cb   = dp_doppler_channel_state_bytes (a);
    void  *blob = malloc (cb);
    DP_CHECK (blob != NULL);
    dp_doppler_channel_get_state (a, blob);
    DP_CHECK (dp_doppler_channel_set_state (b, blob) == DP_OK);

    size_t na = dp_doppler_channel_execute (a, x, 8192, ya, cap);
    size_t nb = dp_doppler_channel_execute (b, x, 8192, yb, cap);
    DP_CHECK (na == nb);
    int same = 1;
    for (size_t k = 0; k < (na < nb ? na : nb); k++)
      if (ya[k] != yb[k])
        {
          same = 0;
          break;
        }
    DP_CHECK (same);

    free (blob);
    free (ya);
    free (yb);
    dp_doppler_channel_destroy (a);
    dp_doppler_channel_destroy (b);
  }

  /* ---- 6b. a refused blob changes nothing (doppler#2104) -------------- */
  {
    /* The channel's own fields used to be written before its resampler
       child could refuse. A blob from an earlier point, with the child's
       envelope clobbered, is refused by the SAME channel, which then gives
       the blob it gave before -- the fields included.

       The blob is taken after execute() (prof_d = 0, profiled = 0) and the
       channel advanced by execute_profile() at a nonzero ppm, so EACH of the
       four fields differs between the two: n_in, n_out, prof_d, profiled.
       A positive control then restores the unclobbered blob, so the test
       cannot pass on a set_state that refuses everything. */
    enum
    {
      N = 8192
    };
    dp_doppler_channel_state_t *a
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    DP_CHECK (a != NULL);
    size_t cap  = dp_doppler_channel_execute_max_out (a, T_N);
    size_t pcap = dp_doppler_channel_execute_profile_max_out (a, N);
    if (pcap > cap)
      cap = pcap;
    float _Complex *ya  = malloc (cap * sizeof *ya);
    double         *ppm = malloc (N * sizeof *ppm);
    size_t          cb  = dp_doppler_channel_state_bytes (a);
    unsigned char  *old = malloc (cb), *cur = malloc (cb), *now = malloc (cb);
    DP_CHECK (ya && ppm && old && cur && now);
    for (size_t i = 0; i < N; i++)
      ppm[i] = 15.0;

    (void)dp_doppler_channel_execute (a, x, N, ya, cap);
    dp_doppler_channel_get_state (a, old);
    DP_CHECK (dp_doppler_channel_execute_profile (a, x, N, ppm, N, ya, cap)
              >= 0);
    dp_doppler_channel_get_state (a, cur);

    /* The premise, per field: n_in, n_out, prof_d, profiled. */
    const size_t fields = sizeof (dp_state_hdr_t);
    for (size_t k = 0; k < 4u; k++)
      DP_CHECK (memcmp (old + fields + 8u * k, cur + fields + 8u * k, 8u)
                != 0);
    /* And the child's part starts where the clobber goes. */
    const uint32_t rs_magic = DP_RESAMP_STATE_MAGIC;
    DP_CHECK (memcmp (old + fields + 4u * 8u, &rs_magic, sizeof rs_magic)
              == 0);

    old[fields + 4u * 8u] ^= 0xFFu; /* the resampler's envelope magic */
    DP_CHECK (dp_doppler_channel_set_state (a, old) == DP_ERR_INVALID);
    dp_doppler_channel_get_state (a, now);
    DP_CHECK (memcmp (now, cur, cb) == 0);

    /* The positive control: the same blob, unclobbered, restores. */
    old[fields + 4u * 8u] ^= 0xFFu;
    DP_CHECK (dp_doppler_channel_set_state (a, old) == DP_OK);
    dp_doppler_channel_get_state (a, now);
    DP_CHECK (memcmp (now, old, cb) == 0);

    free (old);
    free (cur);
    free (now);
    free (ppm);
    free (ya);
    dp_doppler_channel_destroy (a);
  }

  /* ---- 7. the standard round-trip + envelope reject ------------------- */
  {
    dp_doppler_channel_state_t *a
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    dp_doppler_channel_state_t *b
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, T_RATE);
    DP_CHECK (a != NULL && b != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (a, T_N);
    float _Complex *y   = malloc (cap * sizeof *y);
    (void)dp_doppler_channel_execute (a, x, 4096, y, cap);
    DP_STATE_ROUNDTRIP_TEST (dp_doppler_channel, a, b);
    free (y);
    dp_doppler_channel_destroy (a);
    dp_doppler_channel_destroy (b);
  }

  /* ---- 8. invalid configuration is rejected, not silently accepted ---- */
  DP_CHECK (dp_doppler_channel_create (0.0, T_FC, 0.0, 0.0) == NULL);
  DP_CHECK (dp_doppler_channel_create (-1.0, T_FC, 0.0, 0.0) == NULL);
  /* d <= -1 (scale <= 0) would stop or reverse time. Use d = -2 (well inside
   * the rejected region) rather than the exact d = -1 boundary: 1 +
   * (-1e6)*1e-6 is not representable as exactly 0, so it lands at +/-1e-17
   * depending on the platform's FP evaluation (rejected on x86, accepted on
   * arm64/macOS) -- testing the unrepresentable boundary is inherently
   * non-portable. */
  DP_CHECK (dp_doppler_channel_create (T_FS, T_FC, -2e6, 0.0) == NULL);

  /* ---- 9. reset returns both clocks to zero --------------------------- */
  {
    dp_doppler_channel_state_t *ch
        = dp_doppler_channel_create (T_FS, T_FC, T_PPM, 0.0);
    DP_CHECK (ch != NULL);
    size_t          cap = dp_doppler_channel_execute_max_out (ch, T_N);
    float _Complex *y   = malloc (cap * sizeof *y);
    (void)dp_doppler_channel_execute (ch, x, T_N, y, cap);
    DP_CHECK (dp_doppler_channel_get_elapsed_s (ch) > 0.0);
    dp_doppler_channel_reset (ch);
    DP_CHECK (dp_nearf (dp_doppler_channel_get_elapsed_s (ch), 0.0, 1e-12f));
    free (y);
    dp_doppler_channel_destroy (ch);
  }

  /* ---- 10. the output is delayed by delay_samples, on top of the ---- *
   *          dilation: out[k] carries in[k + excess*fs - delay]            */
  /* A random +/-1 sequence (the shipped bits) through the channel; the lag
     of the cross-correlation peak between output and input, refined by a
     parabola through the peak and its neighbours, against the closed form
     the header states. Two points: no Doppler (lag = delay, 10.5 -- the
     peak splits equally over 10 and 11, so the vertex is exact by
     symmetry), and 20 ppm at the receive time where the dilation has
     bought exactly half a sample (lag = delay - 0.5 = 10.0, symmetric
     again). A delay off by the pipeline's one sample, or a truth line
     with the dilation's sign wrong, misses by 1.0 and 1.0. */
  {
    const size_t    N = 65536, B = 2048;
    float _Complex *seq = malloc (N * sizeof *seq);
    DP_CHECK (seq != NULL);
    uint32_t st = 0x5EEDu;
    for (size_t i = 0; i < N; i++)
      seq[i] = (float)dp_bit (&st) + 0.0f * I;
    const double ppms[2] = { 0.0, T_PPM };
    for (int c = 0; c < 2; c++)
      {
        /* Carrier 0: the pure time-dilation configuration the header names
           for isolating a code loop -- a carrier on the output would
           scramble a real cross-correlation. */
        dp_doppler_channel_state_t *ch
            = dp_doppler_channel_create (T_FS, 0.0, ppms[c], 0.0);
        DP_CHECK (ch != NULL);
        double D = dp_doppler_channel_get_delay_samples (ch);
        DP_CHECK (D > 1.0);
        size_t          cap = dp_doppler_channel_execute_max_out (ch, T_N);
        float _Complex *y   = malloc (cap * sizeof *y);
        size_t          n   = dp_doppler_channel_execute (ch, seq, N, y, cap);
        /* The block centre: where the dilation has bought half a sample
           (k = 0.5 / (ppm*1e-6)), or the stream's middle without one. */
        size_t k0 = c ? (size_t)(0.5 / (T_PPM * 1e-6)) : N / 2;
        DP_CHECK (k0 + B + 32 < n);
        double t    = ((double)k0 + 0.5 * B) / T_FS;
        double e    = dp_doppler_channel_excess (ch, t) * T_FS;
        double want = D - e; /* out[k] ~ in[k - want] */
        /* r(L) = sum out[k] in[k - L] over the block, L around want. */
        double r[32];
        int    L0 = (int)floor (want) - 8, best = 0;
        for (int i = 0; i < 32; i++)
          {
            double acc = 0.0;
            for (size_t k = k0; k < k0 + B; k++)
              acc += crealf (y[k]) * crealf (seq[k - (size_t)(L0 + i)]);
            r[i] = acc;
            if (r[i] > r[best])
              best = i;
          }
        DP_CHECK (best > 0 && best < 31);
        double a = r[best - 1], b = r[best], cc = r[best + 1];
        double vertex
            = (double)(L0 + best) + 0.5 * (a - cc) / (a - 2.0 * b + cc);
        printf ("  delay: %.0f ppm, lag %.3f samples, closed form %.3f\n",
                ppms[c], vertex, want);
        DP_CHECK (fabs (vertex - want) < 0.1);
        free (y);
        dp_doppler_channel_destroy (ch);
      }
    free (seq);
  }

  /* ---- 8. profile mode: the carrier is the resampler's, so chunking and
          the closed form both hold ------------------------------------- */
  {
    /* More than one pass of the channel's inner loop (T_CHUNK) so the
       reverted first attempt's per-block chord would have been re-cut. */
    size_t          n   = 3u * T_CHUNK / 2u;
    float _Complex *xs  = malloc (n * sizeof *xs);
    double         *ppm = malloc (n * sizeof *ppm);
    DP_CHECK (xs && ppm);
    for (size_t i = 0; i < n; i++)
      {
        xs[i]  = 1.0f + 0.0f * I;
        ppm[i] = 25.0 * cos (3.14159265358979323846 * (double)i / (double)n);
      }

    dp_doppler_channel_state_t *whole_ch
        = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
    size_t          cap   = 2u * n + 2u;
    float _Complex *whole = malloc (cap * sizeof *whole);
    DP_CHECK (whole_ch && whole);
    int64_t nw_s = dp_doppler_channel_execute_profile (whole_ch, xs, n, ppm, n,
                                                       whole, cap);
    DP_CHECK (nw_s > 0);
    size_t nw = (size_t)nw_s;

    /* 8a. Chunk-independence, bit for bit, at block sizes that do not divide
       each other. This is the assertion the first attempt failed (2.75e-2).
       dp_chunk_inv.h supplies the small and random partitions; the large
       ones are asked for by name because they straddle the inner loop's
       boundary (T_CHUNK), which is the whole point. */
    static const size_t blocks[]  = { 1000u, 7777u, 10000u, 50000u, 0u };
    dp_ci_spec_t        prof_spec = {
      .name        = "doppler_channel execute_profile",
      .create      = prof_create,
      .destroy     = prof_destroy,
      .process     = prof_execute,
      .arg         = ppm,
      .in_size     = sizeof (float _Complex),
      .out_size    = sizeof (float _Complex),
      .out_cap     = cap,
      .extra_sizes = blocks,
    };
    DP_CHECK (dp_chunk_invariance (&prof_spec, xs, n) == 0);
    /* ...and the one-shot it is compared with is the whole-stream call. */
    {
      void           *po = prof_create (ppm);
      float _Complex *y  = malloc (cap * sizeof *y);
      size_t          ny = prof_execute (po, xs, n, y, cap);
      DP_CHECK (ny == nw);
      DP_CHECK (memcmp (y, whole, nw * sizeof *y) == 0);
      free (y);
      prof_destroy (po);
    }

    /* 8b. A flat profile is the scalar route to the rate quantum: the
       resampler steps in 2^-32 of an input interval, so the carrier read off
       it differs from the ideal closed form by at most fc*2^-32 Hz, i.e. a
       phase of at most 2*pi*fc*2^-32*T. */
    {
      size_t          nf   = 200000u;
      size_t          fcap = 2u * nf + 2u;
      float _Complex *ones = malloc (nf * sizeof *ones);
      double         *flat = malloc (nf * sizeof *flat);
      float _Complex *ya   = malloc (fcap * sizeof *ya);
      float _Complex *yb   = malloc (fcap * sizeof *yb);
      DP_CHECK (ones && flat && ya && yb);
      for (size_t i = 0; i < nf; i++)
        {
          ones[i] = 1.0f + 0.0f * I;
          flat[i] = T_PPM;
        }
      dp_doppler_channel_state_t *sc
          = dp_doppler_channel_create (T_FS, T_FC, T_PPM, 0.0);
      dp_doppler_channel_state_t *pr
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      DP_CHECK (sc && pr);
      size_t  na   = dp_doppler_channel_execute (sc, ones, nf, ya, fcap);
      int64_t nb_s = dp_doppler_channel_execute_profile (pr, ones, nf, flat,
                                                         nf, yb, fcap);
      DP_CHECK (nb_s >= 0);
      size_t nb = (size_t)nb_s;
      DP_CHECK (na == nb);
      double bound = 2.0 * 3.14159265358979323846 * T_FC
                     * 2.3283064365386963e-10 * ((double)nb / T_FS);
      double worst = 0.0;
      for (size_t i = 200; i < nb && i < na; i++)
        {
          double d = cargf (ya[i] * conjf (yb[i]));
          if (fabs (d) > worst)
            worst = fabs (d);
        }
      printf ("  flat profile vs scalar: worst phase %.4f rad, bound %.4f\n",
              worst, bound);
      DP_CHECK (worst <= bound);
      free (ones);
      free (flat);
      free (ya);
      free (yb);
      dp_doppler_channel_destroy (sc);
      dp_doppler_channel_destroy (pr);
    }

    /* 8c. Invalid calls write nothing: length mismatch, a time-reversing
       sample LAST (checked before any output), NULL pointers. */
    {
      dp_doppler_channel_state_t *ch
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      float _Complex *y = malloc (cap * sizeof *y);
      DP_CHECK (ch && y);
      DP_CHECK (
          dp_doppler_channel_execute_profile (ch, xs, 1000, ppm, 999, y, cap)
          == DP_ERR_INVALID);
      double saved = ppm[999];
      ppm[999]     = -2.0e6;
      DP_CHECK (
          dp_doppler_channel_execute_profile (ch, xs, 1000, ppm, 1000, y, cap)
          == DP_ERR_INVALID);
      ppm[999] = saved;
      DP_CHECK (dp_doppler_channel_execute_profile (ch, NULL, 1000, ppm, 1000,
                                                    y, cap)
                == DP_ERR_INVALID);
      DP_CHECK (
          dp_doppler_channel_execute_profile (ch, xs, 1000, NULL, 1000, y, cap)
          == DP_ERR_INVALID);
      /* ... and a valid call that happens to emit nothing is NOT a refusal:
         the two are told apart by the sign alone (doppler#1869). */
      DP_CHECK (dp_doppler_channel_execute_profile (ch, xs, 0, ppm, 0, y, cap)
                == 0);
      DP_CHECK (dp_doppler_channel_get_elapsed_s (ch) == 0.0);
      free (y);
      dp_doppler_channel_destroy (ch);
    }

    /* 8c2. The validation and the sizing are ONE number (PR #1857 review).
       execute_profile_max_out() holds a 2x expansion, so a scale under 1/2
       would ask for more outputs than the buffer has and the kernel would
       stop short -- silently, after advancing the input clock. It is refused
       instead. Just inside the floor every output is produced and none is
       lost to the cap; non-finite samples are refused too (+inf passes a
       "> 0" test and used to yield a single output with no error). The
       boundary itself is not tested: 1 + (-5e5)*1e-6 is not exactly 0.5. */
    {
      const size_t                m = 1000u;
      dp_doppler_channel_state_t *ch
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      DP_CHECK (ch != NULL);
      size_t bcap        = dp_doppler_channel_execute_profile_max_out (ch, m);
      float _Complex *y  = malloc (bcap * sizeof *y);
      double         *fp = malloc (m * sizeof *fp);
      DP_CHECK (y && fp);
      for (size_t i = 0; i < m; i++)
        fp[i] = -4.9e5; /* scale 0.51: a 1.96x expansion */
      int64_t ni_s
          = dp_doppler_channel_execute_profile (ch, xs, m, fp, m, y, bcap);
      DP_CHECK (ni_s >= 0);
      size_t ni = (size_t)ni_s;
      DP_CHECK (ni < bcap); /* the cap was not what ended the call */
      DP_CHECK (fabs ((double)ni - (double)m / 0.51) <= 2.0);

      dp_doppler_channel_reset (ch);
      fp[500] = -5.5e5; /* scale 0.45: past the sizing */
      DP_CHECK (dp_doppler_channel_execute_profile (ch, xs, m, fp, m, y, bcap)
                == DP_ERR_INVALID);
      DP_CHECK (dp_doppler_channel_get_elapsed_s (ch) == 0.0);

      const double bad[] = { NAN, INFINITY, -INFINITY };
      for (size_t b = 0; b < sizeof bad / sizeof bad[0]; b++)
        {
          fp[500] = -4.9e5;
          fp[m - 1u]
              = bad[b]; /* last, so only a whole-profile check sees it */
          DP_CHECK (
              dp_doppler_channel_execute_profile (ch, xs, m, fp, m, y, bcap)
              == DP_ERR_INVALID);
          DP_CHECK (dp_doppler_channel_get_elapsed_s (ch) == 0.0);
        }
      free (fp);
      free (y);
      dp_doppler_channel_destroy (ch);
    }

    /* 8c3. A max_out whose position scratch cannot be sized in a size_t is
       refused, not wrapped: 2^(w-3) doubles is 2^w bytes, which used to
       wrap to a 0-byte scratch the kernel then wrote one position per
       output into. Nothing is produced and the clocks stay put. The output
       buffer is small on purpose -- the capacity is a lie the channel must
       catch before it writes. */
    {
      const size_t                m = 8u;
      dp_doppler_channel_state_t *ch
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      float _Complex y[64];
      const size_t lie = SIZE_MAX / sizeof (double) + 1u;
      DP_REQUIRE (ch != NULL);
      DP_CHECK (dp_doppler_channel_execute_profile (ch, xs, m, ppm, m, y, lie)
                == DP_ERR_INVALID);
      DP_CHECK (dp_doppler_channel_get_elapsed_s (ch) == 0.0);
      DP_CHECK (dp_doppler_channel_consumed (ch) == 0u);
      dp_doppler_channel_destroy (ch);
    }

    /* 8d. A mid-stream split resumes bit-exact through the blob, and the
       restored stream still reports the profile's last d. */
    {
      size_t                      half = n / 2u;
      dp_doppler_channel_state_t *a
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      float _Complex *y1 = malloc (cap * sizeof *y1);
      float _Complex *y2 = malloc (cap * sizeof *y2);
      DP_CHECK (a && y1 && y2);
      int64_t n1_s = dp_doppler_channel_execute_profile (a, xs, half, ppm,
                                                         half, y1, cap);
      DP_CHECK (n1_s >= 0);
      size_t n1    = (size_t)n1_s;
      size_t bytes = dp_doppler_channel_state_bytes (a);
      void  *blob  = malloc (bytes);
      DP_CHECK (blob != NULL);
      dp_doppler_channel_get_state (a, blob);
      dp_doppler_channel_state_t *b
          = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
      DP_CHECK (b && dp_doppler_channel_set_state (b, blob) == DP_OK);
      DP_CHECK (dp_doppler_channel_get_offset_hz (b)
                == dp_doppler_channel_get_offset_hz (a));
      DP_CHECK (dp_doppler_channel_get_offset_hz (b) != 0.0);
      int64_t n2_s = dp_doppler_channel_execute_profile (
          b, xs + half, n - half, ppm + half, n - half, y2, cap);
      DP_CHECK (n2_s >= 0);
      size_t n2 = (size_t)n2_s;
      DP_CHECK (n1 + n2 == nw);
      int same = 1;
      for (size_t i = 0; i < n1; i++)
        if (crealf (y1[i]) != crealf (whole[i])
            || cimagf (y1[i]) != cimagf (whole[i]))
          same = 0;
      for (size_t i = 0; i < n2; i++)
        if (crealf (y2[i]) != crealf (whole[n1 + i])
            || cimagf (y2[i]) != cimagf (whole[n1 + i]))
          same = 0;
      DP_CHECK (same);
      /* envelope reject: clobber the magic. */
      ((unsigned char *)blob)[0] ^= 0xFFu;
      DP_CHECK (dp_doppler_channel_set_state (b, blob) == DP_ERR_INVALID);
      free (blob);
      free (y1);
      free (y2);
      dp_doppler_channel_destroy (a);
      dp_doppler_channel_destroy (b);
    }

    free (whole);
    dp_doppler_channel_destroy (whole_ch);
    free (xs);
    free (ppm);
  }

  free (x);
  /* execute_profile on a short out (doppler#2643). An empty call changes
     nothing: offset_hz still reports the create-time ramp, where it used to
     report carrier_hz * 0. A call that stops early takes its last d from the
     last CONSUMED sample, reports what it consumed, and re-offering the rest
     gives output identical to one whole call. */
  {
    dp_doppler_channel_state_t *e
        = dp_doppler_channel_create (T_FS, T_FC, 20.0, 0.0);
    double before      = dp_doppler_channel_get_offset_hz (e);
    float _Complex one = 1.0f, sink;
    double p0          = 5.0;
    DP_CHECK (dp_doppler_channel_execute_profile (e, &one, 0, &p0, 0, &sink, 1)
              == 0);
    DP_CHECK (dp_doppler_channel_get_offset_hz (e) == before);
    DP_CHECK (before != 0.0);
    dp_doppler_channel_destroy (e);

    enum
    {
      L   = 600,
      CAP = 2 * L + 2
    };
    float _Complex *x   = malloc (L * sizeof *x);
    float _Complex *ref = malloc (CAP * sizeof *ref);
    float _Complex *got = malloc (CAP * sizeof *got);
    double         *ppm = malloc (L * sizeof *ppm);
    for (size_t i = 0; i < L; i++)
      {
        x[i] = (float)cos (0.1 * (double)i) + I * (float)sin (0.1 * (double)i);
        ppm[i] = 3000.0 * sin (0.02 * (double)i);
      }
    dp_doppler_channel_state_t *a
        = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
    int64_t nref
        = dp_doppler_channel_execute_profile (a, x, L, ppm, L, ref, CAP);
    DP_CHECK (nref > 0);
    DP_CHECK (dp_doppler_channel_consumed (a) == L);

    dp_doppler_channel_state_t *b
        = dp_doppler_channel_create (T_FS, T_FC, 0.0, 0.0);
    /* An early stop: the last d is the last consumed sample's. */
    int64_t n1 = dp_doppler_channel_execute_profile (b, x, L, ppm, L, got, 7);
    size_t  c1 = dp_doppler_channel_consumed (b);
    DP_CHECK (n1 == 7 && c1 > 0 && c1 < L);
    /* The profile moves up to 60 ppm a sample here, so the next sample's d
       would read kHz away; 1e-6 Hz tells the two apart and absorbs a
       reassociated product. */
    DP_CHECK (fabs (ppm[c1] - ppm[c1 - 1]) > 1e-3);
    DP_CHECK_NEAR (dp_doppler_channel_get_offset_hz (b),
                   T_FC * ppm[c1 - 1] * 1e-6, 1e-6);
    size_t off = c1, ngot = (size_t)n1, calls = 0;
    while (off < L && calls++ < 4 * L)
      {
        int64_t n = dp_doppler_channel_execute_profile (
            b, x + off, L - off, ppm + off, L - off, got + ngot,
            1 + calls % 9);
        DP_CHECK (n >= 0);
        ngot += (size_t)n;
        off += dp_doppler_channel_consumed (b);
      }
    DP_CHECK (off == L);
    DP_CHECK (ngot == (size_t)nref);
    DP_CHECK (memcmp (ref, got, ngot * sizeof *ref) == 0);
    DP_CHECK (dp_doppler_channel_get_offset_hz (b)
              == dp_doppler_channel_get_offset_hz (a));
    /* execute() under the same rule: a call that takes nothing (max_out 0)
       leaves the profile's offset standing; one that takes input hands
       offset_hz back to the closed form (here 0 ppm, so 0 Hz). */
    double prof = dp_doppler_channel_get_offset_hz (b);
    DP_CHECK (prof != 0.0);
    DP_CHECK (dp_doppler_channel_execute (b, x, L, got, 0) == 0);
    DP_CHECK (dp_doppler_channel_consumed (b) == 0);
    DP_CHECK (dp_doppler_channel_get_offset_hz (b) == prof);
    DP_CHECK (dp_doppler_channel_execute (b, x, L, got, CAP) > 0);
    DP_CHECK (dp_doppler_channel_get_offset_hz (b) == 0.0);
    dp_doppler_channel_destroy (a);
    dp_doppler_channel_destroy (b);
    free (x);
    free (ref);
    free (got);
    free (ppm);
  }

  DP_TEST_END ("test_doppler_channel_core");
}
