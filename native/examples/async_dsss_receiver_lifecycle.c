/**
 * async_dsss_receiver_lifecycle.c -- the async DSSS receiver at the CCSDS
 * 415.1-B-1 point through a signal's life, in C: searching, acquisition and
 * tracking, a short fade, a departure that releases the emitter, a reset, and
 * a returning emitter acquired afresh.
 *
 * This is the C twin of
 * `src/doppler/examples/async_dsss_receiver_lifecycle.py`, which runs the same
 * timeline and asserts the same physics, with a figure. This file shows what
 * the binding does for you and therefore hides:
 *
 *   - dp_async_dsss_receiver_create_ccsds415() takes the code, the carrier,
 *     the release interval and the capture's rate; the point's other numbers
 *     are its own. The object copies what it needs: the code array is the
 *     caller's to keep only until the call returns. Refused, it returns NULL
 *     and says why.
 *   - steps() writes into a buffer the CALLER owns. The receiver reports no
 *     capacity to size it by, so the caller sizes it to the largest push it
 *     will make.
 *   - the telemetry is the receiver's: set_telemetry() registers its probes
 *     on a dp_tlm context the CALLER owns, and a memory capture keeps every
 *     record. The receiver keeps no history; the capture is the history,
 *     and the rows below are read from it.
 *   - the receiver decides that an emitter has gone (LOST); the caller
 *     decides what to do about it, here reset(), which returns it to
 *     searching.
 *   - destroy() frees the receiver's internals; the buffers are freed here.
 *
 * The waveform is not built here. The payload is doppler's PN, the emitter
 * the shipped `wfm_synth` continuous DSSS on the shipped Gold code, the rate
 * converter and the motion the shipped `RateConverter` and
 * `doppler_channel`, and the noise is the shipped awgn at the sigma
 * dp_wfm_awgn_amplitude() gives for the Es/N0. That is wfm's face of the awgn
 * primitive, dp_awgn_amplitude_for_snr(), and the function the Python twin
 * calls as wfm_awgn_amplitude. Nothing in this file spreads a chip, draws a
 * bit or computes a sigma.
 * It frames the payload as the link does: each 1,000 symbols open with 275 of
 * code alone.
 *
 * The checks are against the receiver's own telemetry, one row a push:
 *
 *   §1  Noise alone: the receiver searches and emits nothing.
 *   §2  The signal arrives: it acquires and tracks, and symbols begin only
 *       once it is tracking.
 *   §3  A 10 ms fade: in this run, tracking and the symbol lock hold through
 *       it. Lock-up time varies by draw.
 *   §4  A 0.3 s departure: the receiver goes LOST, no earlier than its confirm
 *       interval; the caller resets it, and the reset receiver is searching.
 *   §5  A returning emitter: it is acquired afresh, emits no symbols until it
 *       tracks, and emits them once it does. Both hand-overs are inside the
 *       carrier loop's own pull-in bound, which has no Python face: the
 *       twin prints the same two hand-overs, and the pair test compares.
 *
 * The bounds are physical where a bound exists (the confirm interval, and no
 * symbols before tracking). The rest are generous windows around one run.
 *
 * Both twins run one draw: the same seeds (SEED_PAYLOAD, SEED_NOISE), the
 * same sources and the same sigma, so they print the same five lines.
 * src/doppler/tests/test_c_example_pairs.py runs both and requires that.
 *
 * Build:
 *   cmake --build build
 *   ./build/native/examples/async_dsss_receiver_lifecycle
 */
#include "doppler/dp_complex.h"
#include <doppler/RateConverter/RateConverter_core.h>
#include <doppler/async_dsss_receiver/async_dsss_receiver_core.h>
#include <doppler/awgn/awgn_core.h>
#include <doppler/ccsds/ccsds_415.h>
#include <doppler/doppler_channel/doppler_channel_core.h>
#include <doppler/dp_tlm/dp_tlm_core.h>
#include <doppler/dp_tlm_capture/dp_tlm_capture_core.h>
#include <doppler/gold/gold_core.h>
#include <doppler/pn/pn_core.h>
#include <doppler/timing/timing_core.h>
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
 * low end of the band, 2.2 GHz. The emitter's Doppler starts at 1,000 Hz and
 * climbs at the point's fastest, and Es/N0 is 10 dB, 6 dB above the link's
 * floor. */
