/*
 * wfm_compose.c — multi-segment waveform composer (Phase B + Phase 4a).
 *
 * A small state machine over a copied segment list. At any time the composer
 * is in one segment, in its DELAY phase (leading gap), ON phase (summing its
 * sources), or OFF phase (trailing gap). Gaps carry the segment's noise
 * floor by default (gh-409): each source's additive-AWGN term keeps running
 * — the same stream that noises the on-time — while the signal stops, so a
 * clean scene's gaps stay exact zeros and gap_noise=off forces zeros. When
 * OFF drains it advances to the next segment (or `repeats` instance); past
 * the last segment it loops (repeat/continuous) or finishes.
 *
 * A segment holds one or more sources summed at the same time. The 1-source
 * case is the original single-synth path, kept VERBATIM so its output stays
 * byte-identical (a bundled noisy synth owns a private RNG stream that cannot
 * be reproduced by summing a separate noise source). The N-source case renders
 * each source into a scratch buffer and accumulates with a single fixed-order
 * scale-then-add, so every face (CLI / Python) agrees bit-for-bit.
 */
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_dsp.h" /* dp_wfm_rrc_taps / dp_wfm_rrc_ntaps for pulse shaping */
#include "doppler/wfm/wfm_private.h"
#include "wfm_draw.h" /* the shared ranged-draw hash (one definition) */

#include <math.h>
#include <stdio.h> /* snprintf: a refusal that names numbers */
#include <stdlib.h>
#include <string.h>

/* Free a segment's per-source owned arrays and then the sources array. */
static void
free_segment_sources (dp_wfm_segment_t *seg)
{
  if (seg->sources)
    for (size_t k = 0; k < seg->n_sources; k++)
      {
        free (seg->sources[k].symbols);
        free ((void *)seg->sources[k].acq_code.bits);
        free ((void *)seg->sources[k].data_code.bits);
        free ((void *)seg->sources[k].mac_header.bits);
        free ((void *)seg->sources[k].data.bits);
        free ((void *)seg->sources[k].fill.bits);
        free ((void *)seg->sources[k].data_from_file);
        /* The carried description, on the same terms as the arrays above:
           the composer took its OWN copy so the caller's need not outlive
           it, so the copy is the composer's to release. Its fields' literal
           bits go first -- they hang off the description. */
        dp_wfm_frame_free ((dp_wfm_frame_desc_t *)seg->sources[k].frame);
        seg->sources[k].frame = NULL;
      }
  free (seg->sources);
  seg->sources = NULL;
}

/* An owned copy of a byte array whose size the caller already validated
 * (a source's own `len`), so it can fail only on genuine OOM and aborts
 * there (dp_xmalloc, clib_common.h): there is no unwind path a test could
 * never reach. NULL for an empty one. */
static uint8_t *
dup_u8 (const uint8_t *src, size_t n)
{
  if (!src || !n)
    return NULL;
  uint8_t *copy = dp_xmalloc (n);
  memcpy (copy, src, n);
  return copy;
}

/* Replace dst's array pointers (struct-assigned from the caller's source)
 * with owned copies. Every copy is of a size the source already states, so
 * this cannot fail: OOM aborts in dup_u8/dp_xmalloc rather than unwinding
 * a half-copied list. */
static void
copy_source_arrays (dp_wfm_source_t *dst, const dp_wfm_source_t *src)
{
  /* A CARRIED description is borrowed by a source -- the caller's own must
     outlive it -- but the composer deliberately outlives its caller's
     buffers, which is what every dup_u8 below is for. So it takes its own
     copy of the description AND of each field's literal bits, and owns
     both (dp_wfm_frame_copy). Without this a `--from-file` scene would be
     reading a description its parser had already freed. */
  dst->frame           = dp_wfm_frame_copy (src->frame);
  dst->acq_code.bits   = dup_u8 (src->acq_code.bits, src->acq_code.len);
  dst->data_code.bits  = dup_u8 (src->data_code.bits, src->data_code.len);
  dst->mac_header.bits = dup_u8 (src->mac_header.bits, src->mac_header.len);
  dst->symbols         = NULL;
  if (src->symbols && src->n_symbols)
    {
      size_t n     = src->n_symbols;
      dst->symbols = dp_xmallocn (n, sizeof *dst->symbols);
      for (size_t i = 0; i < n; i++)
        dst->symbols[i] = src->symbols[i];
    }
  /* The data source's members (#1619). A path is borrowed by a source like
     everything above, so the composer owns a copy of it too: the data
     source opens it at each build. */
  dst->data.bits = dup_u8 (src->data.bits, src->data.len);
  dst->fill.bits = dup_u8 (src->fill.bits, src->fill.len);
  dst->data_from_file
      = src->data_from_file
            ? (const char *)dup_u8 ((const uint8_t *)src->data_from_file,
                                    strlen (src->data_from_file) + 1u)
            : NULL;
}

enum
{
  PHASE_DELAY, /* leading gap (delay_samples) — noise floor, no signal */
  PHASE_ON,
  PHASE_OFF, /* trailing gap (off_samples) — noise floor, no signal */
  PHASE_DONE
};

/* N-source accumulate renders one source at a time into a fixed-size scratch
 * and adds it in. dp_wfm_synth_steps() is chunk-invariant, so capping the
 * per-call chunk here does not change the output — and it keeps scratch a
 * fixed allocation regardless of the caller's `max` (the binding can pass
 * millions).
 */
#define SCRATCH_CAP 4096

struct dp_wfm_compose_state
{
  /* FIRST, and set at create: dp_wfm_scene_segments() reads it through a
     pointer to the state, so a consumer that does not link this file can
     still reach the segments (dp_wfm_scene_ops_t). */
  const dp_wfm_scene_ops_t *ops;
  dp_wfm_segment_t         *segs;
  size_t                    n_segs;
  int                       repeat;
  int                       continuous;
  int seed_advance;          /* per-repeat seed policy (dp_wfm_seed_advance_t):
                                NONE = byte-identical; NOISE = advance only the
                                AWGN seed (signal fixed); ALL = advance the
                                whole seed (code+data+noise) */
  unsigned epoch;            /* repeat counter (0 on the first pass) — drives
                                per-repeat seed advance + ranged-field draws */
  size_t instance;           /* current segment's repeats counter (0-based) —
                                folds into ranged draws + the AWGN reseed */
  size_t            cur;     /* current segment index */
  int               phase;   /* PHASE_ON / PHASE_OFF / PHASE_DONE */
  size_t            left;    /* samples remaining in the current phase */
  size_t            cur_num; /* this epoch's resolved on-time (ranged/fixed) */
  size_t            cur_off; /* this epoch's resolved off-time gap */
  size_t            cur_delay; /* this epoch's resolved leading delay */
  dp_wfm_render_t **rend;    /* active segment's renderers (one per source) */
  float            *gain;    /* parallel: 10^(level/20) per source */
  size_t            n_syn;   /* live renderer count while ON (0 otherwise) */
  size_t            syn_cap; /* capacity of rend/gain = max n_sources */
  float _Complex   *scratch; /* SCRATCH_CAP render buffer for N-source sum */
  /* PERSIST channels, one slot per (segment, source), owned for the life of
     the scene. A source's identity is its position -- the composer has no
     other -- and that is exactly what has to survive the per-segment synth
     teardown for `doppler_rate` to mean anything across a multi-burst pass.
     NULL everywhere unless some source declares DP_WFM_DOPPLER_PERSIST. */
  dp_doppler_channel_state_t **pch;
  size_t                      *pch_off; /* first slot of segment i */
  size_t                       pch_n;   /* total slots */
  /* Data sources (#1619): how a paced run pulls (DP_WFM_DATA_PACED under
     --realtime: nothing yet is an idle frame), and per live source whether
     it is a STREAM -- the sources the early end at a frame boundary is
     measured on. Parallel to rend/gain. */
  dp_wfm_data_pacing_t pacing;
  unsigned char       *stream;
};

