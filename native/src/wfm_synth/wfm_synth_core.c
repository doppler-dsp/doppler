#include "doppler/wfm_synth/wfm_synth_core.h"
#include "doppler/wfm/wfm_private.h"

#include "doppler/mpsk/mpsk_core.h" /* dp_mpsk_constellation — the ONE map */
#include "doppler/wfm/wfm_dsp.h" /* dp_wfm_polyphase_bank — the RRC polyphase bank */

/* The register state a source's seed starts a PN at. The seed also seeds
   the noise, so it ranges freely (a scene's `1000 + k`), and a value whose
   low pn_length bits are zero would be the all-zero register -- a constant
   stream (doppler#1640). It starts at 1 instead, exactly as seed 0 does;
   dp_pn_create itself refuses a masked-zero seed, since there the seed IS
   the register state and zero means nothing. */
static uint64_t
pn_start_state (uint32_t seed, int pn_length)
{
  return (seed & dp_pn_register_mask ((uint32_t)pn_length)) ? seed : 1u;
}

dp_wfm_synth_state_t *
dp_wfm_synth_create (int type, double fs, double freq, double snr,
                     int snr_mode, uint32_t seed, int sps, int pn_length,
                     uint64_t pn_poly, int lfsr, double f_end)
{
  dp_wfm_synth_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  obj->wtype   = type;
  obj->nsps    = (sps < 1) ? 1 : sps;
  obj->sym_pos = 0;
  obj->cur_re  = (type == DP_WFM_SYNTH_TONE || type == DP_WFM_SYNTH_CHIRP)
                     ? 1.0f
                     : 0.0f;
  obj->cur_im  = 0.0f;
  obj->fir     = NULL; /* dense RRC FIR (non-pow2 sps), via set_rrc() */
  obj->shaper  = NULL; /* polyphase RRC shaper (pow2 sps), via set_rrc() */
  obj->primed  = 0;

  /* Chirp: store the normalised start/end frequencies (freq is the start, the
   * instantaneous frequency at t=0). The per-sample slope chirp_k locks when
   * dp_wfm_synth_set_chirp_span() is called; until then it is 0, a CW tone at
   * the start frequency on step() and steps() alike. */
  obj->chirp_f0   = (fs != 0.0) ? freq / fs : 0.0;
  obj->chirp_fend = (fs != 0.0) ? f_end / fs : 0.0;
  obj->chirp_k    = 0.0;
  obj->chirp_ph   = 0.0;
  obj->chirp_n    = 0;
  obj->chirp_span = 0;
  /* Bit-pattern state attached later via dp_wfm_synth_set_bits(). */
  obj->bits      = NULL;
  obj->n_bits    = 0;
  obj->bit_idx   = 0;
  obj->bit_mod   = 1; /* default bpsk */
  obj->noise_bps = (snr_mode == 2) ? dp_wfm_synth_bps (type) : 0;
  /* Complex-symbol stream attached later via dp_wfm_synth_set_symbols(). */
  obj->symbols      = NULL;
  obj->n_symbols    = 0;
  obj->sym_read_idx = 0;
  obj->n_overlap    = 0;
  obj->carry        = NULL;

  /* LO carrier only when there is a frequency offset: at freq 0 the carrier
   * is the constant 1, so mixing is a no-op and is skipped entirely (a
   * baseband waveform pays no NCO cost). Pure noise never has an LO; a chirp
   * synthesises its own swept carrier rather than a static LO. */
  if (type != DP_WFM_SYNTH_NOISE && type != DP_WFM_SYNTH_CHIRP && freq != 0.0)
    {
      obj->lo = dp_lo_create (fs != 0.0 ? freq / fs : 0.0);
      if (!obj->lo)
        {
          free (obj);
          return NULL;
        }
    }

  /* PN chip/data source for pn/bpsk/qpsk; poly 0 → MLS poly for the length */
  if (type >= DP_WFM_SYNTH_PN && type <= DP_WFM_SYNTH_QPSK)
    {
      uint64_t poly
          = pn_poly ? pn_poly : dp_wfm_synth_mls_poly ((uint32_t)pn_length);
      /* No MLS table entry for this length, or a poly with a bit above the
         register, which dp_pn_create would mask -- to no feedback at all
         for 0x40 on a 5-bit register (doppler#1636). */
      if (poly == 0 || !dp_pn_fits_register (poly, (uint32_t)pn_length))
        {
          if (obj->lo)
            dp_lo_destroy (obj->lo);
          free (obj);
          return NULL;
        }
      obj->pn = dp_pn_create (poly, pn_start_state (seed, pn_length),
                              (uint32_t)pn_length, lfsr);
      if (!obj->pn)
        {
          if (obj->lo)
            dp_lo_destroy (obj->lo);
          free (obj);
          return NULL;
        }
    }
  /* dsss also gets a PN — the data source for continuous
     DP_WFM_DSSS_DATA_PRBS, seeded with the source seed so a receiver
     regenerates the bits. NON-fatal on a bad pn_length: a burst dsss never
     touches the PN, so it must not fail to build over an unused knob;
     continuous prbs rejects a NULL pn in dp_wfm_synth_set_dsss_cont instead.
   */
  else if (type == DP_WFM_SYNTH_DSSS)
    {
      uint64_t poly
          = pn_poly ? pn_poly : dp_wfm_synth_mls_poly ((uint32_t)pn_length);
      if (poly != 0 && dp_pn_fits_register (poly, (uint32_t)pn_length))
        obj->pn = dp_pn_create (poly, pn_start_state (seed, pn_length),
                                (uint32_t)pn_length, lfsr);
    }

  /* AWGN at the resolved SNR. snr_mode: 0 auto, 1 fs, 2 ebno, 3 esno.
   * Noise is generated only when requested: type=noise always; otherwise only
   * when snr < DP_WFM_SYNTH_SNR_CLEAN (so a clean waveform skips AWGN
   * entirely).
   */
  int want_noise
      = (type == DP_WFM_SYNTH_NOISE) || (snr < DP_WFM_SYNTH_SNR_CLEAN);
  if (type == DP_WFM_SYNTH_NOISE)
    {
      obj->awgn
          = dp_awgn_create ((uint64_t)seed, (float)(1.0 / 1.4142135623730951));
    }
  else if (snr < DP_WFM_SYNTH_SNR_CLEAN)
    {
      int mode = snr_mode;
      if (mode == 0)
        /* *psk → esno; tone/pn/chirp/bits → fs. DSSS stays fs HERE and is
           pre-referred by the composer instead: its Es spans one DATA symbol,
           and the codes that set the spreading factor attach after create(),
           so this is the best that can be said at this point. */
        mode
            = (type == DP_WFM_SYNTH_BPSK || type == DP_WFM_SYNTH_QPSK) ? 3 : 1;
      /* The conversion itself is dp_wfm_synth_snr_over_fs() — shared with the
         composer's per-segment noise floor and with the Plan stimulus engine,
         so a bundled noisy source and a resolved one cannot place different
         noise for the same requested SNR. Only the auto mapping above and the
         span below are ours; both legitimately differ per caller. */
      double snr_fs = dp_wfm_synth_snr_over_fs (mode, dp_wfm_synth_bps (type),
                                                (double)obj->nsps, snr);
      float  amp = sqrtf (1.0f / (2.0f * powf (10.0f, (float)snr_fs / 10.0f)));
      obj->awgn  = dp_awgn_create ((uint64_t)seed, amp);
    }
  if (want_noise && !obj->awgn)
    {
      if (obj->pn)
        dp_pn_destroy (obj->pn);
      if (obj->lo)
        dp_lo_destroy (obj->lo);
      free (obj);
      return NULL;
    }
  return obj;
}

/* Whether this engine can run type `t`, with the polyphase shaper attached
   or not: the one rule set_wtype and set_state both ask, so a type the
   setter refuses cannot arrive in a blob either (#2095). A pn/bpsk/qpsk step
   reads the PN source, and so does the shaper for every type but symbols,
   bits and dsss (dp_wfm_synth_next_symbol). create() builds that source only
   for those three types, and for dsss when its length has an MLS
   polynomial. */
static int
wfm_synth_runnable (const dp_wfm_synth_state_t *s, int t, int shaped)
{
  if (t < DP_WFM_SYNTH_TONE || t > DP_WFM_SYNTH_FRAMES)
    return 0;
  /* A frames synth has its frame buffers and renderer installed, and no other
     synth has them: the type neither enters nor leaves frames by a setter or a
     blob. */
  if ((t == DP_WFM_SYNTH_FRAMES) != (s->wtype == DP_WFM_SYNTH_FRAMES))
    return 0;
  const int reads_pn
      = (t >= DP_WFM_SYNTH_PN && t <= DP_WFM_SYNTH_QPSK)
        || (shaped && t != DP_WFM_SYNTH_SYMBOLS && t != DP_WFM_SYNTH_BITS
            && t != DP_WFM_SYNTH_DSSS);
  return !reads_pn || s->pn != NULL;
}

