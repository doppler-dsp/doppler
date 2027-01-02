/**
 * async_dsss_pool_demo.c -- a pool of async DSSS receivers at the CCSDS
 * 415.1-B-1 point, holding several emitters that come and go, in C.
 *
 * This is the C twin of `src/doppler/examples/async_dsss_pool_demo.py`: the
 * same capture from the same seeds, the same pool, the same checks, and the
 * same printed lines (src/doppler/tests/test_c_example_pairs.py runs both
 * and requires that). Three receivers share one stream. Four emitters on
 * one Gold code reach it at different times, code phases and carriers: A, B
 * and C arrive one after another, B leaves, and D arrives after it.
 *
 * What the binding does for you, and this file therefore shows:
 *
 *   - dp_async_dsss_pool_create_ccsds415() takes the code, the number of
 *     receivers, the carrier, the release interval and the capture's rate;
 *     the point's other numbers are its own. The code array is the caller's
 *     to keep only until the call returns. Refused, it returns NULL and says
 *     why.
 *   - push() takes any block. The pool feeds its search and its receivers
 *     one code period a call, a group of DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN
 *     periods at a time, runs its controller at the end of each group, and
 *     keeps what is past the last whole group for the next push. This file
 *     pushes one group at a time, the pool's `group` samples, so that every
 *     status it reads is the push's end.
 *   - status() is one receiver's status as of the last whole group fed;
 *     frames() copies one row for each good frame that ended in the last
 *     push into a buffer the CALLER owns, and frame_bits() and frame_data()
 *     a frame's bits.
 *   - the release counters (released_lost, released_duplicate,
 *     released_ghost) are fields of the pool's state, read directly.
 *   - destroy() frees the pool and every receiver in it; the buffers are
 *     freed here.
 *
 * The waveform is built in async_dsss_pool_signal.h; the noise is the shipped
 * awgn at the sigma dp_wfm_awgn_amplitude() gives for an Es/N0 of 0 dB, and
 * each emitter's level is over it. The stream is summed in the Python twin's
 * order (emitters A to D, then the noise), so the two captures are the same
 * float32 samples.
 *
 * The checks read only what the pool reports, after every push. An emitter
 * is identified by its code phase, which this file knows because it placed
 * each emitter on the stream:
 *
 *   - one receiver per emitter while it is on the air (from 0.5 s after it
 *     arrives), and none on it once it has gone (from fade_hold_s plus
 *     0.2 s after it leaves);
 *   - a departure freed a receiver (released_lost), and the newcomer D was
 *     taken by the receiver B freed;
 *   - every receiver has symbol lock at the end;
 *   - every good frame holds the data its emitter sent at that time, each
 *     emitter's all came through one receiver, none twice, and no more are
 *     missing than the noise takes.
 *
 * The design is docs/design/async-dsss-receiver.md, sections 5 to 9.
 *
 * Build:
 *   cmake --build build
 *   ./build/native/examples/async_dsss_pool_demo
 *   ./build/native/examples/async_dsss_pool_demo --console
 *
 * With --console the same signal arrives at real time, 3.9 s of it, and the
 * screen shows each receiver; `q` or Ctrl+C ends it at any time. That takes a
 * dp_live_t for the values, a call after each push, and the screen: look for
 * `live` below. The console is a library of its own, doppler_console.
 */
#include "async_dsss_pool_signal.h" /* the emitters, beside this file */
#include "dp_test.h" /* from native/tests: copy it with dp_tmpdir_test.h */
#include <doppler/doppler.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_RECEIVERS 3u
#define FADE_HOLD_S 0.1
#define LOSS_DB 1.0    /* about what the receiver loses against theory, dB */
#define MAX_FRAMES 32u /* more than any emitter sends */

/** @brief The emitter's code phase at stream sample @p sample, chips: the
 *  chips sent since it arrived, those its Doppler has gained included, less
 *  the chain's delay. */
static double
source_phase (const struct source *e, size_t sample)
{
  const double t = ((double)sample - (double)e->start) / FS;
  const double gained
      = 1e-6 * (e->s.start_ppm * t + e->s.rate_ppm_s * t * t / 2.0);
  const double ph = fmod (e->s.chip_rate * (t + gained) - e->late, (double)SF);
  return ph < 0.0 ? ph + (double)SF : ph;
}

/** @brief Which emitter receiver @p i holds after push @p e: the one at
 *  its code phase, or -1 when it holds nothing (idle, lost). The identity
 *  IS the pool's key, dp_correlator_same_code_phase(): an emitter within
 *  DP_CORRELATOR_SAME_PHASE_CHIPS, the width the pool's duplicate test and
 *  the search's exclusion read, so this counts a holder exactly when the
 *  pool does (#3401). A receiver still holding an emitter that has left --
 *  until its release fires -- reads that emitter. */