/* Defined below struct dp_wfm_render, whose members it reads. */
static void keep_truth (const dp_wfm_compose_state_t *s);
/* The table every state starts with (dp_wfm_scene_ops_t). */
static const dp_wfm_scene_ops_t scene_ops = { dp_wfm_compose_segments };

/* Destroy the active segment's renderers (the rend[] array stays allocated).
 * A PERSIST source's channel is BORROWED, so it survives this by construction
 * -- that is the whole point of the borrow: this teardown is exactly the
 * event that used to restart the geometry at every segment boundary. */
static void
stop_synths (dp_wfm_compose_state_t *s)
{
  keep_truth (s);
  for (size_t k = 0; k < s->n_syn; k++)
    if (s->rend[k])
      {
        dp_wfm_render_destroy (s->rend[k]);
        s->rend[k] = NULL;
      }
  s->n_syn = 0;
}

/* Construct + configure the synth for one resolved source: create + chirp-span
 * pin + bits/symbols/RRC attach + per-repeat NOISE reseed. THE single
 * synth-construction path — the streaming composer (start_segment) and the
 * Plan stimulus cache (dp_wfm_plan_prepare) both call it, so a cached
 * per-source render is byte-identical to the composed one. freq/snr/f_end are
 * passed already ranged-resolved by the caller; on_len pins a chirp's sweep to
 * the on-time; epoch/seed_advance drive the per-repeat seed policy (epoch 0 →
 * the unmodified seed); a non-zero `repeats` instance always freshens the AWGN
 * (signal fixed). Returns NULL only on synth-create failure. */
dp_wfm_synth_state_t *
dp_wfm_compose_build_synth (const dp_wfm_source_t *src, double fs,
                            size_t on_len, double freq, double snr,
                            double f_end, unsigned epoch, int seed_advance,
                            size_t instance)
{
  /* seed_advance == ALL bumps the whole seed by the repeat epoch (PN LFSR +
   * AWGN both advance); NONE/NOISE create from the fixed seed. */
  uint32_t seed = src->seed;
  if (seed_advance == DP_WFM_SEED_ADVANCE_ALL && epoch)
    seed = (uint32_t)(src->seed + epoch);
  /* A dsss data-symbol Es/N0 is referred to fs before create (the codes
   * attach below, after create resolves the noise); identity otherwise. */
  int    snr_mode = 0;
  double snr_c    = dp_wfm_source_create_snr (src, fs, snr, &snr_mode);
  dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
      dp_wfm_source_synth_type (src), fs, freq, snr_c, snr_mode, seed,
      src->sps, src->pn_length, src->pn_poly, src->lfsr, f_end);
  if (!syn)
    return NULL;
  /* Pin a chirp's sweep to its declared span, else the on-time (no-op for
     non-chirp). */
  dp_wfm_synth_set_chirp_span (syn, src->span ? src->span : on_len);
  /* Attach a bits pattern / symbols stream / dsss burst (no-op otherwise).
     The bits attach goes through the frame path so a framed source emits
     `[preamble x reps | sync | payload | crc]` here exactly as it does on the
     standalone face — they share the bridge for that reason. */
  if (dp_wfm_source_attach_frame (syn, src) != 0)
    {
      dp_wfm_synth_destroy (syn);
      return NULL;
    }
  if (src->type == DP_WFM_SYNTH_SYMBOLS && src->symbols)
    dp_wfm_synth_set_symbols (syn, src->symbols, src->n_symbols);
  /* dsss burst OR continuous, via the one shared attach path (bridge) so the
   * standalone and composed faces cannot drift. */
  if (dp_wfm_source_attach_dsss (syn, src, fs) != 0)
    {
      /* Invalid geometry: fail the build (the composer skips the segment to a
       * silent gap; a standalone Synth raises at first use). */
      dp_wfm_synth_destroy (syn);
      return NULL;
    }
  /* An ofdm source's PPDU renderer and its data pull (no-op otherwise). */
  if (dp_wfm_source_attach_ofdm (syn, src, fs, seed) != 0)
    {
      dp_wfm_synth_destroy (syn);
      return NULL;
    }
  /* RRC pulse shaping (same dp_wfm_rrc_taps() the standalone face uses;
   * set_rrc scales for unit TX power and no-ops for non-modulated types). */
  if (src->pulse && src->sps > 0 && src->rrc_span > 0)
    {
      size_t nt   = dp_wfm_rrc_ntaps (src->sps, src->rrc_span);
      float *taps = dp_mallocn (nt, sizeof (float));
      if (taps)
        {
          dp_wfm_rrc_taps (src->rrc_beta, src->sps, src->rrc_span, taps);
          dp_wfm_synth_set_rrc (syn, taps, nt);
          free (taps);
        }
    }
  /* Fresh noise per repeat (NOISE mode) and per `repeats` instance: advance
   * ONLY the AWGN seed, leaving the signal bit-identical. (ALL already
   * advanced the whole seed per epoch; NONE nothing.) A non-zero instance
   * always freshens the noise — two instances of one burst declaration must
   * never share an AWGN realization — while instance 0 keeps the historical
   * seeds exactly (byte-compat). The golden-ratio fold keeps distinct
   * (epoch, instance) pairs from colliding on nearby seeds. */
  if ((seed_advance == DP_WFM_SEED_ADVANCE_NOISE && epoch) || instance)
    {
      uint32_t nseed = (seed_advance == DP_WFM_SEED_ADVANCE_NOISE)
                           ? (uint32_t)(src->seed + epoch)
                           : seed;
      nseed ^= (uint32_t)(instance * 0x9E3779B9u);
      dp_wfm_synth_reseed_noise (syn, nseed);
    }
  return syn;
}

/* One source's renderer. `ch` is NULL unless the source declares Doppler, and
 * everything below it is then unused — which is what keeps a non-Doppler
 * scene on exactly its old code path. */
struct dp_wfm_render
{
  dp_wfm_synth_state_t       *syn;
  dp_doppler_channel_state_t *ch;
  int             ch_borrowed; /* a PERSIST channel the scene owns */
  float _Complex *in;          /* one input block for the channel      */
  float _Complex *hold;        /* what the channel produced, undrained */
  size_t          hold_cap;
  size_t          hold_n;  /* valid samples in hold            */
  size_t          hold_rd; /* how many of them are spent       */
  /* The channel's INPUT timeline, in input samples: `in_dly` noise-only,
     `in_on` signal, then noise-only for ever. Only meaningful with a channel
     (`ch`), and only once set: a NULL-schedule renderer (in_set == 0) keeps
     the output-phase behaviour, which is what a channel-less pull is. */
  size_t in_dly, in_on, in_pos;
  int    in_set;
  /* Where the channel's input comes FROM. NULL: the live synth `syn`. Set: a
     caller-supplied feed, with no synth at all -- the Plan's cache, which
     holds the clean ON-time already and has no business rebuilding it. */
  dp_wfm_feed_fn feed;
  void          *feed_ctx;
};

/* Copy each live renderer's data-source counts onto its source in the
 * composer's own segments: the truth --record and SigMF read from there
 * (dp_wfm_source_t.data_sent). Kept when an instance ends, and again whenever
 * the segments are borrowed, so a run stopped mid-instance (a signal ending
 * the drain) is recorded as far as it went. The segments are the
 * composer's own allocation, so this writes through a const state. */
static void
keep_truth (const dp_wfm_compose_state_t *s)
{
  for (size_t k = 0; k < s->n_syn; k++)
    {
      const dp_wfm_data_src_t *ds
          = s->rend[k] ? dp_wfm_synth_data_source (s->rend[k]->syn) : NULL;
      if (ds)
        dp_wfm_data_stats (ds, &s->segs[s->cur].sources[k].data_sent);
    }
}