int
dp_wfm_synth_set_rrc (dp_wfm_synth_state_t *state, const float *taps,
                      size_t ntaps)
{
  /* Pulse shaping applies to the symbol carriers: pn/bpsk/qpsk, the user
   * bit-pattern source (bits), the complex-symbol stream (symbols), and the
   * dsss chip stream (chip-rate shaping). */
  if ((state->wtype < DP_WFM_SYNTH_PN || state->wtype > DP_WFM_SYNTH_QPSK)
      && state->wtype != DP_WFM_SYNTH_BITS
      && state->wtype != DP_WFM_SYNTH_SYMBOLS
      && state->wtype != DP_WFM_SYNTH_DSSS)
    return 0;
  if (!taps || ntaps == 0)
    return -1;
  /* Scale the (unit-energy) taps by sqrt(sps) here, in one place, so the
   * symbol-rate impulse train (one impulse per sps samples → mean power
   * 1/sps) comes out at unit average power — and every caller that passes the
   * raw dp_wfm_rrc_taps() output gets byte-identical shaping. */
  int    sps    = state->nsps;
  float  scale  = (float)sqrt ((double)sps);
  float *scaled = dp_mallocn (ntaps, sizeof (float));
  if (!scaled)
    return -1;
  for (size_t i = 0; i < ntaps; i++)
    scaled[i] = taps[i] * scale;

  /* Power-of-two sps: shape with a polyphase resamp view over the RRC bank
   * instead of the dense FIR — same convolution, ~sps× fewer MACs (the dense
   * FIR wastes (sps-1)/sps of every tap on the impulse train's structural
   * zeros). resamp's branch select needs a power-of-two phase count, so an odd
   * sps keeps the dense FIR. The bank is the polyphase decomposition of the
   * already-scaled taps (interpolate-by-sps at rate = sps). */
  if (sps >= 1 && (sps & (sps - 1)) == 0)
    {
      size_t nphases = (size_t)sps;
      size_t nptaps  = (ntaps + nphases - 1) / nphases;
      /* A count that would wrap saturates, and dp_mallocn refuses it. */
      float *bank
          = dp_mallocn (dp_size_mul_sat (nphases, nptaps), sizeof (float));
      if (!bank)
        {
          free (scaled);
          return -1;
        }
      dp_wfm_polyphase_bank (scaled, ntaps, nphases, nptaps, bank);
      dp_resamp_state_t *sh
          = dp_resamp_create_custom (nphases, nptaps, bank, (double)sps);
      free (bank);
      free (scaled);
      if (!sh)
        return -1;
      if (state->shaper)
        dp_resamp_destroy (state->shaper);
      if (state->fir)
        {
          dp_fir_destroy (state->fir);
          state->fir = NULL;
        }
      state->shaper = sh;
      state->primed = 0;
      return 0;
    }

  /* Non-power-of-two sps: dense FIR fallback. */
  dp_fir_state_t *fir = dp_fir_create_real (scaled, ntaps);
  free (scaled);
  if (!fir)
    return -1;
  if (state->fir)
    dp_fir_destroy (state->fir);
  if (state->shaper)
    {
      dp_resamp_destroy (state->shaper);
      state->shaper = NULL;
    }
  state->fir = fir;
  return 0;
}

int
dp_wfm_synth_set_bits (dp_wfm_synth_state_t *state, const uint8_t *bits,
                       size_t n, int modulation)
{
  if (state->wtype != DP_WFM_SYNTH_BITS)
    return 0; /* no-op for every other type */
  if (!bits || n == 0 || modulation < 0 || modulation > 3)
    return -1;
  uint8_t *copy = malloc (n);
  if (!copy)
    return -1;
  for (size_t i = 0; i < n; i++)
    copy[i] = bits[i] ? 1u : 0u; /* normalise to 0/1 */
  free (state->bits);
  state->bits    = copy;
  state->n_bits  = n;
  state->bit_idx = 0;
  /* create() placed the noise for its type's bits per symbol, all it could
     know. A symbol's energy is fixed, so at one Eb/N0 the noise power falls
     as the bits it carries grow. The 0/1 line (0) carries one. */
  const int bps = modulation > 0 ? modulation : 1;
  if (state->noise_bps && state->awgn && state->noise_bps != bps)
    {
      const float ratio = (float)state->noise_bps / (float)bps;
      (void)dp_awgn_set_amplitude (
          state->awgn, dp_awgn_get_amplitude (state->awgn) * sqrtf (ratio));
      state->noise_bps = bps;
    }
  state->bit_mod = modulation;
  /* A new pattern is a new source: whatever refill fed the old one no
     longer describes these bits. */
  (void)dp_wfm_synth_set_refill (state, NULL, NULL, NULL);
  return 0;
}

int
dp_wfm_synth_set_refill (dp_wfm_synth_state_t  *state,
                         dp_wfm_synth_refill_fn fn, void *user,
                         void (*free_user) (void *))
{
  /* A pattern the bit cursor plays: a bits frame, a dsss burst's chips
     (each burst one frame of the source), or a continuous dsss stream's
     payload, read a bit per data symbol. A continuous stream with no
     payload (code-only, or its own PRBS) has nothing to refill. */
  const int dsss   = state->wtype == DP_WFM_SYNTH_DSSS
                     && (!(state->chips_per_symbol > 0.0)
                         || state->data_mode == DP_WFM_DSSS_DATA_BITS);
  const int frames = state->wtype == DP_WFM_SYNTH_FRAMES && state->frames;
  if (fn
      && ((state->wtype != DP_WFM_SYNTH_BITS && !dsss && !frames)
          || !state->bits || !state->n_bits))
    return -1;
  if (state->refill_free)
    state->refill_free (state->refill_user);
  state->refill      = fn;
  state->refill_user = user;
  state->refill_free = fn ? free_user : NULL;
  /* Detached at a frame boundary, the data ends at the next draw, so the
     spent frame's tail is never played: dropped now, as the end drops it
     (dp_wfm_synth_frames_end), so a source attached again starts with none
     and a blob taken here needs no re-render. */
  if (!fn && frames && state->sym_read_idx >= state->n_symbols)
    for (size_t k = 0; k < state->n_overlap; k++)
      state->symbols[state->n_symbols + k] = 0.0f;
  /* A triplet belongs to the refill it was given for. */
  state->refill_state = NULL;
  state->data_ended   = 0;
  state->refused      = 0; /* the flag says why data_ended is set */
  if (!fn && state->bit_idx >= state->n_bits)
    state->bit_idx = 0; /* detached at a boundary: cycle from the top */
  return 0;
}

int
dp_wfm_synth_set_refill_state (dp_wfm_synth_state_t              *state,
                               const dp_wfm_synth_refill_state_t *ops)
{
  if (!state->refill)
    return -1;
  state->refill_state = ops;
  return 0;
}

int
dp_wfm_synth_attach_frames (dp_wfm_synth_state_t *state,
                            dp_wfm_synth_frame_fn fn, void    *user,
                            void (*free_user) (void *), size_t n_bits,
                            size_t n_out)
{
  if (state->wtype != DP_WFM_SYNTH_FRAMES)
    return -1;
  if (!fn)
    {
      /* detach: the frame in play plays out and the data then ends; at a
         boundary the spent frame's tail is never played, so it goes now */
      if (state->sym_read_idx >= state->n_symbols)
        for (size_t k = 0; k < state->n_overlap; k++)
          state->symbols[state->n_symbols + k] = 0.0f;
      if (state->frames_free)
        state->frames_free (state->frames_user);
      state->frames       = NULL;
      state->frames_user  = NULL;
      state->frames_free  = NULL;
      state->frames_state = NULL;
      return 0;
    }
  if (n_bits == 0 || n_bits > DP_WFM_SYNTH_FRAME_MAX || n_out == 0
      || n_out > DP_WFM_SYNTH_FRAME_MAX)
    return -1;
  /* Both are at most 2^24 (the cap above), allocated by the library's own
     helper, which aborts on exhaustion as every allocation here does. */
  uint8_t        *bits = dp_xcalloc (n_bits, 1);
  float _Complex *syms = dp_xcalloc (n_out, sizeof *syms);
  if (state->frames_free)
    state->frames_free (state->frames_user);
  free (state->bits);
  free (state->symbols);
  free (state->carry);
  state->carry        = NULL;
  state->n_overlap    = 0; /* a new renderer sets its own */
  state->bits         = bits;
  state->n_bits       = n_bits;
  state->bit_idx      = 0;
  state->symbols      = syms;
  state->n_symbols    = n_out;
  state->sym_read_idx = n_out; /* no frame drawn yet */
  state->frames       = fn;
  state->frames_user  = user;
  state->frames_free  = free_user;
  state->frames_state = NULL;
  state->frames_done  = 0;
  state->refused      = 0;
  state->data_ended   = 0;
  /* a new renderer is a new source: whatever refill fed the old one no longer
     describes these bits */
  (void)dp_wfm_synth_set_refill (state, NULL, NULL, NULL);
  return 0;
}

