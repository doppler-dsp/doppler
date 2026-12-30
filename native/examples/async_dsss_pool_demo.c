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
 * The waveform is not built here: each emitter is one CCSDS 415 frame after
 * another (dp_ccsds_415_period()) with doppler's PN as their data, spread by
 * the shipped `wfm_synth` continuous DSSS, taken to the capture's rate by
 * `RateConverter` and moved by `doppler_channel`; the noise is the shipped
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
 */
#include "dp_test.h" /* from native/tests: copy it with dp_tmpdir_test.h */
#include <doppler/doppler.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Setup: the 415.1-B-1 forward link ──────────────────────────────────────
 * The point's numbers are the library's (doppler/ccsds/ccsds_415.h), at the
 * low end of the band, 2.2 GHz. Each emitter's Doppler climbs at the point's
 * fastest. */
#define SF DP_CCSDS_415_SF
#define FS DP_CCSDS_415_FS
#define SYM_RATE DP_CCSDS_415_SYM_TEST
#define CARRIER_HZ DP_CCSDS_415_FC_LO
#define FADE_HOLD_S 0.1
#define N_RECEIVERS 3u
#define SEED_NOISE 5u
#define TX_SPC 2    /* an emitter's samples per chip */
#define CHUNK 8192u /* emitter samples a pass through the rate converter */
#define STAGE_CAP (2u * CHUNK + 64u) /* a pass's output at FS, at most */
#define N_PUSHES 760u                /* 3.9 s */

/* The emitters: name, Doppler on arrival (Hz), offset (samples into its first
   push, so the code phases sit hundreds of chips apart), the pushes it is on
   the air, [first, end), and its Es/N0 at the input, dB. D is 16 dB below A,
   and 2 dB above the link's floor. One table, read by the stream, the checks
   and the report. */
struct emitter
{
  const char *name;
  double      hz;
  size_t      offset;
  size_t      first, end;
  double      esn0_db;
};
static const struct emitter EMITTERS[] = {
  { "A", 1000.0, 200, 20, 760, 22.0 },
  { "B", -1200.0, 2100, 65, 265, 10.0 },
  { "C", 400.0, 200, 115, 760, 10.0 },
  { "D", -600.0, 500, 335, 760, 6.0 },
};
#define N_EM (sizeof EMITTERS / sizeof EMITTERS[0])

#define OCTETS 16u  /* data octets in each frame, which is then 0.2 s long */
#define LOSS_DB 1.0 /* about what the receiver loses against theory, dB */
#define MAX_FRAMES 32u /* more than any emitter sends */

/** @brief One emitter as it arrives, clean, streamed: its frames spread at
 *  two samples a chip, the converter to the capture's rate, and its motion,
 *  which shifts the carrier and stretches the code together. */
struct source
{
  dp_ccsds_415_scene_t        s;
  size_t                      start;  /* the stream sample it arrives at */
  double                      late;   /* the chain's delay, chips */
  uint8_t                    *sent;   /* its frames, a period after another */
  size_t                      period; /* one frame's symbols, gap included */
  size_t                      data_off; /* where its data starts in them */
  dp_wfm_synth_state_t       *syn;
  dp_RateConverter_state_t   *rc;
  dp_doppler_channel_state_t *ch;
  float complex               clean[CHUNK];
  float complex               conv[STAGE_CAP];
  float complex               stage[STAGE_CAP]; /* output not yet used */
  size_t                      stage_len, stage_pos;
};

static void
source_close (struct source *e)
{
  if (!e)
    return;
  dp_wfm_synth_destroy (e->syn);
  dp_RateConverter_destroy (e->rc);
  dp_doppler_channel_destroy (e->ch);
  free (e->sent);
  free (e);
}

/** @brief Open emitter @p k on a stream pushed @p push samples at a time. Its
 *  frames carry its number as their spacecraft number, and its own PN as
 *  their data. They outlast its time on the air: the synth sends them once.
 *  NULL if a stage fails. */
