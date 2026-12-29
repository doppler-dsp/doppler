/**
 * @file dsss_burst_receiver_core.c
 * @brief DsssBurstReceiver — the burst chain, composed in C.
 *
 * Phase 3 of docs/design/dsss-burst-receiver.md is the algorithm; what is
 * implemented here is the lifecycle it hangs on: argument validation, the
 * composed children, and the history ring whose span is DERIVED from the
 * geometry rather than asked of the caller.
 *
 * `push()` is deliberately still a stub — see its comment. Everything it
 * needs to exist is built here, so the remaining work is the three stages
 * and nothing else.
 */
#include "doppler/dsss_burst_receiver/dsss_burst_receiver_core.h"

#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/cvt/cvt_core.h"
#include "doppler/util/util_core.h"

#include <stdbool.h>

#include <math.h>

/**
 * @brief Check the frame the demodulator just produced: the verdict, and
 *        what the check counted.
 *
 * Read from the demodulator's own soft bits rather than the caller's output
 * buffer, which may be absent or short, and which holds the frame as
 * received: the stages are undone here on a copy. The verdict is what lets
 * this object honour its own rule that only a DECODED burst owns a span
 * (§10.3): the capture underneath arms the span on every emitted window, and
 * this is the one place that knows which of those were bursts.
 */
static dp_wfm_frame_stage_rx_t
dsss_br_check_frame (dp_dsss_burst_receiver_state_t *s)
{
  const dp_burst_demod_state_t *d = s->demod;
  const size_t                  n = d->n_llr;
  dp_wfm_frame_rx_t             rx;
  memset (&rx, 0, sizeof rx); /* a refusal leaves it unwritten */
  s->frame_valid = 0;
  if (n != s->frame_syms)
    return dp_wfm_frame_rx_total (&rx);
  uint8_t *fb = dp_xmalloc (n);
  for (size_t j = 0; j < n; j++)
    fb[j] = d->llr[j] < 0.0f; /* positive means bit 0 */

  dp_wfm_frame_ops_t ops;
  dp_ccsds_tc_frame_ops (&ops, 1);
  /* -1, nothing in the frame can be checked, is not valid */
  s->frame_valid = dp_wfm_frame_check (s->frame, &ops, fb, &rx) == 1;
  free (fb);
  return dp_wfm_frame_rx_total (&rx);
}