int
dp_wfm_synth_attach_frames_state (dp_wfm_synth_state_t              *state,
                                  const dp_wfm_synth_refill_state_t *ops)
{
  if (!state->frames)
    return -1;
  state->frames_state = ops;
  return 0;
}

int
dp_wfm_synth_attach_frames_overlap (dp_wfm_synth_state_t *state,
                                    size_t                n_overlap)
{
  if (!state->frames || state->frames_done != 0
      || n_overlap > state->n_symbols)
    return -1;
  /* The frame and its tail, zeroed: the first frame's carry is the zeros
     past the frame, so nothing is added to it. Both are at most 2^25
     samples (the frame's cap, twice). */
  float _Complex *syms
      = dp_xcalloc (state->n_symbols + n_overlap, sizeof *syms);
  float _Complex *carry
      = n_overlap ? dp_xcalloc (n_overlap, sizeof *carry) : NULL;
  free (state->symbols);
  free (state->carry);
  state->symbols   = syms;
  state->carry     = carry;
  state->n_overlap = n_overlap;
  return 0;
}

int
dp_wfm_synth_frames_refused (const dp_wfm_synth_state_t *state)
{
  return state->refused != 0;
}

/* The symbol-position counter indexes the one-symbol chip buffer the kernel
   fills a hold at a time, so it must lie in [0, nsps) and nsps must be at
   least 1: a value past the buffer reads uninitialised chips, and nsps == 0
   divides by zero in `first`/`nb`. set_state, set_sym_pos and set_nsps all
   ask this one predicate, so no path can reach the kernel with a value the
   others refuse (#2142). */
static int
dp_wfm_synth_sym_pos_ok (int sym_pos, int nsps)
{
  return nsps >= 1 && sym_pos >= 0 && sym_pos < nsps;
}

/* The continuous-DSSS clock a blob may carry (#2745). After chip_n chips the
   kernel has opened symbol sym_idx on its edge, so dp_wfm_dsss_cont_edge
   (sym_idx) <= chip_n - 1 < dp_wfm_dsss_cont_edge (sym_idx + 1): that is the
   whole relation, and it is the same clock the kernel runs. It is checked
   after two cheap bounds, because cont_edge walks chip by chip from a seed
   and a forged sym_idx never ends that walk (the double quotient stops
   changing past 2^53, and the out-of-range cast is UB): chip_n stays where a
   double holds it exactly, and sym_idx stays within a symbol of chip_n / cps.
   *next_edge is the derived value the commit installs. */
static int
dp_wfm_synth_clock_ok (uint64_t chip_n, uint64_t sym_idx, double cps,
                       uint64_t *next_edge)
{
  if (chip_n == 0)
    return sym_idx == 0;
  if (chip_n > ((uint64_t)1 << 53)
      || (double)sym_idx > (double)chip_n / cps + 1.0)
    return 0;
  *next_edge = dp_wfm_dsss_cont_edge (sym_idx + 1u, cps);
  return dp_wfm_dsss_cont_edge (sym_idx, cps) <= chip_n - 1u
         && chip_n - 1u < *next_edge;
}

const char *
dp_wfm_synth_state_refusal (const dp_wfm_synth_state_t *state)
{
  /* A frame in play is carried as its bits and re-rendered on restore, which
     needs the renderer and the bit source that made it: with either detached
     mid-frame the blob would be refused by its own synth. */
  if (state->wtype == DP_WFM_SYNTH_FRAMES
      && state->sym_read_idx < state->n_symbols
      && (!state->frames || !state->refill))
    return "the synth has a frame in play but no renderer or no bit source "
           "to re-render it from, so the frame cannot be carried";
  if (state->frames_state && state->frames_state->state_bytes
      && state->frames_state->state_bytes (state->frames_user) == 0)
    return state->frames_state->refusal
               ? state->frames_state->refusal (state->frames_user)
               : "the synth's frame renderer refuses to serialize";
  if (!state->refill)
    return NULL;
  const dp_wfm_synth_refill_state_t *ops = state->refill_state;
  if (!ops)
    return "the synth pulls its frames from a source with no state of its "
           "own, so the frame in play and the source's position cannot be "
           "carried";
  if (ops->state_bytes (state->refill_user) == 0)
    return ops->refusal ? ops->refusal (state->refill_user)
                        : "the synth's frame source refuses to serialize";
  return NULL;
}

int
dp_wfm_synth_data_ended (const dp_wfm_synth_state_t *state)
{
  return state->data_ended != 0;
}

int
dp_wfm_synth_set_dsss_chips (dp_wfm_synth_state_t *state, const uint8_t *chips,
                             size_t n_chips)
{
  if (state->wtype != DP_WFM_SYNTH_DSSS)
    return 0; /* no-op for every other type */
  if (!chips || n_chips == 0)
    return -1;
  uint8_t *copy = malloc (n_chips);
  if (!copy)
    return -1;
  memcpy (copy, chips, n_chips);
  free (state->bits);
  state->bits    = copy;
  state->n_bits  = n_chips;
  state->bit_idx = 0;
  state->bit_mod = 1; /* chips are always BPSK (0 → +1, 1 → −1) */
  /* A new burst is a new source, as a new bits pattern is. */
  (void)dp_wfm_synth_set_refill (state, NULL, NULL, NULL);
  return 0;
}

int
dp_wfm_synth_set_dsss_cont (dp_wfm_synth_state_t *state, const uint8_t *code,
                            size_t code_len, double chips_per_symbol,
                            int data_mode, const uint8_t *data, size_t n_data)
{
  if (state->wtype != DP_WFM_SYNTH_DSSS)
    return 0; /* no-op for every other type, same as set_dsss_chips */
  if (!code || code_len == 0 || !(chips_per_symbol >= 1.0)
      || data_mode < DP_WFM_DSSS_DATA_NONE || data_mode > DP_WFM_DSSS_DATA_PRBS
      || (data_mode == DP_WFM_DSSS_DATA_BITS && (!data || n_data == 0))
      || (data_mode == DP_WFM_DSSS_DATA_PRBS && !state->pn))
    return -1;

  /* Copy the spreading code (config; the per-sample kernel indexes it). */
  uint8_t *code_copy = malloc (code_len);
  if (!code_copy)
    return -1;
  for (size_t i = 0; i < code_len; i++)
    code_copy[i] = code[i] & 1u;

  /* The payload rides the shared bits[] field, so a data-aided receiver or a
     resume path reaches it the same way the burst payload does. */
  uint8_t *data_copy = NULL;
  if (data_mode == DP_WFM_DSSS_DATA_BITS)
    {
      data_copy = malloc (n_data);
      if (!data_copy)
        {
          free (code_copy);
          return -1;
        }
      for (size_t i = 0; i < n_data; i++)
        data_copy[i] = data[i] & 1u;
    }

  free (state->code);
  free (state->bits);
  state->code             = code_copy;
  state->n_code           = code_len;
  state->chips_per_symbol = chips_per_symbol;
  state->data_mode        = data_mode;
  state->bits             = data_copy; /* NULL unless DP_WFM_DSSS_DATA_BITS */
  state->n_bits           = (data_mode == DP_WFM_DSSS_DATA_BITS) ? n_data : 0;
  state->bit_mod          = 1; /* chips are always BPSK (0 -> +1, 1 -> -1) */
  state->bit_idx          = 0; /* the payload is read through the cursor */
  /* A new payload is a new source, as a new bits pattern is. */
  (void)dp_wfm_synth_set_refill (state, NULL, NULL, NULL);
  state->chip_n   = 0;
  state->sym_idx  = 0;
  state->cur_data = 0;
  return 0;
}

int
dp_wfm_synth_set_dsss_window (dp_wfm_synth_state_t *state,
                              size_t code_only_symbols, size_t frame_symbols)
{
  if (state->wtype != DP_WFM_SYNTH_DSSS)
    return 0; /* no-op for every other type, same as set_dsss_cont */
  if (frame_symbols && code_only_symbols > frame_symbols)
    return -1;
  state->code_only_symbols = code_only_symbols;
  state->frame_symbols     = frame_symbols;
  return 0;
}

int
dp_wfm_synth_set_symbols (dp_wfm_synth_state_t *state,
                          const float _Complex *symbols, size_t n)
{
  if (state->wtype != DP_WFM_SYNTH_SYMBOLS)
    return 0; /* no-op for every other type */
  if (!symbols || n == 0)
    return -1;
  float _Complex *copy = dp_mallocn (n, sizeof *copy);
  if (!copy)
    return -1;
  for (size_t i = 0; i < n; i++)
    copy[i] = symbols[i];
  free (state->symbols);
  state->symbols      = copy;
  state->n_symbols    = n;
  state->sym_read_idx = 0;
  return 0;
}