/* Input block fed per refill. Not DP_DOPPLER_CHANNEL_MAX_BLOCK: the holdover
 * buffer is sized from execute_max_out(), which assumes a FULL max block, so
 * a smaller feed keeps both allocations modest while still amortising the
 * per-call ramp setup. Any value is correct — the channel's accumulator
 * carries across calls, so the output does not depend on how the input was
 * chunked. */
#define RENDER_FEED 4096u

void
dp_wfm_render_destroy (dp_wfm_render_t *r)
{
  if (!r)
    return;
  if (r->syn)
    dp_wfm_synth_destroy (r->syn);
  if (r->ch && !r->ch_borrowed)
    dp_doppler_channel_destroy (r->ch);
  free (r->in);
  free (r->hold);
  free (r);
}

/* Give a renderer its channel, if the source has one. 0 on success (including
 * "no channel needed"), -1 if the channel could not be created.
 *
 * No declared motion, no channel: the pull is then a straight
 * dp_wfm_synth_steps and the scene is byte-identical to before Doppler
 * existed. Both terms are checked because a pure rate ramp starting from zero
 * offset is a legitimate pass. */
static int
attach_channel (dp_wfm_render_t *r, const dp_wfm_source_t *src, double fs,
                double doppler, double doppler_rate,
                dp_doppler_channel_state_t *borrow)
{
  if (!borrow && doppler == 0.0 && doppler_rate == 0.0)
    return 0;

  if (borrow)
    {
      /* A PERSIST source: the scene owns this channel across segments, so
         the geometry carries rather than restarting when the synth is torn
         down at a boundary. */
      r->ch          = borrow;
      r->ch_borrowed = 1;
    }
  else
    r->ch = dp_doppler_channel_create (fs, src->carrier_hz, doppler,
                                       doppler_rate);
  if (!r->ch)
    return -1;
  r->hold_cap = dp_doppler_channel_execute_max_out (r->ch);
  r->in       = dp_xmallocn (RENDER_FEED, sizeof *r->in);
  r->hold     = dp_xmallocn (r->hold_cap, sizeof *r->hold);
  return 0;
}

dp_wfm_render_t *
dp_wfm_compose_build_render (const dp_wfm_source_t *src, double fs,
                             size_t on_len, double freq, double snr,
                             double f_end, double doppler, double doppler_rate,
                             unsigned epoch, int seed_advance, size_t instance,
                             dp_doppler_channel_state_t *borrow)
{
  dp_wfm_render_t *r = dp_xcalloc (1, sizeof *r);
  r->syn = dp_wfm_compose_build_synth (src, fs, on_len, freq, snr, f_end,
                                       epoch, seed_advance, instance);
  if (!r->syn)
    {
      /* NOT an OOM path: build_synth also returns NULL for an invalid
         geometry, which the streaming composer turns into a silent gap. */
      free (r);
      return NULL;
    }
  if (attach_channel (r, src, fs, doppler, doppler_rate, borrow) != 0)
    {
      dp_wfm_render_destroy (r);
      return NULL;
    }
  return r;
}

dp_wfm_render_t *
dp_wfm_render_from_feed (const dp_wfm_source_t *src, double fs, double doppler,
                         double                      doppler_rate,
                         dp_doppler_channel_state_t *borrow, size_t delay,
                         size_t on, dp_wfm_feed_fn feed, void *feed_ctx)
{
  /* Without a channel there is nothing for a feed to be the input OF: a
     channel-less renderer is a straight synth pull, which a caller holding
     its own signal does not need a renderer for. */
  if (!borrow && doppler == 0.0 && doppler_rate == 0.0)
    return NULL;
  dp_wfm_render_t *r = dp_xcalloc (1, sizeof *r);
  if (attach_channel (r, src, fs, doppler, doppler_rate, borrow) != 0)
    {
      dp_wfm_render_destroy (r);
      return NULL;
    }
  r->feed     = feed;
  r->feed_ctx = feed_ctx;
  dp_wfm_render_set_input_timeline (r, delay, on);
  return r;
}

dp_doppler_channel_state_t *
dp_wfm_compose_persist_channel (const dp_wfm_source_t *src, double fs,
                                double doppler, double doppler_rate,
                                dp_doppler_channel_state_t **slot)
{
  if (src->doppler_lifetime != DP_WFM_DOPPLER_PERSIST || !slot
      || (doppler == 0.0 && doppler_rate == 0.0))
    return NULL;
  /* Created on first use, so a scene that never reaches a segment never pays
     for it, and with the geometry of the first instance to arrive: a PERSIST
     channel is ONE pass, so a later instance's draw does not restart it. */
  if (!*slot)
    *slot = dp_doppler_channel_create (fs, src->carrier_hz, doppler,
                                       doppler_rate);
  return *slot;
}

void
dp_wfm_render_set_input_timeline (dp_wfm_render_t *r, size_t delay, size_t on)
{
  r->in_dly = delay;
  r->in_on  = on;
  r->in_pos = 0;
  r->in_set = 1;
}

/* Feed `feed` samples of the channel's INPUT from the synth, following the
 * input timeline: the delay and the gap are noise-only, the ON samples are
 * the signal, each counted in INPUT samples.
 *
 * Counting input samples is the whole point. The channel's input and output
 * clocks are decoupled by the dilation and by the holdover, so which phase the
 * OUTPUT being drained is in says nothing reliable about which phase the next
 * `feed` INPUT samples belong to. Choosing `steps` or `noise_steps` once per
 * refill from the output phase fed a burst past its end (the synth runs on
 * beyond `num_samples`), which the gap then drained as signal -- doppler#1858
 * -- and mirror-image, fed noise over the start of a burst. */
static void
feed_input (dp_wfm_render_t *r, size_t feed)
{
  size_t done = 0;
  while (done < feed)
    {
      size_t edge_on  = r->in_dly;
      size_t edge_off = r->in_dly + r->in_on;
      int    sig      = (r->in_pos >= edge_on && r->in_pos < edge_off);
      size_t run      = sig                     ? edge_off - r->in_pos
                        : (r->in_pos < edge_on) ? edge_on - r->in_pos
                                                : feed - done;
      if (run > feed - done)
        run = feed - done;
      if (r->feed)
        r->feed (r->feed_ctx, r->in + done, run, sig);
      else if (sig)
        dp_wfm_synth_steps (r->syn, r->in + done, run);
      else
        dp_wfm_synth_noise_steps (r->syn, r->in + done, run);
      r->in_pos += run;
      done += run;
    }
}

/* Pull `n` samples, taking the synth's full output or only its AWGN.
 *
 * The channel RUNS EITHER WAY, and that is the point rather than an
 * incidental sharing of code: an emitter does not stop moving because its
 * burst ended. A pass is continuous, so during a gap the thing propagating
 * through the channel is the noise floor the segment already carries
 * (gh-409) — the geometry keeps advancing, and burst k+1 sees where the pass
 * actually got to instead of where it would be if time had stopped between
 * bursts. With the channel skipped over gaps, `doppler_rate` across a
 * multi-burst scene would silently mean "rate per unit of ON time".
 *
 * A consequence worth naming: the holdover is NOT flushed at a phase
 * boundary. Samples that entered the channel during the on-time can emerge
 * after it, which is the dilation being modelled, not leakage. */