dp_dsss_burst_receiver_state_t *
dp_dsss_burst_receiver_create_desc (
    const uint8_t *acq_code, size_t acq_code_len, const uint8_t *data_code,
    size_t data_code_len, const dp_wfm_frame_desc_t *frame, size_t reps,
    size_t spc, double chip_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, double carrier_hz, double max_rate,
    size_t est_segments, const char **why)
{
  /* Every one of these is an ARGUMENT error, and the manifest's
   * create_error/create_error_message turn a NULL return into a ValueError
   * naming the constraint -- not the blanket MemoryError this would
   * otherwise surface as (the gh-782 shape, declared per object under
   * objects/). A refused DESCRIPTION is named by the demodulator below,
   * which is the one place that reads field 0 and the layout. */
  if (!acq_code || acq_code_len == 0 || !data_code || data_code_len == 0
      || !frame || reps < 1 || spc < 1 || chip_rate <= 0.0 || pfa <= 0.0
      || pfa >= 1.0 || pd <= 0.0 || pd >= 1.0)
    {
      if (why)
        *why = "DsssBurstReceiver: invalid parameter (need non-empty "
               "acq_code/data_code, reps >= 1, spc >= 1, chip_rate > 0, "
               "cn0_dbhz finite or NaN, 0 < pfa < 1, 0 < pd < 1)";
      return NULL;
    }
  /* cn0_dbhz: the acquisition engine's rule, checked there (doppler#1484;
     see dp_burst_capture_create). */

  /* One code period, acq_code_len * spc samples, is the preamble's length
     and the modulus of every epoch below. Both factors are the caller's, so
     a product that wraps is refused here, before anything is built: wrapped,
     it would size a short (or empty) preamble and a wrong code_period. */
  size_t code_period;
  if (!dp_size_mul (acq_code_len, spc, &code_period))
    {
      if (why)
        *why = "DsssBurstReceiver: spc is too large: one code period "
               "(acq_code_len * spc samples) overflows size_t";
      return NULL;
    }

  dp_dsss_burst_receiver_state_t *s = calloc (1, sizeof *s);
  if (!s)
    return NULL;

  s->reps          = reps;
  s->spc           = spc;
  s->chip_rate     = chip_rate;
  s->acq_code_len  = acq_code_len;
  s->data_code_len = data_code_len;

  /* The codes outlive the caller's buffers: this object is fed across many
   * push() calls and rebuilds its demodulator per burst, so borrowing would
   * be a use-after-free the first time a caller freed its own array. */
  s->acq_code  = malloc (acq_code_len);
  s->data_code = malloc (data_code_len);
  if (!s->acq_code || !s->data_code)
    goto fail;
  memcpy (s->acq_code, acq_code, acq_code_len);
  memcpy (s->data_code, data_code, data_code_len);

  /* ── The demodulator, built FIRST, because it owns the frame ────────
   * Its description says how long the frame is, and everything below is
   * measured in bursts: the one place a frame's length is derived, so the
   * burst length, the history ring and the row stride of push() cannot
   * disagree with what the transmitter sent. */
  s->demod = dp_burst_demod_create_desc (s->data_code, data_code_len, frame,
                                         spc, chip_rate, carrier_hz, max_rate,
                                         est_segments, why);
  if (!s->demod)
    goto fail;
  dp_burst_demod_set_preamble (s->demod, s->acq_code, acq_code_len, reps);

  /* Keep the layout, not the bits: the verdict reads lengths and stages
     only, and a borrowed sequence pointer would dangle the moment the
     caller freed its description. */
  s->frame  = dp_xmalloc (sizeof *s->frame);
  *s->frame = *frame;
  for (unsigned i = 0; i < s->frame->n_fields; i++)
    s->frame->field[i].seq.bits = NULL;

  /* ── Derived geometry ───────────────────────────────────────────────
   * code_period: one acquisition code repetition, in samples. This is the
   * modulus every epoch ambiguity in the design doc is stated against --
   * acq's code_phase is exactly `burst_start mod code_period` (§3.1).
   * burst_len: preamble + the spread frame, whatever the frame is. */
  s->frame_syms  = s->demod->frame_syms; /* the row stride of push()/llrs() */
  s->code_period = code_period;
  /* The burst's length needs the frame, so it is checked once the demod has
     said how long the frame is -- still before the capture is built. Every
     factor is the caller's; a burst that wraps would be a short capture. */
  {
    size_t pre_chips, data_chips, chips;
    if (!dp_size_mul (reps, acq_code_len, &pre_chips)
        || !dp_size_mul (s->frame_syms, data_code_len, &data_chips)
        || !dp_size_add (pre_chips, data_chips, &chips)
        || !dp_size_mul (chips, spc, &s->burst_len))
      {
        if (why)
          *why = "DsssBurstReceiver: spc is too large: one burst ((reps * "
                 "acq_code_len + frame_syms * data_code_len) * spc samples) "
                 "overflows size_t";
        goto fail;
      }
  }

  /* The chip clock runs with the carrier, so a receding burst lasts longer
     than burst_len and a window of burst_len samples cuts its end off
     (doppler#4225). The window holds the slowest burst the search can find:
     the search covers doppler_uncertainty, and never less than half a cycle a
     code period. The fastest burst is what min_gap is stated against. With no
     carrier given the clock's rate is unknown, and both are burst_len. */
  s->window_len = s->shortest_len = s->burst_len;
  if (carrier_hz > 0.0 || carrier_hz < 0.0)
    {
      const double range   = fmax (doppler_uncertainty,
                                   chip_rate / (2.0 * (double)acq_code_len));
      const double ratio   = range / carrier_hz;
      const double nominal = (double)s->burst_len;
      if (carrier_hz < 0.0 || !(ratio < 1.0)
          || !dp_size_from_double (ceil (nominal / (1.0 - ratio)),
                                   &s->window_len))
        {
          if (why)
            *why = "DsssBurstReceiver: carrier_hz must be 0 or above the "
                   "Doppler range searched (doppler_uncertainty, and at least "
                   "chip_rate / (2 * acq_code_len))";
          goto fail;
        }
      s->shortest_len = (size_t)floor (nominal / (1.0 + ratio));
    }

  /* ── The composed children ──────────────────────────────────────────
   * Certified individually; this object owns only the seam between them.
   *
   * The capture takes `window_len` because that is the one thing acquisition
   * has no notion of -- and this object is where the frame is known, so it
   * is where the burst length comes from. noise_mode 0 = mean, matching
   * the burst search's own default. */
  /* max_rate is the ONE statement of the Doppler rate this receiver
   * expects: the demod searches +/- max_rate for it, and the acquisition
   * bounds its coherent depth by it (doppler#1490). It is a frequency slope
   * in cycles/sample^2 (ppe dechirps by exp(-j pi r m^2)), so in Hz/s it is
   * max_rate * fs^2.
   *
   * The capture takes its preamble as SAMPLES; this receiver is DSSS end to
   * end and takes a PN code, so it maps the chips with dp_bin_to_nrz() (the
   * library's one chip -> +-1 rule) and holds each `spc` samples. */
  const double fs  = chip_rate * (double)spc;
  const size_t n   = code_period; /* checked above: it does not wrap */
  float       *nrz = dp_xmallocn (acq_code_len, sizeof *nrz);
  /* n's BYTE size can still overflow (or the memory run out): a preamble too
     long to hold is refused, never a short buffer the loop below overruns. */
  float _Complex *pre = dp_mallocn (n, sizeof *pre);
  if (!pre)
    {
      free (nrz);
      if (why)
        *why = "DsssBurstReceiver: the preamble (acq_code_len * spc "
               "samples) does not fit in memory";
      goto fail;
    }
  (void)dp_bin_to_nrz (s->acq_code, acq_code_len, nrz, acq_code_len);
  for (size_t i = 0; i < n; i++)
    pre[i] = nrz[i / spc];
  s->cap = dp_burst_capture_create (pre, n, s->window_len, reps, fs, cn0_dbhz,
                                    doppler_uncertainty, pfa, pd, 0,
                                    max_rate * fs * fs, 1);
  free (pre);
  free (nrz);
  if (!s->cap)
    goto fail;

  return s;

fail:
  dp_dsss_burst_receiver_destroy (s);
  return NULL;
}