void
dp_wfm_synth_destroy (dp_wfm_synth_state_t *state)
{
  if (!state)
    return; /* destroy(NULL) is a no-op, as across the library (#2647) */
  if (state->fir)
    dp_fir_destroy (state->fir);
  if (state->shaper)
    dp_resamp_destroy (state->shaper);
  if (state->refill_free)
    state->refill_free (state->refill_user);
  if (state->frames_free)
    state->frames_free (state->frames_user);
  free (state->bits);
  free (state->symbols);
  free (state->carry);
  free (state->code);
  if (state->lo)
    dp_lo_destroy (state->lo);
  if (state->awgn)
    dp_awgn_destroy (state->awgn);
  if (state->pn)
    dp_pn_destroy (state->pn);
  free (state);
}

void
dp_wfm_synth_set_chirp_span (dp_wfm_synth_state_t *state, size_t span)
{
  /* The slope locks on the first valid pin (span still 0); later calls and
   * non-chirp synths are no-ops, so the composer can call this for every
   * source unconditionally. */
  if (state->wtype == DP_WFM_SYNTH_CHIRP && state->chirp_span == 0 && span > 0)
    {
      state->chirp_span = span;
      state->chirp_k    = (state->chirp_fend - state->chirp_f0) / (double)span;
    }
}

void
dp_wfm_synth_reset (dp_wfm_synth_state_t *state)
{
  state->sym_pos = 0;
  state->cur_re  = (state->wtype == DP_WFM_SYNTH_TONE
                    || state->wtype == DP_WFM_SYNTH_CHIRP)
                       ? 1.0f
                       : 0.0f;
  state->cur_im  = 0.0f;
  state->bit_idx = 0; /* rewind the bit pattern */
  /* A pattern with no refill is the whole of the data, so rewinding it
     un-ends it; a pulled source cannot rewind what it has consumed. */
  const int frames = state->wtype == DP_WFM_SYNTH_FRAMES;
  if (!state->refill && !frames)
    {
      state->data_ended = 0;
      state->refused    = 0;
    }
  /* A frames synth has no pattern: it replays the frame in play, which is
     what set_state calls one too, the cursor below n_symbols. A spent frame
     (the cursor at n_symbols), none drawn yet, a refusal or the end of the
     data leave nothing in play, so the cursor stays and nothing replays;
     frames_done, the data source and the end flags are not rewound (a source
     cannot rewind what it has consumed). */
  if (!frames || state->sym_read_idx < state->n_symbols)
    state->sym_read_idx = 0; /* rewind the complex-symbol stream */
  state->chirp_ph = 0.0;     /* rewind the sweep; span/slope stay locked */
  state->chirp_n  = 0;
  state->chip_n   = 0; /* rewind the continuous-DSSS chip/symbol clocks */
  state->sym_idx  = 0;
  state->cur_data = 0;
  if (state->fir)
    dp_fir_reset (state->fir); /* clear the RRC delay line */
  if (state->shaper)
    {
      dp_resamp_reset (
          state->shaper); /* clear the polyphase delay line/phase */
      state->primed = 0;  /* re-arm the sps-sample latency priming */
    }
  if (state->lo)
    dp_lo_reset (state->lo);
  if (state->awgn)
    dp_awgn_reset (state->awgn);
  if (state->pn)
    dp_pn_reset (state->pn);
}

void
dp_wfm_synth_reseed_noise (dp_wfm_synth_state_t *state, uint32_t seed)
{
  if (state && state->awgn)
    dp_awgn_reseed (state->awgn, (uint64_t)seed);
}

/* Serializable state — running waveform-position scalars + the optional
 * fir/shaper/lo/awgn/pn children (presence-flagged, so a payload-only or
 * noiseless synth round-trips); a set pattern's bits[] + sweep geometry are
 * config (restored by create). The polyphase shaper carries its own delay
 * line/phase, and `primed` records whether the sps-sample latency priming
 * has run, so a mid-stream hand-off resumes the shaped waveform
 * bit-for-bit. A REFILL rewrites bits[] with each frame it pulls, so there
 * the frame is state: v3 carries it, then the refill's own sub-blob
 * (doppler#1681), last so every fixed-size field precedes it. v5 carries the
 * DSSS window (dp_wfm_synth_set_dsss_window), a setter's value, so a synth
 * restored without the call resumes the framed stream (#2022).
 */
size_t
dp_wfm_synth_state_bytes (const dp_wfm_synth_state_t *s)
{
  /* A refill with no triplet, or one that refuses (a pipe): refused here,
     at the checkpoint, rather than a blob that resumes the wrong data. */
  if (dp_wfm_synth_state_refusal (s))
    return 0;
  size_t b = sizeof (dp_state_hdr_t) + sizeof (uint32_t) /* wtype        */
             + sizeof (uint32_t)                         /* sym_pos      */
             + 2 * sizeof (float)                        /* cur_re/im    */
             + sizeof (uint64_t)                         /* bit_idx      */
             + sizeof (uint32_t)                         /* modulation   */
             + sizeof (uint64_t)                         /* sym_read_idx */
             + sizeof (double)                           /* chirp_ph     */
             + sizeof (uint64_t)                         /* chirp_n      */
             + sizeof (uint64_t)                         /* chip_n       */
             + sizeof (uint64_t)                         /* sym_idx      */
             + sizeof (uint8_t)                          /* cur_data     */
             + sizeof (uint8_t)                          /* primed       */
             + sizeof (uint8_t)                          /* data_ended   */
             + 2 * sizeof (uint64_t)                     /* dsss window  */
             + sizeof (uint64_t)                         /* frames_done  */
             + sizeof (uint8_t)                          /* refused      */
             + 3 * sizeof (uint64_t) /* n_bits, n_out, n_overlap */
             + s->n_overlap * sizeof (float _Complex) /* carry        */
             + 7;                                     /* presence     */
  if (s->fir)
    b += dp_fir_state_bytes (s->fir);
  if (s->shaper)
    b += dp_resamp_state_bytes (s->shaper);
  if (s->lo)
    b += dp_lo_state_bytes (s->lo);
  if (s->awgn)
    b += dp_awgn_state_bytes (s->awgn);
  if (s->pn)
    b += dp_pn_state_bytes (s->pn);
  if (s->refill) /* the frame in play, then the source's position */
    b += s->n_bits + s->refill_state->state_bytes (s->refill_user);
  if (s->frames_state) /* the renderer's own state, last */
    b += s->frames_state->state_bytes (s->frames_user);
  return b;
}

void
dp_wfm_synth_get_state (const dp_wfm_synth_state_t *s, void *blob)
{
  if (dp_wfm_synth_state_refusal (s))
    return; /* refused: state_bytes said 0 */
  DP_GET_OPEN (DP_WFM_SYNTH_STATE_MAGIC, DP_WFM_SYNTH_STATE_VERSION,
               dp_wfm_synth_state_bytes (s));
  dp_w_u32 (&_w, (uint32_t)s->wtype);
  dp_w_u32 (&_w, (uint32_t)s->sym_pos);
  dp_w_f32 (&_w, &s->cur_re, 1);
  dp_w_f32 (&_w, &s->cur_im, 1);
  dp_w_u64 (&_w, s->bit_idx);
  dp_w_u64 (&_w, s->sym_read_idx);
  dp_w_f64 (&_w, s->chirp_ph);
  dp_w_u64 (&_w, s->chirp_n);
  dp_w_u64 (&_w, s->chip_n);
  dp_w_u64 (&_w, s->sym_idx);
  dp_w_bytes (&_w, &s->cur_data, 1);
  dp_w_bytes (&_w, &s->primed, 1);
  dp_w_bytes (&_w, &s->data_ended, 1);
  dp_w_u64 (&_w, (uint64_t)s->code_only_symbols);
  dp_w_u64 (&_w, (uint64_t)s->frame_symbols);
  dp_w_u64 (&_w, s->frames_done);
  dp_w_bytes (&_w, &s->refused, 1);
  /* a frames synth's frame geometry, written so a blob restores only into a
     synth with the same frame (the samples are not in it); 0 for the other
     types. With no bit source attached the frame in play's bits are not in
     the blob, so the bit count is a key of its own. */
  dp_w_u64 (&_w, s->wtype == DP_WFM_SYNTH_FRAMES ? (uint64_t)s->n_bits : 0u);
  dp_w_u64 (&_w,
            s->wtype == DP_WFM_SYNTH_FRAMES ? (uint64_t)s->n_symbols : 0u);
  /* the overlap: config that sizes the blob, so a key of its own */
  dp_w_u64 (&_w, (uint64_t)s->n_overlap);
  /* a bits synth's modulation: the noise level in the blob was placed for
     it, so a key of its own (#4326); 0 for the other types */
  dp_w_u32 (&_w, s->wtype == DP_WFM_SYNTH_BITS ? (uint32_t)s->bit_mod : 0u);
  /* the tail in the frame in play: running state, n_overlap samples */
  if (s->n_overlap)
    dp_w_f32 (&_w, (const float *)s->carry, 2 * s->n_overlap);
  uint8_t pres[7]
      = { s->fir != NULL,         s->shaper != NULL, s->lo != NULL,
          s->awgn != NULL,        s->pn != NULL,     s->refill != NULL,
          s->frames_state != NULL };
  dp_w_bytes (&_w, pres, 7);
  if (s->fir)
    DP_W_CHILD (&_w, dp_fir, s->fir);
  if (s->shaper)
    DP_W_CHILD (&_w, dp_resamp, s->shaper);
  if (s->lo)
    DP_W_CHILD (&_w, dp_lo, s->lo);
  if (s->awgn)
    DP_W_CHILD (&_w, dp_awgn, s->awgn);
  if (s->pn)
    DP_W_CHILD (&_w, dp_pn, s->pn);
  if (s->refill)
    {
      const dp_wfm_synth_refill_state_t *ops = s->refill_state;
      dp_w_bytes (&_w, s->bits, s->n_bits);
      void *sub = dp_w_reserve (&_w, ops->state_bytes (s->refill_user));
      if (sub)
        ops->get_state (s->refill_user, sub);
    }
  if (s->frames_state)
    {
      void *sub
          = dp_w_reserve (&_w, s->frames_state->state_bytes (s->frames_user));
      if (sub)
        s->frames_state->get_state (s->frames_user, sub);
    }
}