static struct source *
source_open (const uint8_t *code, size_t k, size_t push)
{
  const struct emitter    *em  = &EMITTERS[k];
  dp_ccsds_415_frame_cfg_t cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  cfg.scid                     = (unsigned)k;
  struct source *e             = calloc (1, sizeof *e);
  if (!e)
    return NULL;
  e->s     = dp_ccsds_415_scene (CARRIER_HZ, TX_SPC, em->hz, FS);
  e->start = em->first * push + em->offset;
  e->period
      = dp_ccsds_415_period (&cfg, NULL, OCTETS, NULL, 0, &e->data_off, NULL);
  const double air_s = (double)((em->end - em->first) * push) / FS;
  const size_t n
      = (size_t)(air_s / ((double)e->period / SYM_RATE)) + 2; /* frames */
  e->sent           = malloc (n * e->period);
  dp_pn_state_t *pn = dp_pn_create_mls (0, k + 1, 15, DP_PN_GALOIS);
  e->syn = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, TX_SPC * e->s.chip_rate,
                                0.0, DP_WFM_SYNTH_SNR_CLEAN, 0, 0, TX_SPC, 15,
                                0, DP_PN_GALOIS, 0.0);
  e->rc  = dp_RateConverter_create (e->s.ratio, 0);
  e->ch  = dp_doppler_channel_create (FS, CARRIER_HZ, e->s.start_ppm,
                                      e->s.rate_ppm_s);
  int ok = e->sent && pn && e->syn && e->rc && e->ch;
  if (ok)
    {
      for (size_t i = 0; i < n; i++)
        {
          uint8_t data[8 * OCTETS];
          dp_pn_generate (pn, sizeof data, data, sizeof data);
          dp_ccsds_415_period (&cfg, data, OCTETS, e->sent + i * e->period,
                               e->period, NULL, NULL);
        }
      /* The converter's delay is in its own input samples. */
      e->late = dp_RateConverter_get_group_delay (e->rc) / TX_SPC
                + dp_doppler_channel_get_delay_samples (e->ch) * e->s.chip_rate
                      / FS;
      ok      = dp_wfm_synth_set_dsss_cont (
                    e->syn, code, SF, e->s.chip_rate / SYM_RATE,
                    DP_WFM_DSSS_DATA_BITS, e->sent, n * e->period)
                == 0;
    }
  dp_pn_destroy (pn);
  if (!ok)
    {
      source_close (e);
      return NULL;
    }
  return e;
}

/** @brief Add the emitter's next @p n samples to @p x, times @p level. */
static void
source_add (struct source *e, float complex *x, size_t n, float level)
{
  for (size_t k = 0; k < n;)
    {
      if (e->stage_pos == e->stage_len)
        {
          /* Both output lengths vary by a sample from call to call: a
             fractional rate, and the stretched clock slipping. */
          dp_wfm_synth_steps (e->syn, e->clean, CHUNK);
          const size_t m = dp_RateConverter_execute (e->rc, e->clean, CHUNK,
                                                     e->conv, STAGE_CAP);
          e->stage_len   = dp_doppler_channel_execute (e->ch, e->conv, m,
                                                       e->stage, STAGE_CAP);
          e->stage_pos   = 0;
        }
      const size_t left = e->stage_len - e->stage_pos;
      const size_t take = left < n - k ? left : n - k;
      for (size_t i = 0; i < take; i++)
        x[k + i] += level * e->stage[e->stage_pos + i];
      e->stage_pos += take;
      k += take;
    }
}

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
main (void)
{
  uint8_t          code[SF];
  dp_gold_state_t *gd = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  DP_REQUIRE_FMT (gd != NULL, "the Gold generator opens");
  dp_gold_generate (gd, SF, code, SF);
  dp_gold_destroy (gd);

  /* The pool. fade_hold_s arms each receiver's release rule, which is what
     frees a receiver whose emitter left; the refine stage is on, as it is by
     default in Python. threads 0 is the pool's own choice: the result does not
     depend on it. */
  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, SF, N_RECEIVERS, CARRIER_HZ, FADE_HOLD_S, 0, true, FS,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0, &why);
  DP_REQUIRE_FMT (pool != NULL, "the pool opens: %s",
                  why ? why : "no reason given");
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

  for (size_t k = 0; k < N_EM; k++)
    DP_REQUIRE_FMT (!dp_wfm_synth_data_ended (src[k]->syn),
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