dp_dsss_burst_receiver_state_t *
dp_dsss_burst_receiver_create_frame (
    const uint8_t *acq_code, size_t acq_code_len, const uint8_t *data_code,
    size_t data_code_len, const dp_wfm_frame_desc_t *frame, size_t reps,
    size_t spc, double chip_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, double carrier_hz, double max_rate,
    size_t est_segments)
{
  /* The binding's constructor: an object's create has no `why` channel, so
     the reason a description is refused is the manifest's
     create_error_message, which names the rules. */
  return dp_dsss_burst_receiver_create_desc (
      acq_code, acq_code_len, data_code, data_code_len, frame, reps, spc,
      chip_rate, cn0_dbhz, doppler_uncertainty, pfa, pd, carrier_hz, max_rate,
      est_segments, NULL);
}

void
dp_dsss_burst_receiver_destroy (dp_dsss_burst_receiver_state_t *state)
{
  if (!state)
    return;
  if (state->demod)
    dp_burst_demod_destroy (state->demod);
  if (state->cap)
    dp_burst_capture_destroy (state->cap);
  free (state->ev);
  free (state->llr);
  free (state->acq_code);
  free (state->data_code);
  free (state->frame);
  free (state);
}

void
dp_dsss_burst_receiver_reset (dp_dsss_burst_receiver_state_t *state)
{
  /* The capture resets the search, rewinds the history ring and clears the
     detection queue. That rewind is what this function got WRONG while the
     ring lived here: `head`/`tail` are monotonic ABSOLUTE counters, so
     consuming everything available left them at the stream's last position
     while `samples_fed` restarted at 0 -- nothing was reachable afterwards,
     refine never ran, and a second pass over the same capture returned
     nothing with dropped=67992 (doppler#1169). Composing the capture fixes
     it by construction: there is one ring, and one place that rewinds it. */
  dp_burst_capture_reset (state->cap);

  state->ev_len      = 0;
  state->frame_valid = 0;
  state->llr_len     = 0;

  /* Every read-back together. These ARE the event (§4), and a stale
   * doppler_hz_est beside a cleared preamble_start describes a burst that
   * was never demodulated -- the silent failure burst_demod's own report
   * (finding `reset_called_no_either_language`) found in exactly this
   * shape. */
  state->preamble_start     = 0;
  state->doppler_hz_est     = 0.0;
  state->doppler_res_hz     = 0.0;
  state->cn0_dbhz_est       = 0.0;
  state->est_freq_hz        = 0.0;
  state->est_rate_hz        = 0.0;
  state->demod_cn0_dbhz     = 0.0;
  state->demod_timing_chips = 0.0;

  /* n_bursts and dropped are LIFETIME counters and deliberately survive:
   * they answer "did this receiver ever lose samples", which a reset that
   * zeroed them could hide. */
}

