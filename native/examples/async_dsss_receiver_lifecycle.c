/**
 * async_dsss_receiver_lifecycle.c -- the async DSSS receiver at the CCSDS
 * 415.1-B-1 point through a signal's life, in C: searching, acquisition and
 * tracking, a short fade, a departure that releases the emitter, and a
 * returning emitter acquired afresh.
 *
 * This is the C twin of
 * `src/doppler/examples/async_dsss_receiver_lifecycle.py`, which runs the same
 * timeline and asserts the same physics, with a figure. This file shows what
 * the binding does for you and therefore hides:
 *
 *   - dp_async_dsss_receiver_create_ccsds415() takes the code, the carrier,
 *     the hold time and the capture's rate; the point's other numbers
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
 *   - the caller does nothing when the emitter goes: past the hold time the
 *     receiver lets go and searches again.
 *   - destroy() frees the receiver's internals; the buffers are freed here.
 *
 * The waveform is not built here. The composer spreads frame after frame of
 * dp_ccsds_415_frame_desc() on the shipped Gold code, each with the next bits
 * of a PN as its data, and moves the emitter. The rate converter is the
 * shipped `RateConverter`, and the noise is the shipped awgn at the sigma
 * dp_wfm_awgn_amplitude() gives for the Es/N0. That is wfm's face of the awgn
 * primitive, dp_awgn_amplitude_for_snr(), and the function the Python twin
 * calls as wfm_awgn_amplitude. Nothing in this file spreads a chip, draws a
 * bit or computes a sigma.
 *
 * The checks are against the receiver's own telemetry, one row a push:
 *
 *   §1  Noise alone: the receiver searches and emits nothing.
 *   §2  The signal arrives: it acquires and tracks, and symbols begin only
 *       once it is tracking.
 *   §3  A 10 ms fade: in this run, tracking and the symbol lock hold through
 *       it. Lock-up time varies by draw.
 *   §4  A 0.3 s departure: the receiver lets go, no earlier than its hold
 *       time, and is searching again.
 *   §5  A returning emitter: it is acquired afresh, emits no symbols until it
 *       tracks, and emits them once it does. Both hand-overs are inside the
 *       carrier loop's own pull-in bound, which has no Python face: the
 *       twin prints the same two hand-overs, and the pair test compares.
 *   §6  The frames: the receiver finds and checks them by itself.
 *
 * The bounds are physical where a bound exists (the hold time, and no
 * symbols before tracking). The rest are generous windows around one run.
 *
 * Both twins run one draw: the same seeds (SEED_DATA, SEED_NOISE), the
 * same sources and the same sigma, so they print the same six lines.
 * src/doppler/tests/test_c_example_pairs.py runs both and requires that.
 *
 * Build:
 *   cmake --build build
 *   ./build/native/examples/async_dsss_receiver_lifecycle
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
 * low end of the band, 2.2 GHz. The emitter's Doppler starts at 1,000 Hz and
 * climbs at the point's fastest, and Es/N0 is 10 dB, 6 dB above the link's
 * floor. */
#define SF DP_CCSDS_415_SF
#define FS DP_CCSDS_415_FS
#define SYM_RATE DP_CCSDS_415_SYM_TEST
#define CARRIER_HZ DP_CCSDS_415_FC_LO
#define START_HZ 1000.0
#define ESN0_DB 10.0
#define FADE_HOLD_S 0.1
#define PUSH 4096u  /* samples a push into the receiver: any size will do */
#define TX_SPC 2    /* the emitter's samples per chip */
#define CHUNK 8192u /* emitter samples a pass through the rate converter */
#define STAGE_CAP (2u * CHUNK + 64u) /* a pass's output at FS, at most */
#define OCTETS 16u /* data octets in each frame, which is then 0.2 s long */
/* The Python twin's draw. */
#define SEED_DATA 1u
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
  { 0, 800 },  /* 0.3 s: the emitter leaves, longer than the hold time */
  { 1, 2700 }, /* a returning emitter, on the air for 1 s */
};
#define N_SEG (sizeof TIMELINE / sizeof TIMELINE[0])