#define SF DP_CCSDS_415_SF
#define FS DP_CCSDS_415_FS
#define SYM_RATE DP_CCSDS_415_SYM
#define CARRIER_HZ DP_CCSDS_415_FC_LO
#define START_HZ 1000.0
#define ESN0_DB 10.0
#define LOST_CONFIRM_S 0.1
#define PUSH 4096u  /* samples a push into the receiver: any size will do */
#define TX_SPC 2    /* the emitter's samples per chip */
#define CHUNK 8192u /* emitter samples a pass through the rate converter */
#define STAGE_CAP (2u * CHUNK + 64u) /* a pass's output at FS, at most */
/* The Python twin's draw. */
#define SEED_PAYLOAD 1u
#define SEED_NOISE 2u

/* The timeline, in pushes: `on` carries the signal, `off` is noise
   alone. One table, read by the signal, the checks and the report. */
struct segment
{
  int    on;
  size_t pushes;
};
static const struct segment TIMELINE[] = {
  { 0, 500 },  /* 186 ms of noise: the search decides three times */
  { 1, 3000 }, /* 1.1 s: acquire, track, and let the lock come up */
  { 0, 27 },   /* 10 ms fade: shorter than the lock detectors' memory */
  { 1, 270 },  /* 100 ms back on the air */
  { 0, 800 },  /* 0.3 s: the emitter leaves, longer than the confirm time */
  { 1, 2700 }, /* a returning emitter, on the air for 1 s */
};
#define N_SEG (sizeof TIMELINE / sizeof TIMELINE[0])

/** @brief One push, as the receiver's records left it. */
struct row
{
  int    state;       /* where the receiver is: "rx.state" */
  int    locked;      /* the symbol-lock flag: "rx.sym.locked" */
  int    code_locked; /* the code-lock flag: "rx.code.locked" */
  double metric;      /* the lock metric: "rx.sym.lock" */
  size_t symbols; /* symbols that push emitted: its "rx.sym.lock" records */
  double handover_hz; /* the Doppler the chain was built from */
};

/** @brief The rows, from the capture's records.
 *
 *  Each probe reports at its own rate: the state once a push, the symbol
 *  lock once a symbol, the code lock once a discriminator update. Records
 *  arrive in emission order, each stamped with its push's first sample, so a
 *  push's row is the values the records left as the next push began, carried
 *  over pushes a probe wrote nothing in. Returns the pushes that reported a
 *  state. */
static size_t
rows_from (const dp_tlm_t *tlm, const dp_tlm_rec_t *rec, size_t n_rec,
           struct row *rows, size_t n_pushes)
{
  const int  id_state  = dp_tlm_probe_id (tlm, "rx.state");
  const int  id_locked = dp_tlm_probe_id (tlm, "rx.sym.locked");
  const int  id_code   = dp_tlm_probe_id (tlm, "rx.code.locked");
  const int  id_metric = dp_tlm_probe_id (tlm, "rx.sym.lock");
  const int  id_ho     = dp_tlm_probe_id (tlm, "rx.handover_hz");
  struct row cur       = { 0, 0, 0, 0.0, 0, 0.0 };
  size_t     k = 0, states = 0;
  for (size_t i = 0; i < n_rec; i++)
    {
      for (; k < rec[i].n / PUSH && k < n_pushes; k++, cur.symbols = 0)
        rows[k] = cur;
      const int   id = rec[i].probe;
      const float v  = rec[i].value;
      if (id == id_state)
        {
          cur.state = (int)v;
          states++;
        }
      else if (id == id_locked)
        cur.locked = v > 0.5f;
      else if (id == id_code)
        cur.code_locked = v > 0.5f;
      else if (id == id_metric)
        {
          cur.metric = v;
          cur.symbols++; /* the metric reports once an emitted symbol */
        }
      else if (id == id_ho)
        cur.handover_hz = v;
    }
  for (; k < n_pushes; k++, cur.symbols = 0)
    rows[k] = cur;
  return states;
}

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