size_t
dp_dsss_burst_receiver_push_max_out (dp_dsss_burst_receiver_state_t *state,
                                     size_t                          x_len)
{
  /* One frame per window the capture can complete, and the capture already
     answers how many that is -- in samples, over the same input. Deriving it
     from the same numbers a second time is how the two come to disagree. */
  size_t windows
      = dp_burst_capture_push_max_out (state->cap, x_len) / state->window_len;
  return windows * state->frame_syms;
}

/**
 * @brief Demodulate one window the capture has handed back.
 *
 * The whole of what this object adds to a capture: seed the demodulator from
 * the coarse Doppler the search found, run it over the window, and publish
 * the record. Everything before this -- searching, resolving WHICH preamble
 * repetition a detection landed in, holding history to reach back into, and
 * deciding when two detections name one burst -- is the capture's.
 *
 * The window is BORROWED out of the capture's scratch: contiguous,
 * `window_len` samples, valid until the next push(). It is not copied here,
 * which is why the composition costs one memcpy per burst rather than two.
 */
static size_t
dsss_br_demod_one (dp_dsss_burst_receiver_state_t *s, size_t i, uint8_t *out,
                   size_t max_out)
{
  const float _Complex           *w  = dp_burst_capture_window (s->cap, i);
  const dp_burst_capture_event_t *ce = dp_burst_capture_event_at (s->cap, i);
  if (!w || !ce)
    return 0;

  double f0 = ce->doppler_hz_est / (s->chip_rate * (double)s->spc);
  dp_burst_demod_set_prior (s->demod, f0, 0);
  size_t n = dp_burst_demod_demod (s->demod, w, s->window_len, out, max_out);

  /* Publish the event. These fields ARE the record a consumer receives, so
     they are written together, from one burst, and never left half-updated
     from a previous one. The first five are the capture's -- copied rather
     than re-derived, because the capture measured them; the last three are
     the demodulator's own estimates, which is the half this object adds. */
  s->preamble_start                   = ce->preamble_start;
  s->doppler_hz_est                   = ce->doppler_hz_est;
  s->doppler_res_hz                   = ce->doppler_res_hz;
  s->cn0_dbhz_est                     = ce->cn0_dbhz_est;
  s->est_freq_hz                      = s->demod->est_freq_hz;
  s->est_rate_hz                      = s->demod->est_rate_hz;
  s->demod_cn0_dbhz                   = s->demod->est_cn0_dbhz;
  s->demod_timing_chips               = s->demod->est_timing_chips;
  const dp_wfm_frame_stage_rx_t found = dsss_br_check_frame (s);
  /* What the demodulator gave, not what @p out had room for. */
  if (s->demod->n_llr == s->frame_syms)
    s->n_bursts++;

  /* The burst's SOFT bits, alongside its record and for the same reason: one
     push can complete several, and a decoder handed the payload needs the
     LLRs of THAT burst (doppler#1018). */
  {
    const size_t want = s->llr_len + s->frame_syms;
    if (want > s->llr_cap)
      {
        size_t cap = s->llr_cap ? s->llr_cap * 2u : (s->frame_syms * 4u);
        while (cap < want)
          cap *= 2u;
        s->llr     = dp_xreallocn (s->llr, cap, sizeof *s->llr);
        s->llr_cap = cap;
      }
    if (s->llr_len + s->frame_syms <= s->llr_cap)
      s->llr_len += dp_burst_demod_llrs (s->demod, 1, s->llr + s->llr_len,
                                         s->frame_syms);
  }

  /* ...and the same event into this burst's OWN row. One push can complete
     several, and the scalars above can only ever describe the last of them. */
  if (s->ev_len == s->ev_cap)
    {
      size_t cap = s->ev_cap ? s->ev_cap * 2u : 8u;
      s->ev      = dp_xreallocn (s->ev, cap, sizeof *s->ev);
      s->ev_cap  = cap;
    }
  {
    dp_dsss_br_event_t *r = &s->ev[s->ev_len++];
    /* Zeroed first: the record ends in a uint8_t, so it carries trailing
       struct padding no field below writes, and events() copies whole rows
       out of this realloc'd buffer. Unzeroed, those bytes were whatever the
       heap held, and two receivers fed the same input handed Python
       different bytes for the same events (doppler#1699). */
    memset (r, 0, sizeof *r);
    r->preamble_start     = s->preamble_start;
    r->doppler_hz_est     = s->doppler_hz_est;
    r->doppler_res_hz     = s->doppler_res_hz;
    r->cn0_dbhz_est       = s->cn0_dbhz_est;
    r->est_freq_hz        = s->est_freq_hz;
    r->est_rate_hz        = s->est_rate_hz;
    r->demod_cn0_dbhz     = s->demod_cn0_dbhz;
    r->demod_timing_chips = s->demod_timing_chips;
    r->frame_valid        = (uint8_t)s->frame_valid;
    r->checked            = (uint32_t)found.checked;
    r->units              = found.units;
    r->ok                 = found.ok;
    r->corrected          = found.corrected;
    r->symbols            = found.symbols;
  }
  return n;
}