/* Whether @p sub is an envelope of the same kind, version and size as the live
   object's own (its get_state output is the reference): the check a child's
   set_state would make first, made before anything is written. */
static int
sub_envelope_ok (const void *sub, size_t bytes, const void *live)
{
  const dp_state_hdr_t *h = live;
  return sub && dp_state_validate (sub, bytes, h->magic, h->version) == DP_OK;
}

/* Walk one child's sub-blob in the read-ahead and check its envelope. */
#define ENV_CHILD(pfx, child)                                                 \
  do                                                                          \
    {                                                                         \
      const size_t _n  = pfx##_state_bytes (child);                           \
      const void  *_sb = dp_r_reserve (&a, _n);                               \
      void        *_lv = dp_xmallocn (_n, 1);                                 \
      pfx##_get_state (child, _lv);                                           \
      if (!sub_envelope_ok (_sb, _n, _lv))                                    \
        bad = 1;                                                              \
      free (_lv);                                                             \
    }                                                                         \
  while (0)

int
dp_wfm_synth_set_state (dp_wfm_synth_state_t *s, const void *blob)
{
  /* A refill that cannot carry its position cannot take one either. */
  if (dp_wfm_synth_state_refusal (s))
    return DP_ERR_INVALID;
  DP_SET_OPEN (DP_WFM_SYNTH_STATE_MAGIC, DP_WFM_SYNTH_STATE_VERSION,
               dp_wfm_synth_state_bytes (s));
  /* Every field the synth owns is decoded into a local and checked before
     the first write, so a refusal leaves those fields as they were (#2142):
     the kernel indexes the chip buffer by sym_pos and the symbols by
     sym_read_idx (read BEFORE it wraps), a window with its start past its
     end is what dp_wfm_synth_set_dsss_window refuses, and the child-presence
     bytes read only blob bytes and config. Children restore after this
     commit, so a child that refuses leaves these fields restored; that is
     #2104. A frames synth restores its children BEFORE the commit and its
     bit source after them (below), because the source's move cannot be
     undone and must follow the last thing that can refuse. */
  /* The type is a mutator's value (set_wtype), so it travels (#2095). It is
     checked with set_wtype's own predicate against the shaper this target
     holds (the child set is checked below, and must match). */
  const int wtype   = (int)dp_r_u32 (&_r);
  const int sym_pos = (int)dp_r_u32 (&_r);
  float     cur_re, cur_im;
  dp_r_f32 (&_r, &cur_re, 1);
  dp_r_f32 (&_r, &cur_im, 1);
  const size_t   bit_idx      = (size_t)dp_r_u64 (&_r);
  const size_t   sym_read_idx = (size_t)dp_r_u64 (&_r);
  const double   chirp_ph     = dp_r_f64 (&_r);
  const size_t   chirp_n      = (size_t)dp_r_u64 (&_r);
  const uint64_t chip_n       = dp_r_u64 (&_r);
  const uint64_t sym_idx      = dp_r_u64 (&_r);
  uint8_t        cur_data     = 0;
  dp_r_bytes (&_r, &cur_data, 1);
  uint8_t primed = 0;
  dp_r_bytes (&_r, &primed, 1);
  /* In the blob since v3: a refill's end is its source's, which the
     sub-blob below restores, so it is carried rather than re-derived. */
  uint8_t data_ended = 0;
  dp_r_bytes (&_r, &data_ended, 1);
  /* In the blob since v5, checked by its setter's own predicate: the
     window restores whether or not this synth was given one. */
  const uint64_t code_only = dp_r_u64 (&_r);
  const uint64_t frame     = dp_r_u64 (&_r);
  /* In the blob since v7: the frames rendered and the refusal flag. */
  const uint64_t frames_done = dp_r_u64 (&_r);
  uint8_t        refused     = 0;
  dp_r_bytes (&_r, &refused, 1);
  const uint64_t blob_n_bits = dp_r_u64 (&_r);
  const uint64_t blob_n_out  = dp_r_u64 (&_r);
  const uint64_t blob_n_ov   = dp_r_u64 (&_r);
  const uint32_t blob_mod    = dp_r_u32 (&_r);
  /* the tail in the frame in play, read ahead and committed with the frame */
  const void *blob_carry
      = s->n_overlap
            ? dp_r_reserve (&_r, s->n_overlap * sizeof (float _Complex))
            : NULL;
  uint8_t pres[7] = { 0 }; /* dp_r_bytes writes nothing on an errored reader */
  dp_r_bytes (&_r, pres, 7);
  /* A frames synth's cursor stops at n_symbols, so it ranges 0..n_symbols; the
     others wrap, so it is below n_symbols. A frame is in play exactly when the
     cursor is below n_symbols, and then at least one frame has been rendered.
   */
  const int fr = s->wtype == DP_WFM_SYNTH_FRAMES;
  if (!wfm_synth_runnable (s, wtype, s->shaper != NULL)
      || (fr ? sym_read_idx > s->n_symbols
             : sym_read_idx >= (s->n_symbols ? s->n_symbols : 1))
      || (fr && sym_read_idx < s->n_symbols && frames_done == 0)
      || (fr && data_ended && sym_read_idx < s->n_symbols)
      || blob_n_bits != (fr ? (uint64_t)s->n_bits : 0u)
      || blob_n_out != (fr ? (uint64_t)s->n_symbols : 0u)
      || blob_mod != (wtype == DP_WFM_SYNTH_BITS ? (uint32_t)s->bit_mod : 0u)
      || blob_n_ov != (uint64_t)s->n_overlap || (s->n_overlap && !blob_carry)
      || (!fr && (frames_done != 0 || refused != 0)) || refused > 1
      || (refused && !data_ended)
      || !dp_wfm_synth_sym_pos_ok (sym_pos, s->nsps)
      || (frame && code_only > frame))
    return DP_ERR_INVALID;
  /* the symbol clock, against the chips emitted (#2745) */
  uint64_t next_edge = s->next_edge;
  if (s->chips_per_symbol > 0.0
      && !dp_wfm_synth_clock_ok (chip_n, sym_idx, s->chips_per_symbol,
                                 &next_edge))
    return DP_ERR_INVALID;
  /* the blob's child set must match this instance's config (same wtype,
     and a frame source if and only if this synth pulls from one). */
  if ((pres[0] != 0) != (s->fir != NULL)
      || (pres[1] != 0) != (s->shaper != NULL)
      || (pres[2] != 0) != (s->lo != NULL)
      || (pres[3] != 0) != (s->awgn != NULL)
      || (pres[4] != 0) != (s->pn != NULL)
      || (pres[5] != 0) != (s->refill != NULL)
      || (pres[6] != 0) != (s->frames_state != NULL))
    return DP_ERR_INVALID;
  /* A frames synth re-renders the frame in play from the blob's bits and
     index, BEFORE anything is committed: the renderer's own state first (a
     configuration it refuses is refused here, and its set_state is its own
     commit), then the frame into a scratch buffer, then the bit source's
     position. The frame's bits and the sub-blobs are read ahead, past the
     children, whose sizes are this instance's. */
  const uint8_t  *fbits   = NULL;
  float _Complex *scratch = NULL;
  if (fr)
    {
      dp_reader_t a   = _r;
      int         bad = 0;
      /* A frames synth has the carrier and the noise and no shaper, pulse
         filter or PN register (those types are not this one's). */
      if (s->lo)
        ENV_CHILD (dp_lo, s->lo);
      if (s->awgn)
        ENV_CHILD (dp_awgn, s->awgn);
      const void *rsub = NULL, *csub = NULL;
      if (s->refill)
        {
          const size_t rn = s->refill_state->state_bytes (s->refill_user);
          fbits           = dp_r_reserve (&a, s->n_bits);
          rsub            = dp_r_reserve (&a, rn);
          void *lv        = dp_xmallocn (rn, 1);
          s->refill_state->get_state (s->refill_user, lv);
          if (!sub_envelope_ok (rsub, rn, lv))
            bad = 1;
          free (lv);
          /* the renderer is promised bits of 0 or 1 */
          for (size_t k = 0; fbits && k < s->n_bits; k++)
            if (fbits[k] > 1)
              bad = 1;
        }
      if (s->frames_state)
        {
          const size_t cn = s->frames_state->state_bytes (s->frames_user);
          csub            = dp_r_reserve (&a, cn);
          void *lv        = dp_xmallocn (cn, 1);
          /* The renderer carries no running state: its bytes are its
             configuration, compared whole with the live renderer's. Its
             set_state is never called, so no refusal can leave it changed. */
          s->frames_state->get_state (s->frames_user, lv);
          if (!csub || memcmp (csub, lv, cn) != 0)
            bad = 1;
          free (lv);
        }
      if (bad || a.err || (s->refill && (!fbits || !rsub))
          || (s->frames_state && !csub))
        return DP_ERR_INVALID;
      /* With an overlap a spent frame is re-rendered too: its tail is what
         the next frame adds, and only a render of it gives the tail. With
         the source or the renderer detached the data ends at the next
         draw and the tail is never played (zeroed at the detach), so
         there is nothing to re-render. */
      if (sym_read_idx < s->n_symbols
          || (s->n_overlap && frames_done && !data_ended && s->frames
              && s->refill))
        {
          /* The frame in play is re-rendered from the blob's bits, so both
             the renderer and the bit source's bits must exist HERE: a
             synth whose renderer was detached (attach_frames with NULL)
             matches every presence byte of a blob taken without a renderer
             triplet, and a hand-edited blob can put the cursor mid frame
             with no bits. */
          if (!s->frames || !fbits)
            return DP_ERR_INVALID;
          const size_t nr = s->n_symbols + s->n_overlap;
          scratch         = dp_mallocn (nr, sizeof *scratch);
          if (!scratch
              || s->frames (s->frames_user, frames_done - 1u, fbits, s->n_bits,
                            scratch, nr)
                     != 0)
            {
              free (scratch);
              return DP_ERR_INVALID;
            }
          /* the frame in play as it played: its own samples plus the tail
             the frame before left (the blob's) */
          if (s->n_overlap)
            {
              const unsigned char *cb = blob_carry;
              for (size_t k = 0; k < s->n_overlap; k++)
                {
                  float _Complex v;
                  memcpy (&v, cb + k * sizeof v, sizeof v);
                  scratch[k] += v;
                }
            }
        }
      /* The children restore next, and the bit source after them: a child's
         set_state checks more than its envelope (the AWGN refuses an all-zero
         generator or a bad amplitude), so it can still refuse here, and the
         source's position is the one thing a refusal cannot put back (it is
         outside the synth: a counter, a file, a user's data). So nothing
         irreversible moves before the last thing that can refuse. A child
         that refuses leaves the children before it restored (#2104) and the
         source, the frame and the synth's own fields as they were. A frames
         synth has only these two children (no shaper, filter or PN). */
      dp_reader_t c = _r;
      if (s->lo)
        {
          const void *cr = dp_r_reserve (&c, dp_lo_state_bytes (s->lo));
          if (!cr || dp_lo_set_state (s->lo, cr) != DP_OK)
            {
              free (scratch);
              return DP_ERR_INVALID;
            }
        }
      if (s->awgn)
        {
          const void *cr = dp_r_reserve (&c, dp_awgn_state_bytes (s->awgn));
          if (!cr || dp_awgn_set_state (s->awgn, cr) != DP_OK)
            {
              free (scratch);
              return DP_ERR_INVALID;
            }
        }
      if (s->refill
          && s->refill_state->set_state (s->refill_user, rsub) != DP_OK)
        {
          free (scratch);
          return DP_ERR_INVALID;
        }
      /* from here nothing can fail */
      if (fbits)
        memcpy (s->bits, fbits, s->n_bits);
      if (scratch)
        {
          memcpy (s->symbols, scratch,
                  (s->n_symbols + s->n_overlap) * sizeof *scratch);
          free (scratch);
        }
      else if (s->n_overlap)
        /* Nothing re-rendered: no frame has played (the blob is from before
           the first step), the data has ended, or the blob is from a
           boundary with the source or the renderer detached (both sides,
           since the presence bytes match). In each the tail is zero
           (dp_wfm_synth_frames_end, or the detach). What this synth's own last
           frame left is not the blob's, and the next frame would add it. */
        memset (s->symbols + s->n_symbols, 0,
                s->n_overlap * sizeof *s->symbols);
      if (s->n_overlap)
        memcpy (s->carry, blob_carry, s->n_overlap * sizeof *s->carry);
    }
  s->frames_done       = frames_done;
  s->refused           = refused;
  s->wtype             = wtype;
  s->sym_pos           = sym_pos;
  s->cur_re            = cur_re;
  s->cur_im            = cur_im;
  s->bit_idx           = bit_idx;
  s->sym_read_idx      = sym_read_idx;
  s->chirp_ph          = chirp_ph;
  s->chirp_n           = chirp_n;
  s->chip_n            = chip_n;
  s->sym_idx           = sym_idx;
  s->cur_data          = cur_data;
  s->primed            = primed;
  s->data_ended        = data_ended;
  s->code_only_symbols = (size_t)code_only;
  s->frame_symbols     = (size_t)frame;
  /* Derived, so not in the blob: the next symbol's edge, from the one
     symbol clock (chip 0 recomputes it in the kernel). */
  if (s->chips_per_symbol > 0.0 && s->chip_n)
    s->next_edge = next_edge;
  if (s->fir)
    DP_R_CHILD (&_r, dp_fir, s->fir);
  if (s->shaper)
    DP_R_CHILD (&_r, dp_resamp, s->shaper);
  if (s->lo && !fr) /* a frames synth restored its two above */
    DP_R_CHILD (&_r, dp_lo, s->lo);
  if (s->awgn && !fr)
    DP_R_CHILD (&_r, dp_awgn, s->awgn);
  if (s->pn)
    DP_R_CHILD (&_r, dp_pn, s->pn);
  if (s->refill && !fr)
    {
      const dp_wfm_synth_refill_state_t *ops   = s->refill_state;
      const uint8_t                     *frame = dp_r_reserve (&_r, s->n_bits);
      const void *sub = dp_r_reserve (&_r, ops->state_bytes (s->refill_user));
      /* The source first: it validates its own envelope (and a file its
         prefix), and the frame is kept only if it accepts. */
      if (!frame || !sub || ops->set_state (s->refill_user, sub) != DP_OK)
        return DP_ERR_INVALID;
      memcpy (s->bits, frame, s->n_bits);
    }
  return DP_OK;
}