static void
render_pull (dp_wfm_render_t *r, float _Complex *dst, size_t n, int noise_only)
{
  if (!r->ch)
    {
      if (noise_only)
        dp_wfm_synth_noise_steps (r->syn, dst, n);
      else
        dp_wfm_synth_steps (r->syn, dst, n);
      return;
    }
  size_t done = 0;
  while (done < n)
    {
      if (r->hold_rd < r->hold_n)
        {
          size_t take = r->hold_n - r->hold_rd;
          if (take > n - done)
            take = n - done;
          memcpy (dst + done, r->hold + r->hold_rd, take * sizeof *dst);
          r->hold_rd += take;
          done += take;
          continue;
        }
      /* Refill. The output buffer is sized at execute_max_out() and NEVER
         at "just what is still wanted": dp_doppler_channel_execute's loop is
         `off < x_len && n_out < max_out`, so a short buffer stops it early
         and the input it had not yet consumed is dropped on the floor --
         silently, and it is exactly the samples the holdover exists to
         keep. Re-queried each pass because the bound tracks the ramp. */
      r->hold_rd = 0;
      r->hold_n  = 0;
      /* Size the FEED to the buffer, rather than growing the buffer to the
         feed. This is the line that keeps dp_doppler_channel_execute from
         stopping on `n_out < max_out` and DROPPING the input it had not
         consumed -- the one failure the whole holdover exists to avoid.

         execute_max_out() bounds the output of a full
         DP_DOPPLER_CHANNEL_MAX_BLOCK input and tracks the ramp, so `fits`
         scales it down to the largest input whose output still fits what we
         own. Unconditional rather than a `bound > hold_cap` guard: with
         RENDER_FEED at a sixteenth of MAX_BLOCK the clamp is inert unless
         the time base compresses by more than 16x, so a guard would be a
         branch no test could reach -- while the arithmetic is exercised
         every call and is correct at any ramp. A shorter feed costs nothing:
         the channel's accumulator carries across calls, so chunking is
         invisible in the output. */
      size_t bound = dp_doppler_channel_execute_max_out (r->ch);
      size_t fits
          = (size_t)((double)r->hold_cap * (double)DP_DOPPLER_CHANNEL_MAX_BLOCK
                     / (double)bound);
      size_t feed = (fits < RENDER_FEED) ? fits : RENDER_FEED;
      if (feed == 0)
        feed = 1;
      if (r->in_set)
        feed_input (r, feed);
      else if (noise_only)
        dp_wfm_synth_noise_steps (r->syn, r->in, feed);
      else
        dp_wfm_synth_steps (r->syn, r->in, feed);
      r->hold_n = dp_doppler_channel_execute (r->ch, r->in, feed, r->hold,
                                              r->hold_cap);
    }
}

void
dp_wfm_render_steps (dp_wfm_render_t *r, float _Complex *dst, size_t n)
{
  render_pull (r, dst, n, 0);
}

void
dp_wfm_render_noise_steps (dp_wfm_render_t *r, float _Complex *dst, size_t n)
{
  render_pull (r, dst, n, 1);
}

static void
start_segment (dp_wfm_compose_state_t *s)
{
  const dp_wfm_segment_t *g = &s->segs[s->cur];
  /* Resolve this epoch's (possibly ranged) durations once, up front: ON uses
   * cur_num, the trailing gap uses cur_off. A fixed segment (ranged == 0) just
   * copies the scalars, so a non-ranged scene is byte-identical to before. */
  wfm_seg_draw_t d;
  dp_wfm_draw_segment (g, s->epoch, s->instance, s->cur, &d);
  s->cur_num   = d.on;
  s->cur_off   = d.off;
  s->cur_delay = d.delay;
  int ok       = (s->cur_num > 0 && g->n_sources > 0);
  s->n_syn     = 0;
  for (size_t k = 0; k < g->n_sources && ok; k++)
    {
      const dp_wfm_source_t *src = &g->sources[k];
      /* Draw this epoch's ranged source fields (freq/snr/level/f_end) through
         the SAME helper dp_wfm_compose_draws() reports through, so what is
         rendered and what is reported cannot disagree -- see wfm_draw.h on
         the sidecar that assembled one row from two provenances. A fixed
         field passes its scalar through unchanged. */
      wfm_src_draw_t v;
      dp_wfm_draw_source (src, s->epoch, s->instance, s->cur, k, &v);
      const double freq = v.freq, snr = v.snr, f_end = v.f_end;
      s->gain[k] = (float)pow (10.0, v.level / 20.0); /* level → gain */
      /* Construct the synth through the shared SSOT
       * (dp_wfm_compose_build_synth): the identical create + chirp-span +
       * bits/symbols/RRC + per-repeat noise reseed sequence the Plan cache
       * uses, so a cached per-source render is byte-identical to this composed
       * one. freq/snr/f_end are already ranged-resolved above;
       * epoch/seed_advance drive the per-repeat seed. */
      /* A PERSIST source renders through the scene-owned channel in its
         slot, created on first use so a scene that never reaches a segment
         never pays for it. PER_INSTANCE passes NULL and the renderer makes
         its own, which dies with the instance -- the repeated-trial shape. */
      dp_doppler_channel_state_t *borrow = dp_wfm_compose_persist_channel (
          src, g->fs, v.doppler, v.doppler_rate,
          s->pch ? &s->pch[s->pch_off[s->cur] + k] : NULL);
      s->rend[k] = dp_wfm_compose_build_render (
          src, g->fs, s->cur_num, freq, snr, f_end, v.doppler, v.doppler_rate,
          s->epoch, s->seed_advance, s->instance, borrow);
      if (!s->rend[k])
        ok = 0;
      else
        {
          /* With gap_noise off the gaps are hard zeros and are never PULLED
             (render_gap memsets), so the channel never sees the delay: its
             input starts at ON. Declaring the delay anyway would feed it
             `delay` samples of noise ahead of the burst and the burst would
             land after its own ON region -- lost entirely. */
          if (s->rend[k]->ch)
            dp_wfm_render_set_input_timeline (
                s->rend[k], g->gap_noise ? 0u : s->cur_delay, s->cur_num);
          s->n_syn = k + 1; /* track for stop_synths on partial failure */
          dp_wfm_synth_set_data_pacing (s->rend[k]->syn, s->pacing);
          s->stream[k] = (unsigned char)dp_wfm_source_data_is_stream (src);
        }
    }
  if (ok)
    {
      /* The synths stay alive through DELAY, ON, and OFF (advance() tears
       * them down), so the leading and trailing gaps can carry each
       * source's noise term as a seamless continuation. */
      s->phase = s->cur_delay ? PHASE_DELAY : PHASE_ON;
      s->left  = s->cur_delay ? s->cur_delay : s->cur_num;
    }
  else
    {
      /* Failed segment: no live synths — the whole delay + gap span is
       * silence (a bad segment degrades quietly, never wedges the stream).
       */
      stop_synths (s);
      s->phase = PHASE_OFF;
      s->left  = s->cur_delay + s->cur_off;
    }
}

/* Move to the next segment, looping or finishing at the end. A `repeats=N`
 * segment first re-enters itself N times (fresh instance: new ranged draws,
 * fresh AWGN, fixed signal); 0 and 1 both mean a single instance. The
 * outgoing instance's synths die here — they lived through its trailing gap
 * so the gap could carry their noise floor. */
static void
advance (dp_wfm_compose_state_t *s)
{
  stop_synths (s);
  const dp_wfm_segment_t *g    = &s->segs[s->cur];
  size_t                  reps = g->repeats ? g->repeats : 1;
  s->instance++;
  if (s->instance < reps)
    {
      start_segment (s);
      return;
    }
  s->instance = 0;
  s->cur++;
  if (s->cur >= s->n_segs)
    {
      if (s->repeat || s->continuous)
        {
          s->cur = 0;
          s->epoch++; /* next pass: advance every source's seed */
        }
      else
        {
          s->phase = PHASE_DONE;
          return;
        }
    }
  start_segment (s);
}

const char dp_wfm_why_dsss_cont_rate[]
    = "a continuous dsss stream sends at least one chip per data symbol, "
      "and its chip rate fs / sps is below symbol_rate: give fs in Hz (a "
      "segment's default 1.0 is a normalised rate), lower sps, or lower "
      "symbol_rate";