/** @brief The first index in [lo, hi) whose lock flag equals @p want, or
 *  @p hi when there is none. */
static size_t
first_locked (const struct row *r, size_t lo, size_t hi, int want)
{
  for (size_t i = lo; i < hi; i++)
    if (r[i].locked == want)
      return i;
  return hi;
}

/** @brief The first index in [lo, hi) in the @p want state, or @p hi. */
static size_t
first_state (const struct row *r, size_t lo, size_t hi, int want)
{
  for (size_t i = lo; i < hi; i++)
    if (r[i].state == want)
      return i;
  return hi;
}

/** @brief Whether every push in [lo, hi) is in the tracking state. */
static int
all_tracking (const struct row *r, size_t lo, size_t hi)
{
  for (size_t i = lo; i < hi; i++)
    if (r[i].state != DP_ASYNC_DSSS_RX_TRACKING)
      return 0;
  return 1;
}

/** @brief The emitter's Doppler at push @p k's first sample, Hz. */
static double
emitter_hz (size_t k)
{
  return START_HZ + DP_CCSDS_415_R_ENV_HZ_S * ((double)(k * PUSH) / FS);
}

/** @brief The emitter as it arrives, streamed: the synth, clean, at two
 *  samples a chip; the converter to the capture's rate; and the motion,
 *  which shifts the carrier and stretches the code together. */
struct emitter
{
  uint8_t                    *payload; /* lent to the synth, which borrows */
  dp_wfm_synth_state_t       *syn;
  dp_RateConverter_state_t   *rc;
  dp_doppler_channel_state_t *ch;
  float complex               clean[CHUNK];
  float complex               conv[STAGE_CAP];
  float complex               stage[STAGE_CAP]; /* output not yet used */
  size_t                      stage_len, stage_pos;
};

static void
emitter_close (struct emitter *e)
{
  if (!e)
    return;
  dp_wfm_synth_destroy (e->syn);
  dp_RateConverter_destroy (e->rc);
  dp_doppler_channel_destroy (e->ch);
  free (e->payload);
  free (e);
}

/** @brief Open the emitter with @p n_sym symbols of payload: a PN, each
 *  frame's first symbols zeroed, the code alone. NULL if a stage fails. */
static struct emitter *
emitter_open (const uint8_t *code, size_t n_sym)
{
  const dp_ccsds_415_scene_t s
      = dp_ccsds_415_scene (CARRIER_HZ, TX_SPC, START_HZ, FS);
  struct emitter *e = calloc (1, sizeof *e);
  if (!e)
    return NULL;
  e->payload        = malloc (n_sym);
  dp_pn_state_t *pn = dp_pn_create_mls (0, SEED_PAYLOAD, 15, DP_PN_GALOIS);
  e->syn = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, TX_SPC * s.chip_rate, 0.0,
                                DP_WFM_SYNTH_SNR_CLEAN, 0, 0, TX_SPC, 15, 0,
                                DP_PN_GALOIS, 0.0);
  e->rc  = dp_RateConverter_create (s.ratio, 0);
  e->ch
      = dp_doppler_channel_create (FS, CARRIER_HZ, s.start_ppm, s.rate_ppm_s);
  int ok = e->payload && pn && e->syn && e->rc && e->ch;
  if (ok)
    {
      dp_pn_generate (pn, n_sym, e->payload, n_sym);
      for (size_t i = 0; i < n_sym; i++)
        if (i % DP_CCSDS_415_FRAME_SYM < DP_CCSDS_415_CODE_ONLY_SYM)
          e->payload[i] = 0;
      ok = dp_wfm_synth_set_dsss_cont (e->syn, code, SF,
                                       s.chip_rate / SYM_RATE,
                                       DP_WFM_DSSS_DATA_BITS, e->payload, n_sym)
           == 0;
    }
  dp_pn_destroy (pn);
  if (!ok)
    {
      emitter_close (e);
      return NULL;
    }
  return e;
}