size_t
dp_dsss_burst_receiver_push (dp_dsss_burst_receiver_state_t *state,
                             const float _Complex *x, size_t x_len,
                             uint8_t *out, size_t max_out)
{
  /* Every call starts a fresh event list: `events()` describes THIS push. */
  state->ev_len  = 0;
  state->llr_len = 0;

  /* Find the bursts. Everything the old version of this function did before
     demodulating -- writing the history ring, slicing an oversized push,
     re-feeding acquisition until it had absorbed the chunk, claiming
     detections into bursts, refining each to an exact preamble start, and
     holding the ones whose windows had not arrived -- is the capture's now,
     and is certified there (18 limits).

     `out = NULL` because the windows are not wanted as an array: the C
     consumer face hands them back as borrows, which is what keeps this
     composition at one memcpy per burst instead of two. */
  dp_burst_capture_push (state->cap, x, x_len, NULL, 0);

  /* Demodulate every window it completed -- all of them, not one. A call can
     complete several bursts, and returning one would mean storing the
     surplus, capacity for the store, a drain protocol and back-pressure:
     four ways for a caller to lose a burst by not following a protocol
     (§8.2). Collection is forced by the return value instead. */
  size_t produced = 0;
  size_t ready    = dp_burst_capture_ready (state->cap);
  for (size_t i = 0; i < ready; i++)
    {
      size_t room = max_out > produced ? max_out - produced : 0;
      produced
          += dsss_br_demod_one (state, i, out ? out + produced : NULL, room);
      /* A window that was not a burst does not own its span. Given back
         HERE, before the next push drops what it shadowed: this is what
         "only a decoded burst arms the long window" (§10.3, doppler#1004)
         means once the capture owns the window (doppler#1181). */
      if (!state->frame_valid)
        dp_burst_capture_release (state->cap, i);
    }
  return produced;
}

size_t
dp_dsss_burst_receiver_llrs_max_out (dp_dsss_burst_receiver_state_t *state,
                                     size_t                          n)
{
  (void)n; /* as events_max_out: the count is the last push's, not a request */
  return state->llr_len;
}

size_t
dp_dsss_burst_receiver_llrs (dp_dsss_burst_receiver_state_t *state, size_t n,
                             float *out, size_t max_out)
{
  (void)n; /* as events(): the count is the last push's, not a request */
  const size_t rows = state->llr_len < max_out ? state->llr_len : max_out;
  if (out && rows)
    memcpy (out, state->llr, rows * sizeof *out);
  return rows;
}