static int
holder_of (const dp_async_dsss_receiver_status_t *st,
           struct source *const *src, size_t e, size_t push)
{
  if (st->state != DP_ASYNC_DSSS_RX_REFINING
      && st->state != DP_ASYNC_DSSS_RX_TRACKING)
    return -1;
  int out = -1;
  for (size_t k = 0; k < N_EM; k++)
    {
      if (e >= EMITTERS[k].first
          && dp_correlator_same_code_phase (
              st->chip_phase, source_phase (src[k], (e + 1) * push),
              (double)SF))
        out = (int)k;
    }
  return out;
}

/** @brief The good frames read from one emitter. */
struct reading
{
  size_t receiver; /* the one they came through */
  size_t count;
  bool   good[MAX_FRAMES]; /* of the frames it sent */
};

/** @brief Take in receiver @p i's good frames of the last push: say from the
 *  spacecraft number whose each is, and hold its data to what that emitter
 *  sent at that time. 0, or 1 when a check fails. */
static int
read_frames (const dp_async_dsss_pool_state_t *pool, size_t i,
             struct source *const *src, struct reading *got)
{
  enum
  {
    ROWS = 4
  };
  dp_frame_reader_row_t row[ROWS];
  uint8_t               bits[1024], data[8 * OCTETS];
  const size_t          n = dp_async_dsss_pool_frames (pool, i, row, ROWS);
  DP_REQUIRE_FMT (dp_async_dsss_pool_frames_max_out (pool) <= ROWS
                      && dp_async_dsss_pool_frame_bits_max_out (pool)
                             <= sizeof bits,
                  "the frames of a push fit");
  for (size_t j = 0; j < n; j++)
    {
      const char  *why = NULL;
      uint64_t     k   = N_EM;
      const size_t len = dp_async_dsss_pool_frame_bits (pool, i, j, bits,
                                                        sizeof bits, &why);
      DP_REQUIRE_FMT (
          len
              && dp_wfm_frame_desc_field (dp_ccsds_415_frame_default (), bits,
                                          len, "scid", &k, &why)
                     == 0
              && k < N_EM,
          "a frame of no emitter: %s", why ? why : "its number");
      const struct source *e = src[k];
      const size_t nth = (size_t)(((double)row[j].at - (double)e->start) / FS
                                  / ((double)e->period / SYM_RATE));
      DP_REQUIRE_FMT (
          dp_async_dsss_pool_frame_data (pool, i, j, data, sizeof data, &why)
                  == sizeof data
              && !memcmp (data, e->sent + nth * e->period + e->data_off,
                          sizeof data),
          "%s, frame %zu: not the data it sent", EMITTERS[k].name, nth);
      struct reading *r = &got[k];
      if (!r->count++)
        r->receiver = i;
      DP_REQUIRE_FMT (r->receiver == i, "%s was read by two receivers",
                      EMITTERS[k].name);
      DP_REQUIRE_FMT (nth < MAX_FRAMES && !r->good[nth],
                      "%s, frame %zu: read twice", EMITTERS[k].name, nth);
      r->good[nth] = true;
    }
  return 0;
}