const char dp_wfm_why_snr_and_level[]
    = "in a scene with several sources, a signal source sets its snr or its "
      "level, not both: an explicit noise source (or, with none, the first "
      "source that sets snr) defines the shared noise floor, so another "
      "source's snr is its dB above that floor and its level is derived "
      "from it -- drop the snr or drop the level";

const char dp_wfm_why_count_derived[]
    = "a finite data source -- data, or a carried frame of fixed bits -- "
      "or a lone dsss burst sets its segment's length (its frames, or one "
      "burst), so num_samples is derived: leave it 0, and give repeats for "
      "more";

/* A lone dsss BURST's on-time, which is intrinsic -- exactly one burst,
   n_chips * sps samples -- or 0 when the segment is not one. A dsss
   source inside a multi-source sum is not lone: the mix's span is the
   caller's call. A CONTINUOUS dsss source (symbol_rate > 0) has no
   intrinsic length, and dp_wfm_source_dsss_nchips() answers garbage for
   it, so it is excluded before that is asked. A burst over a DATA SOURCE
   is one burst per frame of it, which the data rule sets. */
static size_t
lone_burst_samples (const dp_wfm_segment_t *g)
{
  if (g->n_sources != 1)
    return 0;
  const dp_wfm_source_t *d = &g->sources[0];
  if (d->type != DP_WFM_SYNTH_DSSS || d->symbol_rate > 0.0 || d->data.len
      || d->data_from_file)
    return 0;
  /* Through the source's own description, so a coding stage that
     lengthens the frame lengthens the segment by the SAME arithmetic the
     assembler uses -- a rate-1/2 inner code doubles both. */
  const size_t nchips = dp_wfm_source_dsss_nchips (d);
  return nchips * (size_t)(d->sps < 1 ? 1 : d->sps);
}

/* The longest finite data source's run, in samples; 0 with none. Sets
 *stream when a source is a stream. */
static size_t
finite_data_samples (const dp_wfm_segment_t *g, int *stream)
{
  size_t finite = 0;
  for (size_t k = 0; k < g->n_sources; k++)
    {
      const dp_wfm_source_t *d = &g->sources[k];
      if (stream && dp_wfm_source_data_is_stream (d))
        *stream = 1;
      const size_t n = (size_t)dp_wfm_source_data_samples (
          d, g->fs, dp_wfm_source_data_frames (d));
      if (n > finite)
        finite = n;
    }
  return finite;
}

int
dp_wfm_segment_sets_length (const dp_wfm_segment_t *seg)
{
  return finite_data_samples (seg, NULL) > 0 || lone_burst_samples (seg) > 0;
}

/* A segment's on-time, its num_samples resolved (docs/design/frames.md,
   "Sending"). A count given -- non-zero, or ranged -- is the caller's (and
   dp_wfm_scene_error() has refused one beside sources that set it). 0
   derives it: the longest finite data source's frames, the others falling
   silent at their end; a stream runs until it ends (the early end in
   execute); a lone dsss burst is one burst; anything else is
   DP_WFM_NUM_SAMPLES_PLAIN. */
static size_t
resolved_num_samples (const dp_wfm_segment_t *g)
{
  if (g->num_samples || (g->ranged & DP_WFM_RANGE_NUM_SAMPLES))
    return g->num_samples;
  int          stream = 0;
  const size_t finite = finite_data_samples (g, &stream);
  if (finite)
    return finite;
  if (stream)
    return SIZE_MAX; /* until the stream ends */
  const size_t burst = lone_burst_samples (g);
  return burst ? burst : DP_WFM_NUM_SAMPLES_PLAIN;
}

/* The rate a segment renders at, by asking every source (so their order
   never changes it): each ofdm source at a default fs names its bandwidth
   (dp_wfm_source_fs), and the segment takes the one they agree on, else
   its own fs. 0 when two named rates differ, with *a / *b the first two
   sources that disagree and *fa / *fb their rates; 1 otherwise. */
static int
segment_rate (const dp_wfm_segment_t *g, double *rate, size_t *a, size_t *b,
              double *fa, double *fb)
{
  int named = 0;
  *rate     = g->fs;
  for (size_t k = 0; k < g->n_sources; k++)
    {
      const double fs = dp_wfm_source_fs (&g->sources[k], g->fs);
      if (fs == g->fs)
        continue;
      if (named && fs != *rate)
        {
          *b  = k;
          *fa = *rate;
          *fb = fs;
          return 0;
        }
      if (!named)
        *a = k;
      *rate = fs;
      named = 1;
    }
  return 1;
}

double
dp_wfm_segment_fs (const dp_wfm_segment_t *seg, double fs)
{
  /* jm hands the segment's stored fs both as the argument and in the copy;
     the copy is what is asked, so a caller passing another rate asks that */
  dp_wfm_segment_t g = *seg;
  g.fs               = fs;
  double rate, fa, fb;
  size_t a, b;
  return segment_rate (&g, &rate, &a, &b, &fa, &fb) ? rate : fs;
}

/* A copy of a scene with every ofdm source's zero-config defaults filled in
   and each segment at the rate its sources agree on (segment_rate; the
   defaults are decided by dp_wfm_source_ofdm_defaults, the one place). The
   segment array and each source array are fresh; what they point at is the
   caller's, so free them with resolved_scene_free and nothing else. NULL,
   with *why, when a source's rate does not resolve or a segment's sources
   name differing rates. Resolving a resolved scene changes nothing. */
static dp_wfm_segment_t *
resolved_scene (const dp_wfm_segment_t *segs, size_t n_segs, const char **why)
{
  dp_wfm_segment_t *rs = dp_xcalloc (n_segs ? n_segs : 1, sizeof *rs);
  for (size_t i = 0; i < n_segs; i++)
    {
      rs[i]           = segs[i];
      const size_t n  = segs[i].n_sources;
      rs[i].sources   = dp_xcalloc (n ? n : 1, sizeof (dp_wfm_source_t));
      const char *bad = NULL;
      for (size_t k = 0; k < n && !bad; k++)
        bad = dp_wfm_source_ofdm_defaults (&segs[i].sources[k], segs[i].fs,
                                           &rs[i].sources[k], NULL);
      double rate, fa, fb;
      size_t a, b;
      if (!bad && !segment_rate (&segs[i], &rate, &a, &b, &fa, &fb))
        {
          /* The sources and their bandwidths, in a thread-local buffer as
             wfm_json.c's refusals with numbers are: no static sentence can
             hold them, and nothing is allocated on the error path. */
          static _Thread_local char msg[256];
          (void)snprintf (msg, sizeof msg,
                          "segment %zu: its ofdm sources %zu (%g MHz) "
                          "and %zu (%g MHz) differ in bandwidth, so at "
                          "the default fs it has no one rate: give the "
                          "segment's fs",
                          i, a, fa / 1e6, b, fb / 1e6);
          bad = msg;
        }
      if (bad)
        {
          for (size_t j = 0; j <= i; j++)
            free (rs[j].sources);
          free (rs);
          *why = bad;
          return NULL;
        }
      rs[i].fs = rate;
    }
  return rs;
}

static void
resolved_scene_free (dp_wfm_segment_t *rs, size_t n_segs)
{
  for (size_t i = 0; i < n_segs; i++)
    free (rs[i].sources);
  free (rs);
}

/* One frequency against half the rate, or NULL. Exactly half is accepted,
   with either sign; the comparison is written so that a NaN is refused. @p
   where is the source's place in its scene, empty for a source on its own. */
static const char *
freq_past_half (const char *where, const char *field, double f, double fs)
{
  const double half = 0.5 * fs;
  if (fabs (f) <= half)
    return NULL;
  /* Thread-local, as the refusals with numbers above are. */
  static _Thread_local char msg[320];
  if (fs == DP_WFM_SEGMENT_FS_DEFAULT)
    (void)snprintf (msg, sizeof msg,
                    "%s%s %.10g is past half the sample rate: fs is 1, so a "
                    "frequency is in cycles a sample, from -0.5 to 0.5. For "
                    "a frequency in Hz give fs, the sample rate in Hz",
                    where, field, f);
  else
    (void)snprintf (msg, sizeof msg,
                    "%s%s %.10g is past half the sample rate: fs is %.10g, "
                    "so a frequency is from %.10g to %.10g. Give a frequency "
                    "inside that, or a higher fs",
                    where, field, f, fs, -half, half);
  return msg;
}