/** @brief The emitter's next PUSH samples, into @p out. */
static void
emitter_next (struct emitter *e, float complex *out)
{
  for (size_t k = 0; k < PUSH;)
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
      const size_t take = left < PUSH - k ? left : PUSH - k;
      memcpy (out + k, e->stage + e->stage_pos, take * sizeof *out);
      e->stage_pos += take;
      k += take;
    }
}

int
main (void)
{
  uint8_t          code[SF];
  dp_gold_state_t *gd = dp_gold_create (934, 350, 567, 73, 10);
  CHECK (gd != NULL, "the Gold generator opens");
  dp_gold_generate (gd, SF, code, SF);
  dp_gold_destroy (gd);

  size_t n_pushes = 0;
  for (size_t s = 0; s < N_SEG; s++)
    n_pushes += TIMELINE[s].pushes;

  /* The sources. The emitter runs on through every cut, unheard, so its code
     and data keep time with the receiver. Its payload outlasts the capture:
     the synth sends it once. */
  const size_t n_sym
      = (size_t)((double)n_pushes * (PUSH / FS) * SYM_RATE) + 64;
  struct emitter  *em  = emitter_open (code, n_sym);
  dp_awgn_state_t *awg = dp_awgn_create (
      SEED_NOISE, dp_wfm_awgn_amplitude (
                      (float)(ESN0_DB - 10.0 * log10 (FS / SYM_RATE)), 1.0f));
  CHECK (em && awg, "the emitter and the noise open");

  /* The receiver. The release rule is armed by the confirm interval; the
     refine stage is on, as it is by default in Python. */
  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, SF, CARRIER_HZ, LOST_CONFIRM_S, true, FS, &why);
  CHECK (rx != NULL, "the receiver opens: %s", why ? why : "no reason given");

  /* The telemetry. set_telemetry() registers every probe the receiver and
     its loops publish, under "rx."; the memory capture opens after it, since
     the probes set its bound, and keeps every record. dp_tlm_set_now() at
     each push stamps the records with the push's first sample, and drains
     the push before. */
  dp_tlm_t *tlm = dp_tlm_create (1u << 12);
  CHECK (tlm != NULL, "the telemetry context opens");
  CHECK (dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1) == DP_OK,
         "the receiver's telemetry attaches");
  dp_sample_clock_t clk;
  dp_sample_clock_init (&clk, FS, 0);
  dp_tlm_capture_t *cap = dp_tlm_capture_open_memory (tlm, PUSH, &clk);
  CHECK (cap != NULL, "the capture opens");

  /* The caller's buffers. steps_max_out() for one push is the most that push
     can deliver, so sized to it no call holds or refuses its input. The rows
     are one per push of the whole timeline. */
  const size_t   syms_cap = dp_async_dsss_receiver_steps_max_out (rx, PUSH);
  float complex *x        = malloc (PUSH * sizeof *x);
  float complex *sig      = malloc (PUSH * sizeof *sig);
  float complex *syms     = malloc (syms_cap * sizeof *syms);
  struct row    *rows     = malloc (n_pushes * sizeof *rows);
  CHECK (x && sig && syms && rows, "the buffers allocate");

  /* ── stream the timeline ──────────────────────────────────────────────── */
  size_t k = 0, emitted = 0;
  for (size_t s = 0; s < N_SEG; s++)
    for (size_t e = 0; e < TIMELINE[s].pushes; e++, k++)
      {
        emitter_next (em, sig);
        dp_awgn_generate (awg, PUSH, x, PUSH);
        if (TIMELINE[s].on)
          for (size_t i = 0; i < PUSH; i++)
            x[i] += sig[i];

        dp_tlm_set_now (tlm, (uint64_t)k * PUSH);
        emitted += dp_async_dsss_receiver_steps (rx, x, PUSH, syms, syms_cap);
        /* The receiver has decided the emitter is gone. The caller acts on
           it: reset() returns the receiver to searching. */
        if (dp_async_dsss_receiver_get_lost (rx))
          dp_async_dsss_receiver_reset (rx);
      }
  /* The synth sends the payload once, then silence: had it run dry, the
     return would be no signal at all. */
  CHECK (!dp_wfm_synth_data_ended (em->syn),
         "the payload ran out before the run ended");
  /* The last push's boundary. DP_OK means no record was dropped. */
  CHECK (dp_tlm_capture_close (cap) == DP_OK, "the capture lost records");
  const size_t states = rows_from (tlm, dp_tlm_capture_records (cap),
                                   dp_tlm_capture_count (cap), rows, n_pushes);
  CHECK (states == n_pushes, "%zu of %zu pushes reported a state", states,
         n_pushes);
  /* The lock metric reports once an emitted symbol: its records count them. */
  size_t counted = 0;
  for (size_t i = 0; i < n_pushes; i++)
    counted += rows[i].symbols;
  CHECK (counted == emitted,
         "%zu symbols counted from the records, %zu "
         "emitted",
         counted, emitted);

  /* ── the checks, on the rows ──────────────────────────────────────────── */
  size_t seg_at[N_SEG + 1];
  seg_at[0] = 0;
  for (size_t s = 0; s < N_SEG; s++)
    seg_at[s + 1] = seg_at[s] + TIMELINE[s].pushes;

  const size_t on_at  = seg_at[1]; /* the first arrival */
  const size_t fade   = seg_at[2]; /* the short fade */
  const size_t depart = seg_at[4]; /* the departure */
  const size_t back   = seg_at[5]; /* the return */

  const double ms = 1e3 * PUSH / FS; /* one push, ms */

  /* §1 and §2: searching first, symbols only once tracking. */
  size_t first = first_state (rows, 0, n_pushes, DP_ASYNC_DSSS_RX_TRACKING);
  CHECK (first < n_pushes, "the receiver never reached tracking");
  for (size_t i = 0; i < on_at; i++)
    CHECK (rows[i].state == DP_ASYNC_DSSS_RX_SEARCHING,
           "left searching before the signal arrived (push %zu)", i);
  double acquire_ms = (double)(first - on_at) * ms;
  printf ("§1  noise alone for %.0f ms: searching, no symbols\n",
          (double)on_at * ms);
  size_t lock_up = first_locked (rows, on_at, n_pushes, 1);
  printf ("§2  arrival to tracking: %.0f ms, handed over at %.0f Hz (the "
          "emitter at %.0f Hz); symbol lock up %.0f ms after arrival\n",
          acquire_ms, rows[first].handover_hz, emitter_hz (first),
          (double)(lock_up - on_at) * ms);
  CHECK (acquire_ms > 5.0 && acquire_ms < 500.0, "arrival to tracking %.0f ms",
         acquire_ms);
  for (size_t i = 0; i < first; i++)
    CHECK (rows[i].symbols == 0, "symbols emitted before tracking (push %zu)",
           i);

  /* §3: the lock is up before the fade, and from the first tracking push to
     the departure the receiver tracks, the lock stays up, and nothing enters
     LOST. The fade is inside that stretch, so one check covers it. */
  CHECK (rows[fade - 1].locked == 1, "the lock was not up before the fade");
  CHECK (all_tracking (rows, first, depart),
         "left tracking before the departure");
  CHECK (first_locked (rows, fade, depart, 0) == depart,
         "the symbol lock fell before the departure");
  CHECK (first_state (rows, first, depart, DP_ASYNC_DSSS_RX_LOST) == depart,
         "entered LOST before the departure");
  printf ("§3  a %.0f ms fade: tracking and the symbol lock held\n",
          (double)(seg_at[3] - fade) * ms);

  /* §4: the departure releases the emitter. LOST comes only after the confirm
     interval, since both flags must be down for longer than that first. */
  size_t released = first_state (rows, depart, back, DP_ASYNC_DSSS_RX_LOST);
  CHECK (released < back, "the departure never released the emitter");
  double release_ms = (double)(released - depart) * ms;
  CHECK ((double)(released - depart) * PUSH / FS >= LOST_CONFIRM_S,
         "released %.0f ms after departure, before the confirm interval",
         release_ms);
  /* The receiver reads both flags as a push ends, and releases on the push
     that takes them past the confirm interval: that many pushes, the last of
     them the release, each ended with both down. */
  const size_t confirm = (size_t)(LOST_CONFIRM_S / (PUSH / FS)) + 1;
  for (size_t i = released + 1 - confirm; i <= released; i++)
    CHECK (!rows[i].locked && !rows[i].code_locked,
           "a lock flag was up during the confirm interval (push %zu)", i);
  for (size_t i = released + 1; i < back; i++)
    CHECK (rows[i].state == DP_ASYNC_DSSS_RX_SEARCHING,
           "left searching during the gap after the reset (push %zu)", i);
  printf ("§4  departure: released %.0f ms later, after the %.0f ms confirm "
          "interval\n",
          release_ms, 1e3 * LOST_CONFIRM_S);

  /* §5: the returning emitter is acquired afresh. It emits no symbols until
     it tracks, and it tracks again within the bound. */
  size_t reacq = first_state (rows, back, n_pushes, DP_ASYNC_DSSS_RX_TRACKING);
  CHECK (reacq < n_pushes, "the returning emitter was never acquired");
  for (size_t i = released + 1; i < reacq; i++)
    CHECK (rows[i].symbols == 0,
           "symbols emitted before the returning emitter was tracked (push "
           "%zu)",
           i);
  double return_ms = (double)(reacq - back) * ms;
  CHECK (return_ms > 5.0 && return_ms < 500.0,
         "re-acquired %.0f ms after the return", return_ms);
  size_t syms_after = 0;
  for (size_t i = reacq; i < n_pushes; i++)
    syms_after += rows[i].symbols;
  CHECK (syms_after > 0, "no symbols after re-acquiring");
  CHECK (rows[n_pushes - 1].locked, "the return never reached symbol lock");
  /* The hand-over, both times: the refine leaves the tracker an offset the
     carrier loop pulls in within its normal lock time. The bound follows from
     the loop's bandwidth, which the receiver sizes at the point's floor. The
     search's own seed can be hundreds of Hz out. */
  const dp_ccsds_415_point_t p          = dp_ccsds_415_point (CARRIER_HZ, FS);
  const double               pull_in_hz = DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (
      dp_async_dsss_receiver_carrier_bn (p.cn0_dbhz, p.chip_rate, p.code_len),
      p.chip_rate, p.code_len);
  const size_t handed[2] = { first, reacq };
  for (int i = 0; i < 2; i++)
    CHECK (fabs (rows[handed[i]].handover_hz - emitter_hz (handed[i]))
               <= pull_in_hz,
           "handed over at %.0f Hz, the emitter at %.0f Hz, past the loop's "
           "%.2f Hz",
           rows[handed[i]].handover_hz, emitter_hz (handed[i]), pull_in_hz);
  printf ("§5  the return: re-acquired %.0f ms after it began, handed over at "
          "%.0f Hz (the emitter at %.0f Hz); %zu symbols since\n",
          return_ms, rows[reacq].handover_hz, emitter_hz (reacq), syms_after);

  /* The receiver owns its internals; destroy() frees them. The buffers, the
     capture and the context are the caller's, and the caller frees them,
     the receiver first: it borrows the context until then. */
  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_capture_destroy (cap);
  dp_tlm_destroy (tlm);
  free (rows);
  free (syms);
  free (sig);
  free (x);
  dp_awgn_destroy (awg);
  emitter_close (em);
  printf ("OK\n");
  return 0;
}