size_t
dp_dsss_burst_receiver_events_max_out (dp_dsss_burst_receiver_state_t *state)
{
  return state->ev_len;
}

size_t
dp_dsss_burst_receiver_events (dp_dsss_burst_receiver_state_t *state, size_t n,
                               dp_dsss_br_event_t *out, size_t max_out)
{
  (void)n; /* see the header: the count is the last push's, not a request */
  size_t rows = state->ev_len < max_out ? state->ev_len : max_out;
  if (out && rows)
    memcpy (out, state->ev, rows * sizeof *out);
  return rows;
}

int
dp_dsss_burst_receiver_configure_search_raw (
    dp_dsss_burst_receiver_state_t *state, size_t doppler_bins,
    size_t n_noncoh)
{
  /* Straight through to the capture, which owns the engine and re-reads the
     blob bound the new grid invalidates. */
  return dp_burst_capture_configure_search_raw (state->cap, doppler_bins,
                                                n_noncoh);
}

/* ── Read-backs: the DetectionEvent, per burst (§4) ───────────────────── */

uint64_t
dp_dsss_burst_receiver_get_preamble_start (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->preamble_start;
}

double
dp_dsss_burst_receiver_get_doppler_hz_est (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->doppler_hz_est;
}

double
dp_dsss_burst_receiver_get_doppler_res_hz (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->doppler_res_hz;
}

double
dp_dsss_burst_receiver_get_cn0_dbhz_est (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->cn0_dbhz_est;
}

double
dp_dsss_burst_receiver_get_est_freq_hz (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->est_freq_hz;
}

double
dp_dsss_burst_receiver_get_est_rate_hz (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->est_rate_hz;
}

double
dp_dsss_burst_receiver_get_demod_timing_chips (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->demod_timing_chips;
}

double
dp_dsss_burst_receiver_get_demod_cn0_dbhz (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->demod_cn0_dbhz;
}

bool
dp_dsss_burst_receiver_get_frame_valid (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->frame_valid != 0;
}

size_t
dp_dsss_burst_receiver_get_pending (
    const dp_dsss_burst_receiver_state_t *state)
{
  /* The capture holds the queue, so it holds the answer. */
  return dp_burst_capture_get_pending (state->cap);
}

uint64_t
dp_dsss_burst_receiver_get_dropped (
    const dp_dsss_burst_receiver_state_t *state)
{
  /* The ring is the capture\'s, and so is what it refused. */
  return dp_burst_capture_get_dropped (state->cap);
}

uint64_t
dp_dsss_burst_receiver_get_n_bursts (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->n_bursts;
}

/* ── The spans a caller must respect ─────────────────────────────────────
 *
 * Forwarded from the capture rather than mirrored into a field here: the
 * capture derives them, so it owns them, and a mirror is a second value to
 * keep in step. Both are still on THIS object's face because a caller
 * placing bursts holds a receiver, not a capture. */

size_t
dp_dsss_burst_receiver_get_min_gap (
    const dp_dsss_burst_receiver_state_t *state)
{
  /* The capture's gap is behind a burst that fills its window. A shorter one
     leaves the rest of the window to be dead air as well. */
  return state->cap->min_gap + (state->window_len - state->shortest_len);
}

size_t
dp_dsss_burst_receiver_get_refine_span (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->cap->refine_span;
}

size_t
dp_dsss_burst_receiver_get_retain_span (
    const dp_dsss_burst_receiver_state_t *state)
{
  return state->cap->retain_span;
}

/* ── Serializable state ────────────────────────────────────────────────────
 *
 * What travels: this object's own stream bookkeeping and event read-backs,
 * the RETAINED look-back (the next burst's window may begin inside it --
 * dropping it would resume a receiver that cannot reach back, which is the
 * whole point of §7.1), and the acquisition engine's state, delegated to
 * its own triplet rather than re-packed here.
 *
 * What does not: the codes and geometry, which create() restores; and
 * anything of burst_demod's, which has none by design.
 */