/* Why @p src asks for a frequency its rate cannot hold, or NULL: `freq`,
   and a chirp's `f_end`, at both ends of a range. Past half the rate a
   frequency aliases, and one in Hz whose rate was forgotten lands at 0 Hz
   without a word (#3592). A noise source has no carrier, so its `freq` is
   not read. */
static const char *
source_freq_error (const dp_wfm_source_t *src, double fs, const char *where)
{
  if (src->type == DP_WFM_SYNTH_NOISE)
    return NULL;
  const char *why = freq_past_half (where, "freq", src->freq, fs);
  if (!why && (src->ranged & DP_WFM_RANGE_FREQ))
    why = freq_past_half (where, "freq", src->freq_hi, fs);
  if (why || src->type != DP_WFM_SYNTH_CHIRP)
    return why;
  why = freq_past_half (where, "f_end", src->f_end, fs);
  if (!why && (src->ranged & DP_WFM_RANGE_FEND))
    why = freq_past_half (where, "f_end", src->f_end_hi, fs);
  return why;
}

static const char *scene_error_resolved (const dp_wfm_segment_t *segs,
                                         size_t n_segs, int repeat,
                                         int continuous, int lone);

/* dp_wfm_scene_error(), for a scene (@p lone 0) or a source on its own. */
static const char *
scene_error (const dp_wfm_segment_t *segs, size_t n_segs, int repeat,
             int continuous, int lone)
{
  const char       *why = NULL;
  dp_wfm_segment_t *rs  = resolved_scene (segs, n_segs, &why);
  if (!rs)
    return why;
  why = scene_error_resolved (rs, n_segs, repeat, continuous, lone);
  resolved_scene_free (rs, n_segs);
  return why;
}

const char *
dp_wfm_scene_error (const dp_wfm_segment_t *segs, size_t n_segs, int repeat,
                    int continuous)
{
  return scene_error (segs, n_segs, repeat, continuous, 0);
}

const char *
dp_wfm_source_to_synth_error (const dp_wfm_source_t *src, double fs)
{
  /* A standalone source is a scene of one segment at the bridge's fs, so
     the rules that need a rate are asked too, by the one validator rather
     than a second. The validator fills in an ofdm source's defaults
     itself. */
  dp_wfm_segment_t g
      = { .sources = (dp_wfm_source_t *)src, .n_sources = 1, .fs = fs };
  return scene_error (&g, 1, 0, 0, 1);
}

/* dp_wfm_scene_error's rules, on a scene whose defaults are filled in. */
static const char *
scene_error_resolved (const dp_wfm_segment_t *segs, size_t n_segs, int repeat,
                      int continuous, int lone)
{
  size_t n_stream = 0;
  for (size_t i = 0; i < n_segs; i++)
    for (size_t k = 0; k < segs[i].n_sources; k++)
      {
        const dp_wfm_source_t *src = &segs[i].sources[k];
        const char            *why = dp_wfm_source_error (src);
        if (why)
          return why;
        /* A rate needs the segment's fs, which a source does not carry. The
           synth refuses `!(chips_per_symbol >= 1)` with a bare NULL; this is
           the same comparison on the same number the builder hands it, so
           a NaN is refused too (doppler#1706). */
        if (src->type == DP_WFM_SYNTH_DSSS && src->symbol_rate > 0.0
            && !(dp_wfm_source_dsss_cps (src, segs[i].fs) >= 1.0))
          return dp_wfm_why_dsss_cont_rate;
        if ((why = dp_wfm_ofdm_fs_error (src, segs[i].fs)) != NULL)
          return why;
        /* The place as a scene file spells it: a segment of one source is
           written flat, without "sum". */
        char where[64] = "";
        if (!lone && segs[i].n_sources > 1)
          (void)snprintf (where, sizeof where, "segments[%zu].sum[%zu]: ", i,
                          k);
        else if (!lone)
          (void)snprintf (where, sizeof where, "segments[%zu]: ", i);
        if ((why = source_freq_error (src, segs[i].fs, where)) != NULL)
          return why;
        if (!dp_wfm_source_data_is_stream (src))
          continue;
        /* A stream has no end to repeat and its bytes are gone once read,
           so nothing may play it twice (docs/design/frames.md). */
        if (repeat || continuous)
          return "a stream (--data-from-file -) has no end to repeat: drop "
                 "--repeat and --continuous";
        if (segs[i].repeats > 1)
          return "a stream (--data-from-file -) cannot be played twice: drop "
                 "--repeats";
        if (++n_stream > 1)
          return "stdin can feed one data source in a scene, not two";
      }
  /* The noise model: dp_wfm_resolve_noise() refuses a segment whose
     non-anchor source gives both snr and level, and composing used to say
     only "create_why failed" (doppler#2834). The predicate is the one
     resolve asks, dp_wfm_segment_snr_and_level(). It is asked AFTER every
     source's own reason, so a source that cannot be built says so first.
     A static reason names the rule, as every other reason here does; the
     index of the offending source is the predicate's return value. */
  for (size_t i = 0; i < n_segs; i++)
    if (dp_wfm_segment_snr_and_level (&segs[i]) >= 0)
      return dp_wfm_why_snr_and_level;
  /* A count beside sources that set the length would be
     dropped by the resolution below, so it is refused -- here, where
     every face lands (doppler#1729). */
  for (size_t i = 0; i < n_segs; i++)
    if ((segs[i].num_samples || (segs[i].ranged & DP_WFM_RANGE_NUM_SAMPLES))
        && dp_wfm_segment_sets_length (&segs[i]))
      {
        /* The length they derive is not a count that would be dropped: it
           is what Composer.segments reads back, and a copy of those
           segments must compose. Only a count that is not that length (or a
           range) is refused. */
        dp_wfm_segment_t derived = segs[i];
        derived.num_samples      = 0;
        derived.ranged &= ~(unsigned)DP_WFM_RANGE_NUM_SAMPLES;
        if ((segs[i].ranged & DP_WFM_RANGE_NUM_SAMPLES)
            || segs[i].num_samples != resolved_num_samples (&derived))
          return dp_wfm_why_count_derived;
      }
  return NULL;
}

void
dp_wfm_compose_set_data_pacing (dp_wfm_compose_state_t *state,
                                dp_wfm_data_pacing_t    pacing)
{
  if (!state)
    return;
  state->pacing = pacing;
  /* The synths of the segment in play were built by create, before any
     caller could set this, so they take it here too. Storing the field
     alone left them pulling unpaced: a stream cannot repeat, so its one
     segment was never rebuilt, and `--realtime` never sent an idle frame
     (doppler#1782). */
  for (size_t k = 0; k < state->n_syn; k++)
    if (state->rend[k])
      dp_wfm_synth_set_data_pacing (state->rend[k]->syn, pacing);
}

static dp_wfm_compose_state_t *
compose_create_resolved (const dp_wfm_segment_t *segs, size_t n_segs,
                         int repeat, int continuous, const char **why);

dp_wfm_compose_state_t *
dp_wfm_compose_create (const dp_wfm_segment_t *segs, size_t n_segs, int repeat,
                       int continuous)
{
  return dp_wfm_compose_create_why (segs, n_segs, repeat, continuous, NULL);
}