/** @brief One push, as the receiver's records left it. */
struct row
{
  int    state;   /* where the receiver is: "rx.state" */
  int    locked;  /* the symbol-lock flag: "rx.sym.locked" */
  size_t symbols; /* symbols that push emitted: its "rx.sym.lock" records */
  double handover_hz; /* the Doppler the chain was built from */
};

/** @brief The rows, from the capture's records.
 *
 *  Each record carries the input sample on which what it reports happened,
 *  so it belongs to the push that holds that sample. Each probe reports at its
 *  own rate: a state or a flag when it changes and at the end of the capture,
 *  the lock metric once a symbol. One probe's records are in order, two
 *  probes' need not be, so a push first gets the last value of each in it,
 *  and then a push that a probe wrote nothing in takes the one before. Returns
 *  the last push that reported a state. */
static size_t
rows_from (const dp_tlm_t *tlm, const dp_tlm_rec_t *rec, size_t n_rec,
           struct row *rows, size_t n_pushes)
{
  const int id_state  = dp_tlm_probe_id (tlm, "rx.state");
  const int id_locked = dp_tlm_probe_id (tlm, "rx.sym.locked");
  const int id_metric = dp_tlm_probe_id (tlm, "rx.sym.lock");
  const int id_ho     = dp_tlm_probe_id (tlm, "rx.handover_hz");
  size_t    last      = 0;
  /* -1 and NaN: nothing in this push. */
  for (size_t k = 0; k < n_pushes; k++)
    rows[k] = (struct row){ -1, -1, 0, NAN };
  for (size_t i = 0; i < n_rec; i++)
    {
      const size_t k = (size_t)(rec[i].n / PUSH);
      if (k >= n_pushes)
        continue;
      const int   id = rec[i].probe;
      const float v  = rec[i].value;
      if (id == id_state)
        {
          rows[k].state = (int)v;
          last          = k;
        }
      else if (id == id_locked)
        rows[k].locked = v > 0.5f;
      else if (id == id_metric)
        rows[k].symbols++; /* the metric reports once an emitted symbol */
      else if (id == id_ho)
        rows[k].handover_hz = v;
    }
  struct row was = { 0, 0, 0, 0.0 };
  for (size_t k = 0; k < n_pushes; k++)
    {
      if (rows[k].state < 0)
        rows[k].state = was.state;
      if (rows[k].locked < 0)
        rows[k].locked = was.locked;
      if (isnan (rows[k].handover_hz))
        rows[k].handover_hz = was.handover_hz;
      was = rows[k];
    }
  return last;
}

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

/** @brief The emitter as it arrives, streamed: the composer's, clean, at two
 *  samples a chip and in motion, which shifts the carrier and stretches the
 *  code together; and the converter to the capture's rate. */
struct emitter
{
  dp_wfm_compose_state_t   *scene;
  dp_RateConverter_state_t *rc;
  float complex             clean[CHUNK];
  float complex             stage[STAGE_CAP]; /* output not yet used */
  size_t                    stage_len, stage_pos;
};

static void
emitter_close (struct emitter *e)
{
  if (!e)
    return;
  dp_wfm_compose_destroy (e->scene);
  dp_RateConverter_destroy (e->rc);
  free (e);
}

/** @brief Open the emitter with more frames than fill @p n_sym symbols, their
 *  data a PN. NULL if a stage fails. */
static struct emitter *
emitter_open (const uint8_t *code, size_t n_sym)
{
  const dp_ccsds_415_scene_t s
      = dp_ccsds_415_scene (CARRIER_HZ, TX_SPC, START_HZ, FS);
  dp_ccsds_415_frame_t frame;
  struct emitter      *e = calloc (1, sizeof *e);
  if (!e || dp_ccsds_415_frame_desc (&frame, NULL, OCTETS, NULL) != 0)
    return e;
  dp_wfm_source_t src = {
    .type         = DP_WFM_SYNTH_DSSS,
    .sps          = TX_SPC,
    .symbol_rate  = SYM_RATE,
    .data_code    = { .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = SF },
    .frame        = &frame.desc,
    .data         = { .kind     = DP_WFM_SEQ_PN,
                      .seed     = SEED_DATA,
                      .reg_bits = 15,
                      .len      = n_sym / (8 * OCTETS) * (8 * OCTETS) },
    .snr          = DP_WFM_SYNTH_SNR_CLEAN,
    .carrier_hz   = CARRIER_HZ,
    .doppler      = s.start_ppm,
    .doppler_rate = s.rate_ppm_s,
  };
  const dp_wfm_segment_t seg
      = { .sources = &src, .n_sources = 1, .fs = TX_SPC * s.chip_rate };
  e->scene = dp_wfm_compose_create (&seg, 1, 0, 0);
  e->rc    = dp_RateConverter_create (s.ratio, 0);
  return e;
}