/* The synth's noise add: the signal is already STORED (rounded) in `out`,
 * and the noise goes in through the one primitive a Plan uses to add the same
 * stream to its cached signal, so a composed sample and a planned sample are
 * the same instructions on every compiler (doppler#2789). */
static void
wfm_synth_add_noise (float _Complex *out, const float _Complex *noise,
                     size_t n)
{
  dp_wfm_add_scaled (out, noise, n, 1.0f);
}

void
dp_wfm_synth_steps (dp_wfm_synth_state_t *state, float _Complex *output,
                    size_t n)
{
  /* Fully batched, no per-sample library calls. Per chunk: the LO carrier
   * (NCO) and AWGN are generated a block at a time (their vectorized paths);
   * PN chips come from the block dp_pn_generate() (kind-hoisted, ~1 GSa/s),
   * never per-sample dp_pn_step(); the symbol map and the LO-mix / noise-add
   * are separate, data-parallel passes. The signal is STORED (rounded) before
   * the noise goes in, and the noise goes in through dp_wfm_add_scaled, the
   * one accumulate a Plan uses too, so a composed sample and a planned sample
   * are the same bits on every compiler (doppler#2789). dp_wfm_synth_step()
   * evaluates `sym*carrier + noise` as one expression, which an FMA target
   * (arm64) fuses under -ffast-math, so step() and steps() can differ by an
   * ULP for QPSK's irrational ±1/√2 leg. Callers that need the composer/CLI
   * to agree byte-for-byte must drive a single path; wfm_compose uses
   * dp_wfm_synth_steps() for exactly this reason.
   */
  enum
  {
    CH = 2048
  }; /* <= LO_MAX_OUT */
  float _Complex carrier[CH];     /* 16 KiB */
  float _Complex noise[CH];       /* 16 KiB */
  float _Complex shaper_syms[CH]; /* polyphase-shaper symbol scratch */
  uint8_t   chips[2 * CH];        /* up to 2 chips/sample (qpsk at sps 1) */
  const int has_lo   = state->lo != NULL;
  const int has_awgn = state->awgn != NULL;
  const int is_bits
      = state->wtype == DP_WFM_SYNTH_BITS || state->wtype == DP_WFM_SYNTH_DSSS;
  /* Continuous DSSS rides the is_bits machinery (same FIR/rect/carrier/noise
     path) but sources each chip from dp_wfm_synth_cont_dsss_chip() instead of
     the cyclic bits[] latch. chips_per_symbol > 0 is the discriminator. */
  const int is_cont    = state->chips_per_symbol > 0.0;
  const int is_symbols = state->wtype == DP_WFM_SYNTH_SYMBOLS;
  const int is_frames  = state->wtype == DP_WFM_SYNTH_FRAMES;
  const int is_chirp   = state->wtype == DP_WFM_SYNTH_CHIRP;
  const int modulated
      = state->wtype >= DP_WFM_SYNTH_PN && state->wtype <= DP_WFM_SYNTH_QPSK;
  const int   qpsk    = state->wtype == DP_WFM_SYNTH_QPSK;
  const int   nsps    = state->nsps;
  const float s       = 0.70710678118654752f; /* 1/sqrt(2) — QPSK leg */
  int         sym_pos = state->sym_pos;
  size_t      bit_idx = state->bit_idx; /* bits read position (type=bits) */
  size_t      sidx    = state->sym_read_idx; /* symbols read pos (=symbols) */
  float       cre = state->cur_re, cim = state->cur_im;

  for (size_t done = 0; done < n;)
    {
      size_t          m   = (n - done < (size_t)CH) ? (n - done) : (size_t)CH;
      float _Complex *out = output + done;
      if (has_lo)
        dp_lo_steps (state->lo, m, carrier, m);
      else if (is_chirp)
        /* Swept carrier, generated per sample with the same phase recurrence
         * as dp_wfm_synth_step() — identical doubles, identical cexpf, so the
         * per-sample and block paths stay byte-identical. */
        for (size_t i = 0; i < m; i++)
          {
            double nf
                = (state->chirp_span && state->chirp_n >= state->chirp_span)
                      ? (double)state->chirp_span
                      : (double)state->chirp_n;
            double w = state->chirp_f0 + state->chirp_k * nf;
            carrier[i]
                = cexpf ((float)(6.283185307179586 * state->chirp_ph) * I);
            state->chirp_ph += w;
            state->chirp_ph -= floor (state->chirp_ph);
            state->chirp_n++;
          }
      if (has_awgn)
        dp_awgn_generate (state->awgn, m, noise, m);

      if (state->shaper)
        {
          /* Polyphase RRC pulse shaping — the single kernel
           * dp_wfm_synth_step() also drives (one output at a time), so the
           * block and per-sample paths are bit-identical. Covers every shaped
           * type; the symbol source is dispatched inside
           * dp_wfm_synth_shape/next_symbol, which advance bit_idx/sym_read_idx
           * (and the pn/chip clocks) on `state` directly — re-sync the
           * block-local read cursors afterwards so the post-loop write-back
           * does not stomp them with stale values. */
          dp_wfm_synth_shape (state, out, m, shaper_syms);
          if (has_lo)
            dp_wfm_mix_carrier (out, carrier, m);
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
          bit_idx = state->bit_idx;
          sidx    = state->sym_read_idx;
          done += m;
          continue;
        }

      if (is_frames)
        {
          /* Finished frames, played as they are: dp_wfm_synth_frame_ahead()
           * draws the next frame when the cursor reaches the end of the one in
           * play and is the only place the cursor moves (the single step calls
           * it too); silence follows the data's end. The carrier and the noise
           * are applied after the frame. */
          for (size_t i = 0; i < m; i++)
            {
              float _Complex sym = dp_wfm_synth_frame_ahead (state)
                                       ? state->symbols[state->sym_read_idx++]
                                       : (0.0f + 0.0f * I);
              out[i]             = has_lo ? sym * carrier[i] : sym;
            }
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
          sidx = state->sym_read_idx; /* re-sync the block-local cursor */
          done += m;
          continue;
        }

      if (is_bits)
        {
          /* User bit pattern: per-sample symbol latch from bits[], sent once,
           * with the carrier mixed into a stored signal and the noise added
           * after it (dp_wfm_add_scaled). With an RRC FIR attached the
           * latched symbols become a symbol-rate impulse train shaped by the
           * matched filter — identical machinery to the PN/PSK RRC path. */
          const uint8_t *bits = state->bits;
          size_t         nb   = state->n_bits;
          if (state->fir)
            {
              for (size_t i = 0; i < m; i++)
                {
                  if (sym_pos == 0)
                    {
                      if (is_cont)
                        {
                          /* a payload's cursor moves in the chip kernel */
                          cre     = dp_wfm_synth_cont_dsss_chip (state);
                          bit_idx = state->bit_idx;
                          cim     = 0.0f;
                        }
                      else if (bits && nb)
                        {
                          float _Complex bs = dp_wfm_synth_bit_symbol (state);
                          bit_idx           = state->bit_idx;
                          cre               = crealf (bs);
                          cim               = cimagf (bs);
                        }
                    }
                  out[i]
                      = (sym_pos == 0) ? (cre + cim * I) : (0.0f + 0.0f * I);
                  if (++sym_pos >= nsps)
                    sym_pos = 0;
                }
              dp_fir_execute (state->fir, out, m, out);
              if (has_lo)
                dp_wfm_mix_carrier (out, carrier, m);
              if (has_awgn)
                wfm_synth_add_noise (out, noise, m);
            }
          else
            {
              for (size_t i = 0; i < m; i++)
                {
                  if (sym_pos == 0)
                    {
                      if (is_cont)
                        {
                          /* a payload's cursor moves in the chip kernel */
                          cre     = dp_wfm_synth_cont_dsss_chip (state);
                          bit_idx = state->bit_idx;
                          cim     = 0.0f;
                        }
                      else if (bits && nb)
                        {
                          float _Complex bs = dp_wfm_synth_bit_symbol (state);
                          bit_idx           = state->bit_idx;
                          cre               = crealf (bs);
                          cim               = cimagf (bs);
                        }
                    }
                  if (++sym_pos >= nsps)
                    sym_pos = 0;
                  float _Complex sym = cre + cim * I;
                  float _Complex v   = has_lo ? sym * carrier[i] : sym;
                  out[i]             = v;
                }
              if (has_awgn)
                wfm_synth_add_noise (out, noise, m);
            }
          done += m;
          continue;
        }

      if (is_symbols)
        {
          /* User complex-symbol stream: latch the constellation point directly
           * (no bit mapping), cycled, with the *same* rect/FIR + stored
           * signal, then noise (dp_wfm_add_scaled), as the bits path.
           */
          const float _Complex *syms = state->symbols;
          size_t                ns   = state->n_symbols;
          if (state->fir)
            {
              for (size_t i = 0; i < m; i++)
                {
                  if (sym_pos == 0 && syms && ns)
                    {
                      cre  = crealf (syms[sidx]);
                      cim  = cimagf (syms[sidx]);
                      sidx = (sidx + 1) % ns;
                    }
                  out[i]
                      = (sym_pos == 0) ? (cre + cim * I) : (0.0f + 0.0f * I);
                  if (++sym_pos >= nsps)
                    sym_pos = 0;
                }
              dp_fir_execute (state->fir, out, m, out);
              if (has_lo)
                dp_wfm_mix_carrier (out, carrier, m);
              if (has_awgn)
                wfm_synth_add_noise (out, noise, m);
            }
          else
            {
              for (size_t i = 0; i < m; i++)
                {
                  if (sym_pos == 0 && syms && ns)
                    {
                      cre  = crealf (syms[sidx]);
                      cim  = cimagf (syms[sidx]);
                      sidx = (sidx + 1) % ns;
                    }
                  if (++sym_pos >= nsps)
                    sym_pos = 0;
                  float _Complex sym = cre + cim * I;
                  float _Complex v   = has_lo ? sym * carrier[i] : sym;
                  out[i]             = v;
                }
              if (has_awgn)
                wfm_synth_add_noise (out, noise, m);
            }
          done += m;
          continue;
        }

      if (!modulated)
        {
          /* Constant symbol → a data-parallel mix pass, then the noise pass. A
           * chirp reuses this path with sym=1 and the swept carrier above, so
           * it rounds exactly as the tone path does. */
          const int use_carrier = has_lo || is_chirp;
          float _Complex sym    = cre + cim * I;
          if (use_carrier)
            for (size_t i = 0; i < m; i++)
              out[i] = sym * carrier[i];
          else
            for (size_t i = 0; i < m; i++)
              out[i] = sym;
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
          done += m;
          continue;
        }

      /* Modulated: pre-generate exactly the chips this block consumes, in
       * order — one (pn/bpsk) or two (qpsk) per symbol boundary. */
      const int bps   = qpsk ? 2 : 1;
      size_t    first = (sym_pos == 0) ? 0 : (size_t)(nsps - sym_pos);
      size_t    nb    = (first < m) ? 1 + (m - 1 - first) / (size_t)nsps : 0;
      if (nb)
        dp_pn_generate (state->pn, nb * (size_t)bps, chips, nb * (size_t)bps);

      if (state->fir)
        {
          /* RRC: build the symbol-rate impulse train into out, FIR it in place
           * (dp_fir_execute copies its input first, so in==out is safe, and it
           * carries the delay line across chunks → chunk-invariant), then mix
           * the carrier in (stored) and add the noise after it.
           */
          size_t ci = 0;
          for (size_t i = 0; i < m; i++)
            {
              if (sym_pos == 0)
                {
                  if (qpsk)
                    {
                      uint8_t b0 = chips[ci++], b1 = chips[ci++];
                      cre = b0 ? -s : s;
                      cim = b1 ? -s : s;
                    }
                  else
                    {
                      cre = chips[ci++] ? -1.0f : 1.0f;
                      cim = 0.0f;
                    }
                  out[i] = cre + cim * I; /* impulse at the symbol boundary */
                }
              else
                out[i] = 0.0f + 0.0f * I;
              if (++sym_pos >= nsps)
                sym_pos = 0;
            }
          dp_fir_execute (state->fir, out, m, out);
          if (has_lo)
            dp_wfm_mix_carrier (out, carrier, m);
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
          done += m;
          continue;
        }

      if (nsps == 1)
        {
          /* Every sample is a fresh chip — branch-free, vectorizable map. */
          if (qpsk)
            for (size_t i = 0; i < m; i++)
              out[i]
                  = (chips[2 * i] ? -s : s) + (chips[2 * i + 1] ? -s : s) * I;
          else
            for (size_t i = 0; i < m; i++)
              out[i] = chips[i] ? -1.0f : 1.0f;
          cre = crealf (out[m - 1]); /* carry last symbol (pre LO/noise) */
          cim = cimagf (out[m - 1]);
          /* sym_pos remains 0 when nsps == 1 */
          if (has_lo)
            dp_wfm_mix_carrier (out, carrier, m);
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
        }
      else
        {
          /* sps-hold: sequential symbol timing with the LO mixed in the same
           * pass; the noise is added after, as a separate pass. */
          size_t ci = 0;
          for (size_t i = 0; i < m; i++)
            {
              if (sym_pos == 0)
                {
                  if (qpsk)
                    {
                      uint8_t b0 = chips[ci++], b1 = chips[ci++];
                      cre = b0 ? -s : s;
                      cim = b1 ? -s : s;
                    }
                  else
                    {
                      cre = chips[ci++] ? -1.0f : 1.0f;
                      cim = 0.0f;
                    }
                }
              if (++sym_pos >= nsps)
                sym_pos = 0;
              float _Complex sym = cre + cim * I;
              float _Complex v   = has_lo ? sym * carrier[i] : sym;
              out[i]             = v;
            }
          if (has_awgn)
            wfm_synth_add_noise (out, noise, m);
        }
      done += m;
    }
  state->sym_pos      = sym_pos;
  state->cur_re       = cre;
  state->cur_im       = cim;
  state->bit_idx      = bit_idx;
  state->sym_read_idx = sidx;
}