/* ── Serializable state ──────────────────────────────────────────────────
 *
 * The composition's blob is this object's own scalars plus the CAPTURE's,
 * nested. That is the whole of the change: the look-back, the detection
 * queue and the acquisition child used to be written out here, field by
 * field, and every one of them now travels inside `dp_burst_capture_get_state`
 * -- one owner, one layout, one place that can get it wrong.
 *
 * Nothing of the demodulator is serialized, deliberately and unchanged: a
 * burst completes inside one demod() call or is lost, so there is no
 * mid-demod position to save (§6.2). The asymmetry the design doc worried
 * about costs nothing, because the seam lands exactly where it already was.
 */

size_t
dp_dsss_burst_receiver_state_bytes (const dp_dsss_burst_receiver_state_t *s)
{
  /* A pure function of CONFIGURATION, deliberately: jm's binding compares an
     incoming blob's length against this before calling set_state, so a size
     that moved with the stream would make a receiver restorable only into an
     instance holding exactly as much history -- which is not resume, it is
     coincidence. The capture's own state_bytes() carries that property for
     the half it owns. */
  return sizeof (dp_state_hdr_t)
         + sizeof (uint64_t) * 2u /* n_bursts, preamble_start              */
         + sizeof (double) * 7u   /* the event's doubles                   */
         + dp_burst_capture_state_bytes (s->cap);
}

void
dp_dsss_burst_receiver_get_state (const dp_dsss_burst_receiver_state_t *s,
                                  void                                 *blob)
{
  DP_GET_OPEN (DP_DSSS_BURST_RECEIVER_STATE_MAGIC,
               DP_DSSS_BURST_RECEIVER_STATE_VERSION,
               dp_dsss_burst_receiver_state_bytes (s));

  dp_w_u64 (&_w, s->n_bursts);
  dp_w_u64 (&_w, s->preamble_start);
  dp_w_f64 (&_w, s->doppler_hz_est);
  dp_w_f64 (&_w, s->doppler_res_hz);
  dp_w_f64 (&_w, s->cn0_dbhz_est);
  dp_w_f64 (&_w, s->est_freq_hz);
  dp_w_f64 (&_w, s->est_rate_hz);
  dp_w_f64 (&_w, s->demod_cn0_dbhz);
  dp_w_f64 (&_w, s->demod_timing_chips);

  /* The capture's sub-blob, self-validating: it opens with its own envelope,
     so a corrupted or foreign child is rejected by the child rather than
     reinterpreted by this one. */
  {
    void *region = dp_w_reserve (&_w, dp_burst_capture_state_bytes (s->cap));
    if (region)
      dp_burst_capture_get_state (s->cap, region);
  }
}

int
dp_dsss_burst_receiver_set_state (dp_dsss_burst_receiver_state_t *s,
                                  const void                     *blob)
{
  /* Opens with dp_state_validate, so a wrong-object, wrong-version,
     wrong-size or foreign-endian blob is REJECTED rather than
     reinterpreted. */
  DP_SET_OPEN (DP_DSSS_BURST_RECEIVER_STATE_MAGIC,
               DP_DSSS_BURST_RECEIVER_STATE_VERSION,
               dp_dsss_burst_receiver_state_bytes (s));

  s->n_bursts           = dp_r_u64 (&_r);
  s->preamble_start     = dp_r_u64 (&_r);
  s->doppler_hz_est     = dp_r_f64 (&_r);
  s->doppler_res_hz     = dp_r_f64 (&_r);
  s->cn0_dbhz_est       = dp_r_f64 (&_r);
  s->est_freq_hz        = dp_r_f64 (&_r);
  s->est_rate_hz        = dp_r_f64 (&_r);
  s->demod_cn0_dbhz     = dp_r_f64 (&_r);
  s->demod_timing_chips = dp_r_f64 (&_r);

  {
    const void *region
        = dp_r_reserve (&_r, dp_burst_capture_state_bytes (s->cap));
    if (!region)
      return DP_ERR_INVALID;
    if (dp_burst_capture_set_state (s->cap, region) != DP_OK)
      return DP_ERR_INVALID;
  }

  /* The last push's rows describe a call that did not happen on this
     instance. Clearing them is what keeps events() honest after a resume.
     frame_valid is the same: this instance's last verdict, not the blob's
     (doppler#2642), so it reads 0 as after reset. */
  s->ev_len      = 0;
  s->llr_len     = 0;
  s->frame_valid = 0;
  return DP_OK;
}