/** @brief The emitter's next PUSH samples, into @p out. False once its frames
 *  have run out. */
static bool
emitter_next (struct emitter *e, float complex *out)
{
  for (size_t k = 0; k < PUSH;)
    {
      if (e->stage_pos == e->stage_len)
        {
          const size_t m = dp_wfm_compose_execute (e->scene, e->clean, CHUNK);
          if (m == 0)
            return false;
          /* Its length varies by a sample from call to call: the rate is
             fractional. */
          e->stage_len = dp_RateConverter_execute (e->rc, e->clean, m,
                                                   e->stage, STAGE_CAP);
          e->stage_pos = 0;
        }
      const size_t left = e->stage_len - e->stage_pos;
      const size_t take = left < PUSH - k ? left : PUSH - k;
      memcpy (out + k, e->stage + e->stage_pos, take * sizeof *out);
      e->stage_pos += take;
      k += take;
    }
  return true;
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

  size_t n_pushes = 0;
  for (size_t s = 0; s < N_SEG; s++)
    n_pushes += TIMELINE[s].pushes;

  /* The sources. The emitter runs on through every cut, unheard, so its code
     and data keep time with the receiver. */
  const size_t     n_sym = (size_t)((double)n_pushes * (PUSH / FS) * SYM_RATE);
  struct emitter  *em    = emitter_open (code, n_sym);
  dp_awgn_state_t *awg   = dp_awgn_create (
      SEED_NOISE, dp_wfm_awgn_amplitude (
                      (float)(ESN0_DB - 10.0 * log10 (FS / SYM_RATE)), 1.0f));
  DP_REQUIRE_FMT (em && em->scene && em->rc && awg,
                  "the emitter and the noise open");

  /* The receiver. It lets go once its symbol lock has been down for the hold
     time, which this example makes shorter than the 0.3 s it comes with. */
  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, SF, CARRIER_HZ, FS, DP_CCSDS_415_SYM_TEST, true, &why);
  DP_REQUIRE_FMT (
      rx && dp_async_dsss_receiver_set_fade_hold_s (rx, FADE_HOLD_S) == DP_OK,
      "the receiver opens: %s", why ? why : "no reason given");

  /* The telemetry. set_telemetry() registers every probe the receiver and
     its loops publish, under "rx."; the memory capture opens after it, since
     the probes set its bound, and keeps every record. dp_tlm_set_now() gives
     each push's first sample its number, and drains the push before. */
  dp_tlm_t *tlm = dp_tlm_create (1u << 12);
  DP_REQUIRE_FMT (tlm != NULL, "the telemetry context opens");
  DP_REQUIRE_FMT (dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1)
                      == DP_OK,
                  "the receiver's telemetry attaches");
  dp_sample_clock_t clk;
  dp_sample_clock_init (&clk, FS, 0);
  dp_tlm_capture_t *cap = dp_tlm_capture_open_memory (tlm, PUSH, &clk);
  DP_REQUIRE_FMT (cap != NULL, "the capture opens");

  /* The caller's buffers. steps_max_out() for one push is the most that push
     can deliver, so sized to it no call holds or refuses its input. The rows
     are one per push of the whole timeline. */
  const size_t   syms_cap = dp_async_dsss_receiver_steps_max_out (rx, PUSH);
  float complex *x        = malloc (PUSH * sizeof *x);
  float complex *sig      = malloc (PUSH * sizeof *sig);
  float complex *syms     = malloc (syms_cap * sizeof *syms);
  struct row    *rows     = malloc (n_pushes * sizeof *rows);
  DP_REQUIRE_FMT (x && sig && syms && rows, "the buffers allocate");

  /* ── stream the timeline ──────────────────────────────────────────────── */
  size_t k = 0, emitted = 0;
  size_t frames[N_SEG] = { 0 }; /* read in each segment */
  for (size_t s = 0; s < N_SEG; s++)
    for (size_t e = 0; e < TIMELINE[s].pushes; e++, k++)
      {
        DP_REQUIRE_FMT (emitter_next (em, sig), "the frames ran out");
        dp_awgn_generate (awg, PUSH, x, PUSH);
        if (TIMELINE[s].on)
          for (size_t i = 0; i < PUSH; i++)
            x[i] += sig[i];

        dp_tlm_set_now (tlm, (uint64_t)k * PUSH);
        emitted += dp_async_dsss_receiver_steps (rx, x, PUSH, syms, syms_cap);
        frames[s] += dp_async_dsss_receiver_frames_max_out (rx);
      }
  /* The last push's boundary. DP_OK means no record was dropped. */
  DP_REQUIRE_FMT (dp_tlm_capture_close (cap) == DP_OK,
                  "the capture lost records");
  const size_t last = rows_from (tlm, dp_tlm_capture_records (cap),
                                 dp_tlm_capture_count (cap), rows, n_pushes);
  DP_REQUIRE_FMT (last == n_pushes - 1,
                  "the last state is push %zu's, of %zu pushes", last,
                  n_pushes);
  /* The lock metric reports once an emitted symbol: its records count them. */
  size_t counted = 0;
  for (size_t i = 0; i < n_pushes; i++)
    counted += rows[i].symbols;
  DP_REQUIRE_FMT (counted == emitted,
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
  DP_REQUIRE_FMT (first < n_pushes, "the receiver never reached tracking");
  for (size_t i = 0; i < on_at; i++)
    DP_REQUIRE_FMT (rows[i].state == DP_ASYNC_DSSS_RX_SEARCHING,
                    "left searching before the signal arrived (push %zu)", i);
  double acquire_ms = (double)(first - on_at) * ms;
  printf ("§1  noise alone for %.0f ms: searching, no symbols\n",
          (double)on_at * ms);
  size_t lock_up = first_locked (rows, on_at, n_pushes, 1);
  printf ("§2  arrival to tracking: %.0f ms, handed over at %.0f Hz (the "
          "emitter at %.0f Hz); symbol lock up %.0f ms after arrival\n",
          acquire_ms, rows[first].handover_hz, emitter_hz (first),
          (double)(lock_up - on_at) * ms);
  DP_REQUIRE_FMT (acquire_ms > 5.0 && acquire_ms < 500.0,
                  "arrival to tracking %.0f ms", acquire_ms);
  for (size_t i = 0; i < first; i++)
    DP_REQUIRE_FMT (rows[i].symbols == 0,
                    "symbols emitted before tracking (push %zu)", i);

  /* §3: the lock is up before the fade, and from the first tracking push to
     the departure the receiver tracks and the lock stays up. The fade is
     inside that stretch, so one check covers it. */
  DP_REQUIRE_FMT (rows[fade - 1].locked == 1,
                  "the lock was not up before the fade");
  DP_REQUIRE_FMT (all_tracking (rows, first, depart),
                  "left tracking before the departure");
  DP_REQUIRE_FMT (first_locked (rows, fade, depart, 0) == depart,
                  "the symbol lock fell before the departure");
  printf ("§3  a %.0f ms fade: tracking and the symbol lock held\n",
          (double)(seg_at[3] - fade) * ms);

  /* §4: the departure releases the emitter, only after the hold time, since
     the symbol lock must be down for longer than that first. */
  size_t released
      = first_state (rows, depart, back, DP_ASYNC_DSSS_RX_SEARCHING);
  DP_REQUIRE_FMT (released < back, "the departure never released the emitter");
  double release_ms = (double)(released - depart) * ms;
  DP_REQUIRE_FMT ((double)(released - depart) * PUSH / FS >= FADE_HOLD_S,
                  "released %.0f ms after departure, before the hold time",
                  release_ms);
  /* The receiver reads the symbol lock after every code period and lets go
     once it has been down for longer than the hold time. That can begin and
     end inside a push, so the whole pushes in the hold time, the last of
     them the release, each ended with it down. The code lock may still be
     up: a receiver that searches again by itself does not ask it. */
  const size_t confirm = (size_t)(FADE_HOLD_S / (PUSH / FS));
  for (size_t i = released + 1 - confirm; i <= released; i++)
    DP_REQUIRE_FMT (!rows[i].locked,
                    "the symbol lock was up during the hold time (push %zu)",
                    i);
  for (size_t i = released; i < back; i++)
    DP_REQUIRE_FMT (
        rows[i].state == DP_ASYNC_DSSS_RX_SEARCHING,
        "left searching during the gap after the release (push %zu)", i);
  printf ("§4  departure: released %.0f ms later, after the %.0f ms hold "
          "time\n",
          release_ms, 1e3 * FADE_HOLD_S);

  /* §5: the returning emitter is acquired afresh. It emits no symbols until
     it tracks, and it tracks again within the bound. */
  size_t reacq = first_state (rows, back, n_pushes, DP_ASYNC_DSSS_RX_TRACKING);
  DP_REQUIRE_FMT (reacq < n_pushes,
                  "the returning emitter was never acquired");
  for (size_t i = released + 1; i < reacq; i++)
    DP_REQUIRE_FMT (
        rows[i].symbols == 0,
        "symbols emitted before the returning emitter was tracked (push "
        "%zu)",
        i);
  double return_ms = (double)(reacq - back) * ms;
  DP_REQUIRE_FMT (return_ms > 5.0 && return_ms < 500.0,
                  "re-acquired %.0f ms after the return", return_ms);
  size_t syms_after = 0;
  for (size_t i = reacq; i < n_pushes; i++)
    syms_after += rows[i].symbols;
  DP_REQUIRE_FMT (syms_after > 0, "no symbols after re-acquiring");
  DP_REQUIRE_FMT (rows[n_pushes - 1].locked,
                  "the return never reached symbol lock");
  /* The hand-over, both times: the refine leaves the tracker an offset the
     carrier loop pulls in within its normal lock time. The bound follows from
     the loop's bandwidth, which the receiver sizes at the point's floor. The
     search's own seed can be hundreds of Hz out. */
  const dp_ccsds_415_point_t p
      = dp_ccsds_415_point (CARRIER_HZ, FS, DP_CCSDS_415_SYM_TEST);
  const double pull_in_hz = DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (
      dp_async_dsss_receiver_carrier_bn (p.cn0_dbhz, p.chip_rate, p.code_len),
      p.chip_rate, p.code_len);
  const size_t handed[2] = { first, reacq };
  for (int i = 0; i < 2; i++)
    DP_REQUIRE_FMT (
        fabs (rows[handed[i]].handover_hz - emitter_hz (handed[i]))
            <= pull_in_hz,
        "handed over at %.0f Hz, the emitter at %.0f Hz, past the loop's "
        "%.2f Hz",
        rows[handed[i]].handover_hz, emitter_hz (handed[i]), pull_in_hz);
  printf ("§5  the return: re-acquired %.0f ms after it began, handed over at "
          "%.0f Hz (the emitter at %.0f Hz); %zu symbols since\n",
          return_ms, rows[reacq].handover_hz, emitter_hz (reacq), syms_after);

  /* §6: dp_async_dsss_receiver_frame_data() has each one's data, until the
     next push. */
  const size_t after  = frames[N_SEG - 1];
  size_t       before = 0;
  for (size_t s = 0; s + 1 < N_SEG; s++)
    before += frames[s];
  DP_REQUIRE_FMT (before > 0 && after > 0, "a stretch on the air, no frame");
  printf ("§6  good frames: %zu before the departure, %zu after the return\n",
          before, after);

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