void
dp_wfm_synth_sweep_ends (double fs, double f_mid, double rate, size_t n,
                         double center, double *f0, double *f_end)
{
  /* The synth's chirp phase at sample i is f0*i + k*i*(i-1)/2 (each
   * increment lands AFTER its sample), so matching f(u) = f_mid + rate*u
   * about `center` puts the start at f_mid - k*(center - 1/2), with k the
   * slope in Hz per sample. This is the ONE copy of that arithmetic: the C
   * test helper and doppler.wfm.rotate both take it from here. */
  const double k = rate / fs;
  *f0            = f_mid - k * (center - 0.5);
  *f_end         = *f0 + k * (double)n;
}

void
dp_wfm_synth_prod (dp_wfm_synth_state_t *state, const float _Complex *in,
                   size_t n, float _Complex *out)
{
  /* The operator, not a second generator: the synth's own block kernel
   * fills a small scratch and the product is one multiply per sample. The
   * synth therefore advances exactly as dp_wfm_synth_steps(state, ., n)
   * would: a split call sequence leaves the same synth state as one call
   * (steps is chunk invariant). The PRODUCT agrees across such sequences to
   * rounding, not to the bit -- the product here is a plain loop over a
   * vector body and a scalar tail, which a compiler with FCMLA (clang on
   * ARMv8.3+) rounds differently, unlike the carrier mix in steps, which goes
   * through dp_cmul_cf32 (arith_core.h) -- so callers compare it with a few
   * ulp of |in| * |y|. Reading in[i] only after scratch[i] exists, and
   * writing out[i] last, is what makes out == in safe. */
  enum
  {
    PCH = 256
  };
  float _Complex scratch[PCH];
  for (size_t done = 0; done < n;)
    {
      size_t m = (n - done < (size_t)PCH) ? (n - done) : (size_t)PCH;
      dp_wfm_synth_steps (state, scratch, m);
      for (size_t i = 0; i < m; i++)
        out[done + i] = in[done + i] * scratch[i];
      done += m;
    }
}

