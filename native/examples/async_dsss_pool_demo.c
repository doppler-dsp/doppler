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
 *     one code period a call, a group of ASYNC_DSSS_POOL_PERIODS_PER_JOIN
 *     periods at a time, runs its controller at the end of each group, and
 *     keeps what is past the last whole group for the next push. This file
 *     pushes one group at a time, the pool's `group` samples, so that every
 *     status it reads is the push's end.
 *   - status() is one receiver's status as of the last whole group fed;
 *     symbols() copies the symbols one receiver emitted during the last
 *     push into a buffer the CALLER owns, sized by symbols_max_out().
 *   - the release counters (released_lost, released_duplicate,
 *     released_ghost) are fields of the pool's state, read directly.
 *   - destroy() frees the pool and every receiver in it; the buffers are
 *     freed here.
 *
 * The waveform is not built here: each emitter is doppler's PN, framed as the
 * link frames it, spread by the shipped `wfm_synth` continuous DSSS, taken to
 * the capture's rate by `RateConverter` and moved by `doppler_channel`; the
 * noise is the shipped awgn at the sigma dp_wfm_awgn_amplitude() gives for the
 * Es/N0 every emitter shares. The stream is summed in the Python twin's order
 * (emitters A to D, then the noise), so the two captures are the same float32
 * samples.
 *
 * The checks read only what the pool reports, after every push. An emitter
 * is identified by its code phase, which this file knows because it placed
 * each emitter on the stream:
 *
 *   - one receiver per emitter while it is on the air (from 0.5 s after it
 *     arrives), and none on it once it has gone (from lost_confirm_s plus
 *     0.2 s after it leaves);
 *   - a departure freed a receiver (released_lost), and the newcomer D was
 *     taken by the receiver B freed;
 *   - every receiver has symbol lock at the end;
 *   - each emitter's data is what it sent, measured by the library's BER
 *     meter. The pool leaves the half turn of a carrier lock unsettled
 *     (#4041), so the sign is the phase of the marker the meter detects.
 *
 * The design is docs/design/async-dsss-receiver.md, sections 5 to 9.
 *
 * Build:
 *   cmake --build build
 *   ./build/native/examples/async_dsss_pool_demo
 */
#include "doppler/dp_complex.h"
#include <doppler/RateConverter/RateConverter_core.h>
#include <doppler/async_dsss_pool/async_dsss_pool_core.h>
#include <doppler/awgn/awgn_core.h>
#include <doppler/ber_meter/ber_meter_core.h>
#include <doppler/ccsds/ccsds_415.h>
#include <doppler/correlation/correlation_core.h>
#include <doppler/doppler_channel/doppler_channel_core.h>
#include <doppler/gold/gold_core.h>
#include <doppler/pn/pn_core.h>
#include <doppler/wfm/wfm_core.h>
#include <doppler/wfm_synth/wfm_synth_core.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Setup: the 415.1-B-1 forward link ──────────────────────────────────────
 * The point's numbers are the library's (doppler/ccsds/ccsds_415.h), at the
 * low end of the band, 2.2 GHz. Every emitter is at Es/N0 10 dB, 6 dB above
 * the link's floor, and its Doppler climbs at the point's fastest. */
#define SF DP_CCSDS_415_SF
#define FS DP_CCSDS_415_FS
#define SYM_RATE DP_CCSDS_415_SYM
#define CARRIER_HZ DP_CCSDS_415_FC_LO
#define ESN0_DB 10.0
#define LOST_CONFIRM_S 0.1
#define N_RECEIVERS 3u
#define SEED_NOISE 5u
#define TX_SPC 2    /* an emitter's samples per chip */
#define CHUNK 8192u /* emitter samples a pass through the rate converter */
#define STAGE_CAP (2u * CHUNK + 64u) /* a pass's output at FS, at most */
#define N_PUSHES 560u                /* 2.9 s */

/* The emitters: name, Doppler on arrival (Hz), offset (samples into its first
   push, so the code phases sit hundreds of chips apart), and the pushes it is
   on the air, [first, end). One table, read by the stream, the checks and the
   report. */
struct emitter
{
  const char *name;
  double      hz;
  size_t      offset;
  size_t      first, end;
};
static const struct emitter EMITTERS[] = {
  { "A", 1000.0, 200, 20, 560 },
  { "B", -1200.0, 2100, 65, 265 },
  { "C", 400.0, 200, 115, 560 },
  { "D", -600.0, 500, 335, 560 },
};
#define N_EM (sizeof EMITTERS / sizeof EMITTERS[0])

/* Symbols between the starts of two emitters' data. */
#define DATA_STEP 3000
/* The marker the BER meter detects: this many of an emitter's data symbols. */
#define MARKER 128
/* How far the push a symbol came from may misplace it, in symbols: a push is
   15 long, and the receiver's delay is a few more. */
#define SLACK 32
/* The bit error rate a receiver's data may not be shown to exceed. A wrong
   sign reads every bit wrong, another emitter's data half of them. */
#define MAX_BER 0.05

#define CHECK(cond, ...)                                                      \
  do                                                                          \
    {                                                                         \
      if (!(cond))                                                            \
        {                                                                     \
          fprintf (stderr, "FAIL: " __VA_ARGS__);                             \
          fputc ('\n', stderr);                                               \
          return 1;                                                           \
        }                                                                     \
    }                                                                         \
  while (0)

/** @brief One emitter as it arrives, clean, streamed: its payload spread at
 *  two samples a chip, the converter to the capture's rate, and its motion,
 *  which shifts the carrier and stretches the code together. */
struct source
{
  dp_ccsds_415_scene_t        s;
  size_t                      start;   /* the stream sample it arrives at */
  double                      late;    /* the chain's delay, chips */
  uint8_t                    *payload; /* lent to the synth, which borrows */
  size_t                      n_sym;   /* its length */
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
  free (e->payload);
  free (e);
}

/** @brief Open emitter @p k on a stream pushed @p push samples at a time. Its
 *  payload is its own stretch of one PN, starting k * DATA_STEP symbols in:
 *  seeds one apart would give the emitters the same bits, shifted by a few
 *  symbols. Each frame's first symbols are zeroed, the code alone. It outlasts
 * its time on the air: the synth sends it once. NULL if a stage fails. */
static struct source *
source_open (const uint8_t *code, size_t k, size_t push)
{
  const struct emitter *em = &EMITTERS[k];
  const size_t          n_sym
      = (size_t)((double)((em->end - em->first) * push) / FS * SYM_RATE) + 64;
  struct source *e = calloc (1, sizeof *e);
  if (!e)
    return NULL;
  e->s              = dp_ccsds_415_scene (CARRIER_HZ, TX_SPC, em->hz, FS);
  e->start          = em->first * push + em->offset;
  e->n_sym          = n_sym;
  const size_t skip = k * DATA_STEP;
  e->payload        = malloc (skip + n_sym);
  dp_pn_state_t *pn = dp_pn_create_mls (0, 1, 15, PN_GALOIS);
  e->syn = dp_wfm_synth_create (WFM_SYNTH_DSSS, TX_SPC * e->s.chip_rate, 0.0,
                                WFM_SYNTH_SNR_CLEAN, 0, 0, TX_SPC, 15, 0,
                                PN_GALOIS, 0.0);
  e->rc  = dp_RateConverter_create (e->s.ratio, 0);
  e->ch  = dp_doppler_channel_create (FS, CARRIER_HZ, e->s.start_ppm,
                                      e->s.rate_ppm_s);
  int ok = e->payload && pn && e->syn && e->rc && e->ch;
  if (ok)
    {
      dp_pn_generate (pn, skip + n_sym, e->payload, skip + n_sym);
      memmove (e->payload, e->payload + skip, n_sym);
      for (size_t i = 0; i < n_sym; i++)
        if (i % DP_CCSDS_415_FRAME_SYM < DP_CCSDS_415_CODE_ONLY_SYM)
          e->payload[i] = 0;
      /* The converter's delay is in its own input samples. */
      e->late = dp_RateConverter_get_group_delay (e->rc) / TX_SPC
                + dp_doppler_channel_get_delay_samples (e->ch) * e->s.chip_rate
                      / FS;
      ok = dp_wfm_synth_set_dsss_cont (e->syn, code, SF,
                                       e->s.chip_rate / SYM_RATE,
                                       WFM_DSSS_DATA_BITS, e->payload, n_sym)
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

/** @brief Add the emitter's next @p n samples to @p x. */
static void
source_add (struct source *e, float complex *x, size_t n)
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
        x[k + i] += e->stage[e->stage_pos + i];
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
holder_of (const async_dsss_receiver_status_t *st, struct source *const *src,
           size_t e, size_t push)
{
  if (st->state != ASYNC_DSSS_RX_REFINING
      && st->state != ASYNC_DSSS_RX_TRACKING)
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

/** @brief Measure an emitter's data with the library's BER meter, from the
 *  @p n symbols its receiver gave, @p at the push each came from.
 *
 *  The meter finds where the symbols lie in what the emitter sent by
 *  detecting a marker, a stretch of its data, against a false-alarm limit, or
 *  it refuses. The pushes the symbols came in say where to look. The marker's
 *  phase is the receiver's half turn, which the pool does not settle (#4041),
 *  so the errors choose neither the place nor the sign.
 *
 *  One marker is near the stream's start and one near its end. A symbol lost
 *  or repeated between them moves the second, so both must give one lag.
 *
 *  @param sign  The receiver's half turn, +1 or -1.
 *  @param ber   The bit error rate over the data symbols, the code-only ones
 *               left out and the first marker too, with its interval.
 *  @return NULL, or what is wrong. */
static const char *
read_data (const float complex *sym, const size_t *at, size_t n,
           const struct source *em, size_t push, int *sign,
           ber_interval_t *ber)
{
  const long frame = DP_CCSDS_415_FRAME_SYM;
  const long only  = DP_CCSDS_415_CODE_ONLY_SYM;
  if (!n)
    return "it gave no symbols";
  /* The symbol sent at the middle of the first push and of the last. */
  long ends[2];
  for (int i = 0; i < 2; i++)
    ends[i] = (long)((((double)at[i ? n - 1 : 0] + 0.5) * (double)push
                      - (double)em->start)
                     / FS * SYM_RATE);
  /* The first marker that is all data and surely read, and the last one. */
  long lo = ends[0] + SLACK, hi = ends[1] - SLACK - MARKER;
  if (lo % frame < only)
    lo += only - lo % frame;
  else if (lo % frame + MARKER > frame)
    lo += frame - lo % frame + only;
  if (hi % frame < only)
    hi -= hi % frame + MARKER;
  else if (hi % frame + MARKER > frame)
    hi -= hi % frame + MARKER - frame;
  if (lo + MARKER > hi)
    return "too short for two markers";
  /* The meter looks for a lag near none, so its truth starts near the
     stream's first symbol. */
  const long            base  = ends[0] > SLACK ? ends[0] - SLACK : 0;
  dp_ber_meter_state_t *meter = dp_ber_meter_create (2, 0, 0.0);
  const char           *why   = NULL;
  int                   lag[2], turn[2];
  if (!meter
      || dp_ber_meter_set_truth (meter, em->payload + base,
                                 em->n_sym - (size_t)base)
             != DP_OK)
    why = "the meter takes no truth";
  /* The first marker last: score() uses the latest. */
  for (int i = 0; !why && i < 2; i++)
    {
      const long t0 = (i ? lo : hi) - base;
      if (!dp_ber_meter_align (meter, sym, n, (size_t)t0, MARKER, 0, 2 * SLACK,
                               0.0))
        why = "its data was not found in the symbols";
      lag[i]  = dp_ber_meter_get_lag (meter);
      turn[i] = cos (dp_ber_meter_get_phase (meter)) > 0.0 ? 1 : -1;
    }
  if (!why && lag[0] != lag[1])
    why = "a symbol was lost or repeated";
  if (!why && turn[0] != turn[1])
    why = "the sign changed";
  if (!why)
    {
      const long sent = base + lag[1]; /* sent, for the first one read */
      for (long f = sent / frame * frame; f < sent + (long)n; f += frame)
        {
          const long from = f + only - sent, to = f + frame - sent;
          dp_ber_meter_score (meter, sym, n, from > 0 ? (size_t)from : 0,
                              to > 0 ? (size_t)to : 0);
        }
      *sign = turn[1];
      *ber  = dp_ber_meter_ber (meter);
      if (ber->lo >= MAX_BER)
        why = "too many of its bits are wrong";
    }
  dp_ber_meter_destroy (meter);
  return why;
}

int
main (void)
{
  uint8_t          code[SF];
  dp_gold_state_t *gd = dp_gold_create (934, 350, 567, 73, 10);
  CHECK (gd != NULL, "the Gold generator opens");
  dp_gold_generate (gd, SF, code, SF);
  dp_gold_destroy (gd);

  /* The pool. lost_confirm_s arms each receiver's release rule, which is what
     frees a receiver whose emitter left; the refine stage is on, as it is by
     default in Python. threads 0 is the pool's own choice: the result does not
     depend on it. */
  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, SF, N_RECEIVERS, CARRIER_HZ, LOST_CONFIRM_S, 0, true, FS, &why);
  CHECK (pool != NULL, "the pool opens: %s", why ? why : "no reason given");
  const size_t push   = pool->group; /* 56,000 samples, 5.1 ms */
  const double push_s = (double)push / FS;

  /* The sources: one chain an emitter, stepped only over the samples it is
     on the air, so each starts its code and data at its own first sample;
     and the noise, stepped over every sample. */
  struct source *src[N_EM];
  for (size_t k = 0; k < N_EM; k++)
    {
      src[k] = source_open (code, k, push);
      CHECK (src[k] != NULL, "emitter %s opens", EMITTERS[k].name);
    }
  dp_awgn_state_t *awg = dp_awgn_create (
      SEED_NOISE, dp_wfm_awgn_amplitude (
                      (float)(ESN0_DB - 10.0 * log10 (FS / SYM_RATE)), 1.0f));
  CHECK (awg != NULL, "the noise opens");

  /* The caller's buffers: one push, its noise, one
     receiver's symbols (grown to symbols_max_out() when a push needs
     more), and one row a push of what each receiver holds and its lock. */
  float complex *x       = malloc (push * sizeof *x);
  float complex *noise   = malloc (push * sizeof *noise);
  size_t         sym_cap = 64;
  float complex *sym     = malloc (sym_cap * sizeof *sym);
  int           *held = malloc ((size_t)N_PUSHES * N_RECEIVERS * sizeof *held);
  int *locked = malloc ((size_t)N_PUSHES * N_RECEIVERS * sizeof *locked);
  CHECK (x && noise && sym && held && locked, "the buffers allocate");
  /* What each emitter's holder gave while it was on the air with symbol lock
     and symbol timing both up, and the push each symbol came from: at most a
     symbol and a bit for each it sent. */
  float complex *own[N_EM];
  size_t        *own_at[N_EM], own_n[N_EM] = { 0 }, own_cap[N_EM];
  size_t         own_rx[N_EM] = { 0 }; /* the receiver, from 1; 0 is none */
  for (size_t k = 0; k < N_EM; k++)
    {
      own_cap[k] = src[k]->n_sym;
      own[k]     = malloc (own_cap[k] * sizeof *own[k]);
      own_at[k]  = malloc (own_cap[k] * sizeof *own_at[k]);
      CHECK (own[k] && own_at[k], "%s's symbols allocate", EMITTERS[k].name);
    }

  /* ── stream the capture, one group per push ───────────────────────────── */
  for (size_t e = 0; e < N_PUSHES; e++)
    {
      memset (x, 0, push * sizeof *x);
      for (size_t k = 0; k < N_EM; k++)
        if (e >= EMITTERS[k].first && e < EMITTERS[k].end)
          {
            const size_t at = e == EMITTERS[k].first ? EMITTERS[k].offset : 0;
            source_add (src[k], x + at, push - at);
          }
      dp_awgn_generate (awg, push, noise, push);
      for (size_t i = 0; i < push; i++)
        x[i] += noise[i];

      (void)dp_async_dsss_pool_push (pool, x, push);

      /* The caller's size for symbols(): the most any receiver emitted. */
      const size_t need = dp_async_dsss_pool_symbols_max_out (pool);
      if (need > sym_cap)
        {
          float complex *grown = realloc (sym, need * sizeof *sym);
          CHECK (grown != NULL, "the symbol buffer grows");
          sym     = grown;
          sym_cap = need;
        }
      for (size_t i = 0; i < N_RECEIVERS; i++)
        {
          const async_dsss_receiver_status_t st
              = dp_async_dsss_pool_status (pool, i);
          const int k                 = holder_of (&st, src, e, push);
          held[e * N_RECEIVERS + i]   = k;
          locked[e * N_RECEIVERS + i] = st.locked;
          const size_t n = dp_async_dsss_pool_symbols (pool, i, sym, sym_cap);
          CHECK (n <= need, "receiver %zu gave %zu symbols past the bound %zu",
                 i, n, need);
          /* An emitter's symbols are those of the first receiver to hold it,
             from the first push that ends with symbol lock and symbol timing
             both up until it leaves. Nothing is left out after that, even
             where a flag drops: a missing piece would read as lost
             symbols. */
          if (k >= 0 && !own_rx[k] && st.locked && st.sync_locked)
            own_rx[k] = i + 1;
          for (size_t m = 0; m < N_EM; m++)
            {
              if (own_rx[m] != i + 1 || e >= EMITTERS[m].end)
                continue;
              CHECK (own_n[m] + n <= own_cap[m], "%s gave more than it sent",
                     EMITTERS[m].name);
              for (size_t j = 0; j < n; j++)
                {
                  own[m][own_n[m]]      = sym[j];
                  own_at[m][own_n[m]++] = e;
                }
            }
        }
    }

  for (size_t k = 0; k < N_EM; k++)
    CHECK (!dp_wfm_synth_data_ended (src[k]->syn),
           "%s's payload ran out before it left", EMITTERS[k].name);

  /* ── the checks, on the rows ──────────────────────────────────────────── */
  const size_t settle = (size_t)(0.5 / push_s);
  const size_t gone   = (size_t)((LOST_CONFIRM_S + 0.2) / push_s);
  double       arrive_ms[N_EM], release_ms = 0.0;
  for (size_t k = 0; k < N_EM; k++)
    {
      const struct emitter *em = &EMITTERS[k];
      for (size_t e = em->first + settle; e < em->end; e++)
        {
          size_t n = 0;
          for (size_t i = 0; i < N_RECEIVERS; i++)
            n += held[e * N_RECEIVERS + i] == (int)k;
          CHECK (n == 1,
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
      CHECK (first < em->end, "%s was never held", em->name);
      /* Read at the end of the push it was first held in. */
      arrive_ms[k] = (double)(first + 1 - em->first) * push_s * 1e3;
      if (em->end < N_PUSHES)
        {
          /* Left: no receiver on it once the release has had its time. */
          for (size_t e = em->end + gone; e < N_PUSHES; e++)
            for (size_t i = 0; i < N_RECEIVERS; i++)
              CHECK (held[e * N_RECEIVERS + i] != (int)k,
                     "%s still held after it left (push %zu)", em->name, e);
          release_ms = (double)(last + 1 - em->end) * push_s * 1e3;
        }
    }

  /* Each emitter's data is its own, read with the sign its own code-only
     openings gave. It counts from when symbol timing is locked too: a
     code-only opening has no transitions to time, so symbol lock can come up
     first. */
  int            half_turn[N_EM] = { 0 };
  ber_interval_t ber[N_EM]       = { 0 };
  for (size_t k = 0; k < N_EM; k++)
    {
      const char *name = EMITTERS[k].name;
      const char *why  = read_data (own[k], own_at[k], own_n[k], src[k], push,
                                    &half_turn[k], &ber[k]);
      CHECK (why == NULL, "%s: %s", name, why);
    }

  /* A departure freed a receiver, and the newcomer took it: the first
     receiver ever to hold B is the first ever to hold D. */
  CHECK (pool->released_lost >= 1, "no receiver was released");
  size_t b_rx = N_RECEIVERS, d_rx = N_RECEIVERS;
  for (size_t i = N_RECEIVERS; i-- > 0;)
    for (size_t e = 0; e < N_PUSHES; e++)
      {
        if (held[e * N_RECEIVERS + i] == 1)
          b_rx = i;
        if (held[e * N_RECEIVERS + i] == 3)
          d_rx = i;
      }
  CHECK (b_rx < N_RECEIVERS && b_rx == d_rx,
         "D was taken by receiver %zu, not the receiver %zu B freed", d_rx,
         b_rx);
  /* Every receiver holding a signal at the end has symbol lock. */
  for (size_t i = 0; i < N_RECEIVERS; i++)
    CHECK (locked[(N_PUSHES - 1) * N_RECEIVERS + i] == 1,
           "receiver %zu not symbol-locked", i);

  for (size_t k = 0; k < N_EM; k++)
    printf ("%s: held %.0f ms after it arrived\n", EMITTERS[k].name,
            arrive_ms[k]);
  printf ("B left; receiver %zu was released %.0f ms later (%llu release(s), "
          "%llu duplicate(s)) and took D\n",
          b_rx, release_ms, (unsigned long long)pool->released_lost,
          (unsigned long long)pool->released_duplicate);
  for (size_t k = 0; k < N_EM; k++)
    printf (
        "%s: half turn %+d; with it, %zu of %zu data bits wrong, a rate of "
        "at most %.1e\n",
        EMITTERS[k].name, half_turn[k], ber[k].errors, ber[k].symbols,
        ber[k].hi);

  /* The pool owns its receivers and its search; destroy() frees them all.
     The buffers and the sources are the caller's. */
  dp_async_dsss_pool_destroy (pool);
  free (locked);
  free (held);
  free (sym);
  free (noise);
  free (x);
  dp_awgn_destroy (awg);
  for (size_t k = 0; k < N_EM; k++)
    {
      free (own_at[k]);
      free (own[k]);
      source_close (src[k]);
    }
  printf ("OK\n");
  return 0;
}