dp_wfm_compose_state_t *
dp_wfm_compose_create_why (const dp_wfm_segment_t *segs, size_t n_segs,
                           int repeat, int continuous, const char **why)
{
  if (!segs || n_segs == 0)
    return NULL;
  /* Everything below works on the scene as it renders: each ofdm source's
     zero-config defaults filled in and its segment at the rate it renders
     at, so the composer holds, renders and writes no "auto". The copy's
     arrays are this function's; what they point at stays the caller's. */
  const char       *unresolved = NULL;
  dp_wfm_segment_t *given      = resolved_scene (segs, n_segs, &unresolved);
  if (!given)
    {
      if (why)
        *why = unresolved;
      return NULL;
    }
  dp_wfm_compose_state_t *made
      = compose_create_resolved (given, n_segs, repeat, continuous, why);
  resolved_scene_free (given, n_segs);
  return made;
}

static dp_wfm_compose_state_t *
compose_create_resolved (const dp_wfm_segment_t *segs, size_t n_segs,
                         int repeat, int continuous, const char **why)
{
  /* Refuse a frame no source in this scene can carry, BEFORE anything is
     built. Deferring it to build time would reach dp_wfm_compose_build_synth,
     whose NULL the streaming path turns into a silent gap — and a silent gap
     is how the frame fields came to be accepted and dropped in the first
     place. */
  const char *bad = dp_wfm_scene_error (segs, n_segs, repeat, continuous);
  if (bad)
    {
      if (why)
        *why = bad;
      return NULL;
    }
  /* The frame is not the only thing a source can get wrong: anything the
     synth itself refuses (a PN length with no m-sequence, doppler#1590) took
     the same silent-gap path. So build each source once, here, through the
     SAME builder the render uses, and refuse the scene if any cannot be
     built. Asking the builder rather than restating its rules keeps one
     validator; the ranged fields are drawn per instance and do not decide
     whether a source can exist, so the base values stand for them. */
  for (size_t i = 0; i < n_segs; i++)
    for (size_t k = 0; k < segs[i].n_sources; k++)
      {
        /* The on-time the render will use; a stream's has no end, which
           the builder reads as none. */
        const size_t           on     = resolved_num_samples (&segs[i]);
        const size_t           on_len = on == SIZE_MAX ? 0 : on;
        const dp_wfm_source_t *src    = &segs[i].sources[k];
        dp_wfm_synth_state_t  *syn    = dp_wfm_compose_build_synth (
            src, segs[i].fs, on_len, src->freq, src->snr, src->f_end, 0u,
            DP_WFM_SEED_ADVANCE_NONE, 0u);
        if (!syn)
          return NULL;
        dp_wfm_synth_destroy (syn);
      }
  dp_wfm_compose_state_t *s = calloc (1, sizeof (*s));
  if (!s)
    return NULL;
  s->ops  = &scene_ops;
  s->segs = calloc (n_segs, sizeof (*s->segs));
  if (!s->segs)
    {
      free (s);
      return NULL;
    }
  /* Deep-copy each segment's source list, including any bits pattern (so the
   * composer owns its own copy and the caller keeps theirs). */
  for (size_t i = 0; i < n_segs; i++)
    {
      s->segs[i] = segs[i]; /* scalar fields (the sources ptr is replaced) */
      size_t ns  = segs[i].n_sources;
      s->segs[i].sources = calloc (ns ? ns : 1, sizeof (dp_wfm_source_t));
      if (!s->segs[i].sources)
        {
          for (size_t j = 0; j < i; j++)
            free_segment_sources (&s->segs[j]);
          free (s->segs);
          free (s);
          return NULL;
        }
      for (size_t k = 0; k < ns; k++)
        {
          s->segs[i].sources[k] = segs[i].sources[k]; /* scalar fields */
          copy_source_arrays (&s->segs[i].sources[k], &segs[i].sources[k]);
          /* The truth is this composer's own run's: segments borrowed from
             another composer after its run must not arrive with that
             run's counts already in them. */
          s->segs[i].sources[k].data_sent = (dp_wfm_data_stats_t){ 0 };
        }
      /* Resolved on the private copy, so the caller's struct is untouched
         and every face resolves identically: a record emits the real span,
         and omits it where the sources set it
         (dp_wfm_segment_sets_length()). */
      s->segs[i].num_samples = resolved_num_samples (&segs[i]);
    }
  /* Resolve the per-segment noise model on the copy (may append a noise
   * source) — runs here so every face resolves identically. No-op at 1 src. */
  if (dp_wfm_resolve_noise (s->segs, n_segs) != 0)
    {
      for (size_t i = 0; i < n_segs; i++)
        free_segment_sources (&s->segs[i]);
      free (s->segs);
      free (s);
      return NULL;
    }
  /* Widest (post-resolve) source list sizes the syn/gain arrays. */
  size_t max_src = 1;
  for (size_t i = 0; i < n_segs; i++)
    if (s->segs[i].n_sources > max_src)
      max_src = s->segs[i].n_sources;
  s->rend    = calloc (max_src, sizeof (*s->rend));
  s->gain    = dp_mallocn (max_src, sizeof (*s->gain));
  s->stream  = dp_xcalloc (max_src, sizeof (*s->stream));
  s->scratch = dp_mallocn (SCRATCH_CAP, sizeof (*s->scratch));
  /* PERSIST slots, allocated only when a source actually asks for one: a
     scene with no persisting Doppler carries no extra state at all. The
     offsets are a prefix sum over segments, so slot (seg, k) is one add. */
  size_t persist = 0, slots = 0;
  for (size_t i = 0; i < n_segs; i++)
    {
      slots += s->segs[i].n_sources;
      for (size_t k = 0; k < s->segs[i].n_sources; k++)
        if (s->segs[i].sources[k].doppler_lifetime == DP_WFM_DOPPLER_PERSIST)
          persist = 1;
    }
  if (persist)
    {
      s->pch     = dp_xcalloc (slots ? slots : 1, sizeof (*s->pch));
      s->pch_off = dp_xcalloc (n_segs, sizeof (*s->pch_off));
      s->pch_n   = slots;
      for (size_t i = 1; i < n_segs; i++)
        s->pch_off[i] = s->pch_off[i - 1] + s->segs[i - 1].n_sources;
    }
  if (!s->rend || !s->gain || !s->scratch)
    {
      for (size_t i = 0; i < n_segs; i++)
        free_segment_sources (&s->segs[i]);
      free (s->segs);
      free (s->rend);
      free (s->gain);
      free (s->stream);
      free (s->scratch);
      free (s->pch);
      free (s->pch_off);
      free (s);
      return NULL;
    }
  s->syn_cap    = max_src;
  s->n_segs     = n_segs;
  s->repeat     = repeat;
  s->continuous = continuous != 0;
  s->cur        = 0;
  start_segment (s);
  return s;
}

/* Render k gap samples (leading delay or trailing off-time) at out. The
 * gap carries the segment's noise floor: every live source contributes only
 * its additive-AWGN term, at its gain — the same streams that noise the
 * on-time, continued (gap_noise=auto). With no live synths (failed segment)
 * or gap_noise=off the gap is exact zeros, as before. Mirrors the ON path's
 * 1-source / N-source split so face parity holds sample-for-sample. */
static void
render_gap (dp_wfm_compose_state_t *s, float _Complex *out, size_t k)
{
  const dp_wfm_segment_t *g = &s->segs[s->cur];
  if (s->n_syn == 0 || g->gap_noise)
    {
      memset (out, 0, k * sizeof *out);
      return;
    }
  if (s->n_syn == 1)
    {
      dp_wfm_render_noise_steps (s->rend[0], out, k);
      if (s->gain[0] != 1.0f)
        for (size_t j = 0; j < k; j++)
          out[j] *= s->gain[0];
      return;
    }
  dp_wfm_render_noise_steps (s->rend[0], s->scratch, k);
  float g0 = s->gain[0];
  for (size_t j = 0; j < k; j++)
    out[j] = g0 * s->scratch[j];
  for (size_t sx = 1; sx < s->n_syn; sx++)
    {
      dp_wfm_render_noise_steps (s->rend[sx], s->scratch, k);
      float gs = s->gain[sx];
      dp_wfm_add_scaled (out, s->scratch, k, gs);
    }
}