int
main (int argc, char **argv)
{
  const bool       show = argc > 1 && !strcmp (argv[1], "--console");
  uint8_t          code[SF];
  dp_gold_state_t *gd = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  DP_REQUIRE_FMT (gd != NULL, "the Gold generator opens");
  dp_gold_generate (gd, SF, code, SF);
  dp_gold_destroy (gd);

  /* The pool. A receiver whose emitter left is freed once its symbol lock
     has been down for the hold time, which this demo makes shorter than the
     0.3 s it comes with. threads 0 is the pool's own choice: the result does
     not depend on it. */
  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, SF, N_RECEIVERS, CARRIER_HZ, FS, DP_CCSDS_415_SYM_TEST, 0, &why);
  DP_REQUIRE_FMT (
      pool && dp_async_dsss_pool_set_fade_hold_s (pool, FADE_HOLD_S) == DP_OK,
      "the pool opens: %s", why ? why : "no reason given");

  /* The screen, and the clock that holds the signal to real time. */
  dp_live_t        *live   = show ? dp_live_create (NULL) : NULL;
  dp_console_t     *screen = NULL;
  dp_sample_clock_t clock;
  if (show)
    {
      screen = dp_console_start (live, "preset:async", &why);
      DP_REQUIRE_FMT (screen != NULL, "--console: %s", why);
      dp_live_set (live, "length", N_PUSHES * (double)pool->group / FS);
      dp_sample_clock_init (&clock, FS, 0);
    }
  const size_t push   = pool->group; /* 56,000 samples, 5.1 ms */
  const double push_s = (double)push / FS;

  /* The sources: one chain an emitter, stepped only over the samples it is
     on the air, so each starts its code and data at its own first sample;
     and the noise, stepped over every sample. */
  struct source *src[N_EM];
  for (size_t k = 0; k < N_EM; k++)
    {
      src[k] = source_open (code, k, push);
      DP_REQUIRE_FMT (src[k] != NULL, "emitter %s opens", EMITTERS[k].name);
    }
  dp_awgn_state_t *awg = dp_awgn_create (
      SEED_NOISE,
      dp_wfm_awgn_amplitude ((float)(-10.0 * log10 (FS / SYM_RATE)), 1.0f));
  DP_REQUIRE_FMT (awg != NULL, "the noise opens");

  /* The caller's buffers: one push, its noise, and one row a push of what
     each receiver holds and its lock. */
  float complex *x     = malloc (push * sizeof *x);
  float complex *noise = malloc (push * sizeof *noise);
  int           *held = malloc ((size_t)N_PUSHES * N_RECEIVERS * sizeof *held);
  int *locked = malloc ((size_t)N_PUSHES * N_RECEIVERS * sizeof *locked);
  DP_REQUIRE_FMT (x && noise && held && locked, "the buffers allocate");
  struct reading got[N_EM] = { 0 };

  /* ── stream the capture, one group per push ───────────────────────────── */
  for (size_t e = 0; e < N_PUSHES; e++)
    {
      memset (x, 0, push * sizeof *x);
      for (size_t k = 0; k < N_EM; k++)
        if (e >= EMITTERS[k].first && e < EMITTERS[k].end)
          {
            const size_t at = e == EMITTERS[k].first ? EMITTERS[k].offset : 0;
            source_add (src[k], x + at, push - at,
                        (float)pow (10.0, EMITTERS[k].esn0_db / 20.0));
          }
      dp_awgn_generate (awg, push, noise, push);
      for (size_t i = 0; i < push; i++)
        x[i] += noise[i];

      (void)dp_async_dsss_pool_push (pool, x, push);
      if (live)
        {
          dp_live_set (live, "elapsed", (double)(e + 1) * push_s);
          if (e + 1 == N_PUSHES)
            dp_live_make_due (live); /* the screen ends on these values */
          dp_async_dsss_pool_live (pool, live);
          dp_live_send (live);
          dp_sample_clock_pace (&clock, push);
          if (dp_interrupted ())
            break; /* q or Ctrl+C */
        }

      for (size_t i = 0; i < N_RECEIVERS; i++)
        {
          const dp_async_dsss_receiver_status_t st
              = dp_async_dsss_pool_status (pool, i);
          held[e * N_RECEIVERS + i]   = holder_of (&st, src, e, push);
          locked[e * N_RECEIVERS + i] = st.symbol_locked;
          if (read_frames (pool, i, src, got) != 0)
            return 1;
        }
    }

  /* The last values stay until a key. What is printed from here on is on the
     terminal's own screen. */
  const bool stopped = dp_interrupted ();
  dp_console_wait (screen);
  (void)dp_console_stop (screen);
  dp_live_destroy (live);
  if (stopped)
    {
      printf ("Stopped.\n"); /* the checks need the whole signal */
      return 0;
    }

  for (size_t k = 0; k < N_EM; k++)
    DP_REQUIRE_FMT (!source_ended (src[k]),
                    "%s's frames ran out before it left", EMITTERS[k].name);

  /* ── the checks, on the rows ──────────────────────────────────────────── */
  const size_t settle = (size_t)(0.5 / push_s);
  const size_t gone   = (size_t)((FADE_HOLD_S + 0.2) / push_s);
  double       arrive_ms[N_EM], release_ms = 0.0;
  for (size_t k = 0; k < N_EM; k++)
    {
      const struct emitter *em = &EMITTERS[k];
      for (size_t e = em->first + settle; e < em->end; e++)
        {
          size_t n = 0;
          for (size_t i = 0; i < N_RECEIVERS; i++)
            n += held[e * N_RECEIVERS + i] == (int)k;
          DP_REQUIRE_FMT (n == 1,
                          "%s: held by %zu receivers while on the air (push "
                          "%zu)",
                          em->name, n, e);
        }
      size_t first = em->end, last = 0;
      for (size_t e = 0; e < N_PUSHES; e++)
        for (size_t i = 0; i < N_RECEIVERS; i++)
          if (held[e * N_RECEIVERS + i] == (int)k)
            {
              if (e >= em->first && e < first)
                first = e;
              last = e;
            }
      DP_REQUIRE_FMT (first < em->end, "%s was never held", em->name);
      /* Read at the end of the push it was first held in. */
      arrive_ms[k] = (double)(first + 1 - em->first) * push_s * 1e3;
      if (em->end < N_PUSHES)
        {
          /* Left: no receiver on it once the release has had its time. */
          for (size_t e = em->end + gone; e < N_PUSHES; e++)
            for (size_t i = 0; i < N_RECEIVERS; i++)
              DP_REQUIRE_FMT (held[e * N_RECEIVERS + i] != (int)k,
                              "%s still held after it left (push %zu)",
                              em->name, e);
          release_ms = (double)(last + 1 - em->end) * push_s * 1e3;
        }
    }

  /* The frames read, out of those sent whole after a receiver first had
     the emitter's symbol lock. One wrong bit in a frame's header, its data
     or their check fails it. Too many are lost when the whole interval of
     that count lies above the share that the bit error rate gives. */
  size_t good[N_EM] = { 0 }, sent[N_EM] = { 0 };
  for (size_t k = 0; k < N_EM; k++)
    {
      const struct emitter *em  = &EMITTERS[k];
      size_t                had = N_PUSHES;
      for (size_t e = N_PUSHES; e-- > 0;)
        for (size_t i = 0; i < N_RECEIVERS; i++)
          if (held[e * N_RECEIVERS + i] == (int)k
              && locked[e * N_RECEIVERS + i])
            had = e;
      const double frame = (double)src[k]->period / SYM_RATE * FS;
      const double start = (double)src[k]->start;
      const size_t first
          = (size_t)ceil (((double)((had + 1) * push) - start) / frame);
      const size_t last = (size_t)(((double)(em->end * push) - start) / frame);
      for (size_t n = first; n < last; n++, sent[k]++)
        good[k] += got[k].good[n];
      const double ber
          = dp_ber_theory_ber (2, pow (10.0, (em->esn0_db - LOSS_DB) / 10.0));
      const double fails = 1.0 - pow (1.0 - ber, 8.0 * (5 + OCTETS + 2));
      const size_t lost  = sent[k] - good[k];
      DP_REQUIRE_FMT (dp_ber_confidence (lost, sent[k], 0.999).lo <= fails,
                      "%s: %zu of %zu frames lost, not %.1f%%", em->name, lost,
                      sent[k], 100.0 * fails);
    }

  /* A departure freed a receiver, and the newcomer took it: the first
     receiver ever to hold B is the first ever to hold D. */
  DP_REQUIRE_FMT (pool->released_lost >= 1, "no receiver was released");
  size_t b_rx = N_RECEIVERS, d_rx = N_RECEIVERS;
  for (size_t i = N_RECEIVERS; i-- > 0;)
    for (size_t e = 0; e < N_PUSHES; e++)
      {
        if (held[e * N_RECEIVERS + i] == 1)
          b_rx = i;
        if (held[e * N_RECEIVERS + i] == 3)
          d_rx = i;
      }
  DP_REQUIRE_FMT (b_rx < N_RECEIVERS && b_rx == d_rx,
                  "D was taken by receiver %zu, not the receiver %zu B freed",
                  d_rx, b_rx);
  /* Every receiver holding a signal at the end has symbol lock. */
  for (size_t i = 0; i < N_RECEIVERS; i++)
    DP_REQUIRE_FMT (locked[(N_PUSHES - 1) * N_RECEIVERS + i] == 1,
                    "receiver %zu not symbol-locked", i);

  for (size_t k = 0; k < N_EM; k++)
    printf ("%s: held %.0f ms after it arrived\n", EMITTERS[k].name,
            arrive_ms[k]);
  printf ("B left; receiver %zu was released %.0f ms later (%llu release(s), "
          "%llu duplicate(s)) and took D, %.0f dB below A\n",
          b_rx, release_ms, (unsigned long long)pool->released_lost,
          (unsigned long long)pool->released_duplicate,
          EMITTERS[0].esn0_db - EMITTERS[3].esn0_db);
  for (size_t k = 0; k < N_EM; k++)
    printf ("%s: %zu of %zu frames read\n", EMITTERS[k].name, good[k],
            sent[k]);

  /* The pool owns its receivers and its search; destroy() frees them all.
     The buffers and the sources are the caller's. */
  dp_async_dsss_pool_destroy (pool);
  free (locked);
  free (held);
  free (noise);
  free (x);
  dp_awgn_destroy (awg);
  for (size_t k = 0; k < N_EM; k++)
    {
      source_close (src[k]);
    }
  printf ("OK\n");
  return 0;
}