void
dp_wfm_synth_noise_steps (dp_wfm_synth_state_t *state, float _Complex *output,
                          size_t n)
{
  if (!state || !output || n == 0)
    return;
  if (!state->awgn)
    {
      /* Clean synth: no AWGN child exists, so the noise term is exactly
       * zero and there is no RNG stream to advance. */
      memset (output, 0, n * sizeof *output);
      return;
    }
  /* Chunk exactly like dp_wfm_synth_steps() (CH-sized dp_awgn_generate calls)
   * so a gap rendered here consumes the identical AWGN sub-sequences the
   * on-time path would — the vectorized awgn path is not block-boundary
   * invariant, so matching the call pattern is what keeps a composed
   * stream reproducible across faces. */
  enum
  {
    CH = 2048
  };
  for (size_t done = 0; done < n;)
    {
      size_t m = (n - done < (size_t)CH) ? (n - done) : (size_t)CH;
      dp_awgn_generate (state->awgn, m, output + done, m);
      done += m;
    }
}

int
dp_wfm_synth_get_wtype (const dp_wfm_synth_state_t *state)
{
  return state->wtype;
}

int
dp_wfm_synth_set_wtype (dp_wfm_synth_state_t *state, int val)
{
  /* A type no step path knows, or one whose generator create() did not
     build: the PN/BPSK/QPSK steps read state->pn, which exists only on an
     engine created as one of those (or as dsss), so switching a tone engine
     to PN dereferenced NULL on the next step (#2095). Refused, with the
     state unchanged. */
  if (!wfm_synth_runnable (state, val, state->shaper != NULL))
    return DP_ERR_INVALID;
  state->wtype = val;
  return DP_OK;
}

int
dp_wfm_synth_get_nsps (const dp_wfm_synth_state_t *state)
{
  return state->nsps;
}

int
dp_wfm_synth_set_nsps (dp_wfm_synth_state_t *state, int val)
{
  /* Refused when the current sym_pos would sit outside the new hold: the
     caller sets sym_pos to 0 first, then the hold, as the header says. */
  if (!dp_wfm_synth_sym_pos_ok (state->sym_pos, val))
    return DP_ERR_INVALID;
  state->nsps = val;
  return DP_OK;
}

int
dp_wfm_synth_get_sym_pos (const dp_wfm_synth_state_t *state)
{
  return state->sym_pos;
}

int
dp_wfm_synth_set_sym_pos (dp_wfm_synth_state_t *state, int val)
{
  if (!dp_wfm_synth_sym_pos_ok (val, state->nsps))
    return DP_ERR_INVALID;
  state->sym_pos = val;
  return DP_OK;
}

float
dp_wfm_synth_get_cur_re (const dp_wfm_synth_state_t *state)
{
  return state->cur_re;
}

void
dp_wfm_synth_set_cur_re (dp_wfm_synth_state_t *state, float val)
{
  state->cur_re = val;
}

float
dp_wfm_synth_get_cur_im (const dp_wfm_synth_state_t *state)
{
  return state->cur_im;
}

void
dp_wfm_synth_set_cur_im (dp_wfm_synth_state_t *state, float val)
{
  state->cur_im = val;
}