/* How many of the @p k samples just rendered precede the end of the
 * segment's data STREAMS: k while any stream is still running (or there is
 * none), else the frame boundary every stream has reached, counted from the
 * start of ON. A stream ends where its last frame does -- frames started,
 * idle ones included, times its samples per frame -- so the run stops on a
 * frame boundary rather than running on in silence (docs/design/frames.md,
 * "Sending"). The synth latches the end lazily, at the first bit of the frame
 * it could not draw, which is always inside or before this chunk. */
static size_t
stream_keep (const dp_wfm_compose_state_t *s, size_t k)
{
  uint64_t end = 0;
  int      any = 0;
  for (size_t sx = 0; sx < s->n_syn; sx++)
    {
      if (!s->stream[sx])
        continue;
      const dp_wfm_synth_state_t *syn = s->rend[sx]->syn;
      if (!dp_wfm_synth_data_ended (syn))
        return k;
      dp_wfm_data_stats_t st;
      dp_wfm_data_stats (dp_wfm_synth_data_source (syn), &st);
      const dp_wfm_segment_t *g = &s->segs[s->cur];
      const uint64_t          b = dp_wfm_source_data_samples (
          &g->sources[sx], g->fs, st.frames + st.idle_frames);
      if (b > end)
        end = b;
      any = 1;
    }
  if (!any)
    return k;
  const uint64_t before = s->cur_num - s->left;
  if (end >= before + k)
    return k;
  return end > before ? (size_t)(end - before) : 0u;
}

/* The one emit loop. With @p fs non-NULL it also stops where the rate
   changes -- at the advance into a segment whose fs differs from the
   samples already written -- and reports the rate of what it wrote. With
   NULL it is dp_wfm_compose_execute(), unchanged. */
static size_t
execute (dp_wfm_compose_state_t *state, float _Complex *out, size_t max,
         double *fs)
{
  if (!state) /* NULL-safe like the file's other entry points (#2647) */
    return 0;
  size_t i    = 0;
  double rate = 0.0; /* the rate of the samples written so far */
  while (i < max)
    {
      if (state->phase == PHASE_DONE)
        break;
      if (state->phase == PHASE_ON)
        {
          if (state->left == 0)
            {
              /* ON drained → trailing off-time gap (synths stay alive so
               * the gap carries their noise floor), then advance. */
              state->phase = PHASE_OFF;
              state->left  = state->cur_off;
              continue;
            }
          size_t k = max - i;
          if (k > state->left)
            k = state->left;
          rate = state->segs[state->cur].fs;

          if (state->n_syn == 1)
            {
              /* ── 1 source: the original single-synth path, VERBATIM ──
               * Pull the ON run as a block through the *same*
               * dp_wfm_synth_steps() the wavegen CLI uses, so composer and CLI
               * are byte-identical by construction. (Under -ffast-math a
               * per-sample dp_wfm_synth_step() loop contracts `sym*carrier +
               * noise` to an FMA on arm64 while the block path rounds
               * separately — QPSK's ±1/√2 leg exposed that as #67;
               * dp_wfm_synth_steps() is chunk-invariant, so block size is
               * free.) The Phase-3 level gain is a post-multiply here (no-op
               * at 0 dB). */
              dp_wfm_render_steps (state->rend[0], out + i, k);
              if (state->gain[0] != 1.0f)
                for (size_t j = 0; j < k; j++)
                  out[i + j] *= state->gain[0];
            }
          else
            {
              /* ── N sources: one fixed-order scale-then-add into scratch ──
               * Source 0 initialises out; 1..n-1 add. Same source order, same
               * sample order on every face (one routine, one shared object).
               */
              if (k > (size_t)SCRATCH_CAP)
                k = SCRATCH_CAP;
              dp_wfm_render_steps (state->rend[0], state->scratch, k);
              float g0 = state->gain[0];
              for (size_t j = 0; j < k; j++)
                out[i + j] = g0 * state->scratch[j];
              for (size_t sx = 1; sx < state->n_syn; sx++)
                {
                  dp_wfm_render_steps (state->rend[sx], state->scratch, k);
                  float gs = state->gain[sx];
                  dp_wfm_add_scaled (out + i, state->scratch, k, gs);
                }
            }
          /* A data stream that ended inside this chunk ends the ON phase on
             its frame boundary; what was rendered past it is dropped. */
          const size_t keep = stream_keep (state, k);
          if (keep < k)
            {
              i += keep;
              state->left = 0;
              continue;
            }
          i += k;
          state->left -= k;
        }
      else
        { /* PHASE_DELAY (leading) or PHASE_OFF (trailing) gap */
          if (state->left == 0)
            {
              if (state->phase == PHASE_DELAY)
                {
                  /* Delay drained → the burst itself. */
                  state->phase = PHASE_ON;
                  state->left  = state->cur_num;
                }
              else
                {
                  advance (state);
                  if (fs && i > 0 && state->phase != PHASE_DONE
                      && state->segs[state->cur].fs != rate)
                    break; /* the next sample is at another rate */
                }
              continue;
            }
          size_t k = max - i;
          if (k > state->left)
            k = state->left;
          if (k > (size_t)SCRATCH_CAP && state->n_syn > 1)
            k = SCRATCH_CAP; /* N-source gap accumulates via scratch */
          rate = state->segs[state->cur].fs;
          render_gap (state, out + i, k);
          i += k;
          state->left -= k;
        }
    }
  /* Every sample written is at `rate`: a rate change breaks out above
     before the first sample at the next one. */
  if (fs && i > 0)
    *fs = rate;
  return i;
}

size_t
dp_wfm_compose_execute (dp_wfm_compose_state_t *state, float _Complex *out,
                        size_t max)
{
  return execute (state, out, max, NULL);
}

size_t
dp_wfm_compose_execute_rate (dp_wfm_compose_state_t *state,
                             float _Complex *out, size_t max, double *fs)
{
  return execute (state, out, max, fs);
}

const dp_wfm_segment_t *
dp_wfm_compose_segments (const dp_wfm_compose_state_t *state, size_t *n_out,
                         int *repeat, int *continuous)
{
  if (!state) /* no composer: no segments, flags cleared (#2647) */
    {
      if (n_out)
        *n_out = 0;
      if (repeat)
        *repeat = 0;
      if (continuous)
        *continuous = 0;
      return NULL;
    }
  keep_truth (state);
  if (n_out)
    *n_out = state->n_segs;
  if (repeat)
    *repeat = state->repeat;
  if (continuous)
    *continuous = state->continuous;
  return state->segs;
}

void
dp_wfm_compose_set_seed_advance (dp_wfm_compose_state_t *state, int mode)
{
  if (state && mode >= DP_WFM_SEED_ADVANCE_NONE
      && mode <= DP_WFM_SEED_ADVANCE_ALL)
    state->seed_advance = mode;
}

int
dp_wfm_compose_seed_advance (const dp_wfm_compose_state_t *state)
{
  return state ? state->seed_advance : DP_WFM_SEED_ADVANCE_NONE;
}

void
dp_wfm_compose_destroy (dp_wfm_compose_state_t *state)
{
  if (state)
    {
      stop_synths (state);
      /* The PERSIST channels outlive every renderer by design, so this is
         the only place that can free them. */
      for (size_t i = 0; i < state->pch_n; i++)
        if (state->pch[i])
          dp_doppler_channel_destroy (state->pch[i]);
      for (size_t i = 0; i < state->n_segs; i++)
        free_segment_sources (&state->segs[i]);
      free (state->segs);
      free (state->rend);
      free (state->gain);
      free (state->stream);
      free (state->scratch);
      free (state->pch);
      free (state->pch_off);
      free (state);
    }
}
