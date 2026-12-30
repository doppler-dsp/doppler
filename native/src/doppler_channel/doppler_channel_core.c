#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_one_body_private.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Samples dilated per pass of the execute loops: the length of the control
   scratch. The resampler's accumulator carries across passes, so it bounds
   memory and shapes nothing. */
#define CTRL_CHUNK 65536u

/* The output/input resampling ratio at receive time t. Config-derived, so it
   is recomputed rather than cached: create() owns the configuration and
   set_state() restores only running state, per the state-serialization rule.
 */
static inline double
doppler_channel_ratio (const dp_doppler_channel_state_t *s, double t)
{
  return 1.0 / dp_doppler_channel_scale (s, t);
}

dp_doppler_channel_state_t *
dp_doppler_channel_create (double fs, double carrier_hz, double doppler_ppm,
                           double doppler_rate_ppm_s)
{
  if (!(fs > 0.0))
    return NULL;
  dp_doppler_channel_state_t *obj = dp_xcalloc (1, sizeof (*obj));
  obj->fs                         = fs;
  obj->carrier_hz                 = carrier_hz;
  obj->doppler_ppm                = doppler_ppm;
  obj->doppler_rate_ppm_s         = doppler_rate_ppm_s;

  /* A scale of zero or less would mean time stopping or running backwards --
   * a reachable invalid configuration (a doppler_ppm at or past -1e6). */
  if (dp_doppler_channel_scale (obj, 0.0) <= 0.0)
    {
      free (obj);
      return NULL;
    }

  /* dp_resamp_create() refuses a ratio it cannot run (doppler#2640): a NaN
     or infinite doppler_ppm passes the scale test above (NaN compares false,
     +inf is > 0) and reaches it as a NaN or zero ratio. That is a refused
     configuration, not an allocation failure, so it fails the create the way
     the scale test does instead of aborting the process in dp_xnn(). */
  obj->rs = dp_resamp_create (doppler_channel_ratio (obj, 0.0));
  if (!obj->rs)
    {
      free (obj);
      return NULL;
    }
  obj->ctrl     = dp_xmallocn (CTRL_CHUNK, sizeof (*obj->ctrl));
  obj->ctrl_cap = CTRL_CHUNK;
  return obj;
}

void
dp_doppler_channel_destroy (dp_doppler_channel_state_t *state)
{
  if (!state)
    return;
  dp_resamp_destroy (state->rs);
  free (state->ctrl);
  free (state->pos);
  free (state);
}

void
dp_doppler_channel_reset (dp_doppler_channel_state_t *state)
{
  dp_resamp_reset (state->rs);
  state->n_in  = 0;
  state->n_out = 0;
  /* The profile's last d is running state, so it resets with the clocks;
     leaving it would report a fresh stream at the previous one's offset. */
  state->prof_d   = 0.0;
  state->profiled = 0u;
  state->consumed = 0;
}

size_t
dp_doppler_channel_execute_max_out (dp_doppler_channel_state_t *state,
                                    size_t                      x_len)
{
  if (x_len == 0u)
    return 0u;
  /* Output count is input/(1+d), so it is largest where d is smallest. d is a
     straight line in t: its smallest value over the call is at one end. */
  double t0 = (double)state->n_in / state->fs;
  double t1 = (double)(state->n_in + x_len) / state->fs;
  double a  = dp_doppler_channel_scale (state, t0);
  double b  = dp_doppler_channel_scale (state, t1);
  double lo = (a < b) ? a : b;
  /* The resampler truncates its step to 2^-32 of an input interval, so an
     output may take that much less input than the scale says. */
  lo -= 0x1p-32;
  if (!(lo >= 1e-6))
    lo = 1e-6; /* absurd configuration: bound the allocation anyway */
  /* The ticks that load x_len inputs are at most ceil (x_len / lo). One more,
     because the resampler stops taking input the moment `out` is full, and
     the last input may owe no output (doppler#2643). */
  size_t n = SIZE_MAX; /* where the count does not fit one */
  (void)dp_size_from_double (floor ((double)x_len / lo) + 2.0, &n);
  return n;
}

size_t
dp_doppler_channel_execute (dp_doppler_channel_state_t *state,
                            const float _Complex *x, size_t x_len,
                            float _Complex *out, size_t max_out)
{
  size_t n_out = 0;
  /* Chip away at the input in ctrl-buffer-sized pieces. dp_resamp_execute_ctrl
     is input-driven and its accumulator carries across calls, so chunking here
     is invisible in the output. */
  size_t off = 0;
  for (; off < x_len && n_out < max_out;)
    {
      size_t m = x_len - off;
      if (m > state->ctrl_cap)
        m = state->ctrl_cap;

      /* Per-sample rate deviation about the base ratio the resampler was
         built with. The deviation is what tracks the ramp exactly; with
         doppler_rate_ppm_s == 0 every entry is 0 and this is a plain
         fixed-ratio resample.

         t here is the receive time of an INPUT sample, taken as n_in/fs. The
         exact input->receive mapping differs by the dilation itself (~1e-5
         relative), and it enters only as the argument of the ramp, so the
         induced error in d is ~1e-5 * d_dot * t — far below the ppm the
         parameter is quoted in. */
      double base = doppler_channel_ratio (state, 0.0);
      for (size_t i = 0; i < m; i++)
        {
          double t       = (double)(state->n_in + i) / state->fs;
          state->ctrl[i] = doppler_channel_ratio (state, t) - base;
        }

      size_t got = dp_resamp_execute_ctrl (state->rs, x + off, state->ctrl, m,
                                           out + n_out, max_out - n_out);
      /* The resampler stops offering input once out is full, so the clock
         advances by what it took, not by m (doppler#2643). */
      size_t took = dp_resamp_consumed (state->rs);
      state->n_in += took;
      n_out += got;
      off += took;
      if (took < m)
        break;
    }
  state->consumed = off;
  /* The closed form drove this call, so it is what offset_hz describes
     again: a profile's last d would otherwise outlive the stream it was the
     Doppler of. A call that took nothing -- an empty one, or a max_out of 0
     -- applied nothing and leaves it alone, the execute_profile rule. */
  if (off)
    state->profiled = 0u;

  /* Carrier, on the OUTPUT clock. Skipping the loop when there is nothing to
     apply keeps a pure time-dilation configuration (carrier_hz = 0, used to
     isolate a code loop under test) free of a per-sample complex multiply. */
  if (state->carrier_hz != 0.0
      && (state->doppler_ppm != 0.0 || state->doppler_rate_ppm_s != 0.0))
    {
      DP_SCALAR_LOOP
      for (size_t k = 0; k < n_out; k++)
        {
          double t  = (double)(state->n_out + k) / state->fs;
          double ph = dp_doppler_channel_phase (state, t);
          /* Reduce to one turn before the float cast: the phase is absolute
             (~5e7 cycles over a long capture) and cexpf would lose the
             fraction that actually matters. */
          ph -= floor (ph);
          out[k] *= cexpf ((float)(2.0 * M_PI * ph) * I);
        }
    }
  state->n_out += n_out;
  return n_out;
}

size_t
dp_doppler_channel_execute_profile_max_out (dp_doppler_channel_state_t *state,
                                            size_t                      n)
{
  (void)state; /* jm's signature: the binding sizes before it sees ppm[] */
  /* The profile is unseen, so scale the known length by a floor on the scale
     (PROFILE_MIN_SCALE: a 2x expansion, which profile_ok enforces) plus the
     resampler's carried-accumulator slack, the same slack
     dp_doppler_channel_execute_max_out() allows. */
  return 2u * n + 2u;
}

/* The smallest scale a profile sample may ask for. A scale of zero or less
   means time has stopped or reversed -- create() already refuses the scalar
   equivalent, and the array form must not be the way in -- but the floor is
   higher than that, because dp_doppler_channel_execute_profile_max_out()
   sizes the output for an expansion of at most 2x. A scale below 1/2 would
   ask for more samples than the buffer holds, and the kernel would stop
   short: silently, with the input clock already advanced past the chunk. So
   the validation and the sizing are one number, and a sample that would
   overflow the sizing is refused rather than truncated. 1/2 is a -5e5 ppm
   Doppler, which no real pass approaches. */
#define PROFILE_MIN_SCALE 0.5

/* A profile is valid only if EVERY sample is finite and keeps the scale at or
   above PROFILE_MIN_SCALE. Non-finite is refused explicitly: NaN fails the
   comparison by accident, but +inf passes any "> 0" test and used to yield a
   single output with no error. */
static int
profile_ok (const double *ppm, size_t n)
{
  for (size_t i = 0; i < n; i++)
    if (!(isfinite (ppm[i]) && 1.0 + ppm[i] * 1e-6 >= PROFILE_MIN_SCALE))
      return 0;
  return 1;
}

int64_t
dp_doppler_channel_execute_profile (dp_doppler_channel_state_t *state,
                                    const float _Complex *x, size_t x_len,
                                    const double *ppm, size_t ppm_len,
                                    float _Complex *out, size_t max_out)
{
  /* A refusal is a negative code, never 0: an empty result is a valid answer
     here, so the return value alone must tell the two apart (doppler#1869). */
  if (!state || !x || !ppm || !out)
    return DP_ERR_INVALID;
  state->consumed = 0;
  /* The length contract, enforced rather than documented: one Doppler value
     per waveform sample. */
  if (ppm_len != x_len)
    return DP_ERR_INVALID;
  /* Validated over the WHOLE profile first: a check folded into the chunk
     loop would emit a valid prefix and then stop, which reads as a short
     read rather than a rejected argument. */
  if (!profile_ok (ppm, x_len))
    return DP_ERR_INVALID;

  /* Positions come back parallel to the outputs, so the scratch is as long
     as the output buffer can be asked to fill. Grown on demand and never
     serialized: it is a work area, not state. */
  if (state->pos_cap < max_out)
    {
      /* A capacity whose positions cannot be sized is no buffer the caller
         can hold either: refused, before any output, rather than wrapped. */
      size_t bytes;
      if (!dp_size_mul (max_out, sizeof (double), &bytes))
        return DP_ERR_INVALID;
      state->pos     = dp_xrealloc (state->pos, bytes);
      state->pos_cap = max_out;
    }

  size_t n_out = 0;
  double base  = doppler_channel_ratio (state, 0.0);
  int    turn  = (state->carrier_hz != 0.0);

  size_t off = 0;
  for (; off < x_len && n_out < max_out;)
    {
      size_t m = x_len - off;
      if (m > state->ctrl_cap)
        m = state->ctrl_cap;

      /* The profile IS the deviation. The resampler's rate is `base + ctrl`,
         so subtracting the same `base` it was built with makes ppm[]
         absolute and cancels the create-time scalar exactly. */
      for (size_t i = 0; i < m; i++)
        state->ctrl[i] = 1.0 / (1.0 + ppm[off + i] * 1e-6) - base;

      size_t got = dp_resamp_execute_ctrl_pos (state->rs, x + off, state->ctrl,
                                               m, out + n_out, state->pos,
                                               max_out - n_out);

      /* Carrier, from where the resampler says each output sits. The excess
         delay at absolute output k is (p_k - k + 1) samples, p_k being its
         position on the input timeline: n_in inputs came before this chunk,
         so p_k = n_in + pos[j], and k = n_out + j. The integer part is
         formed in int64 -- exact -- and only the sub-sample fraction is a
         double, so a long capture loses nothing to cancellation.

         The +1 is the pipeline convention (the first tick of a fresh stream
         is emitted before any input is loaded, at -1); without it a profile
         of zeros would still carry a constant fc/fs-cycle phase. */
      if (turn)
        DP_SCALAR_LOOP
      for (size_t j = 0; j < got; j++)
        {
          double  rel            = state->pos[j];
          double  fl             = floor (rel);
          int64_t whole          = (int64_t)state->n_in
                                   - (int64_t)(state->n_out + n_out + j) + 1
                                   + (int64_t)fl;
          double  excess_samples = (double)whole + (rel - fl);
          /* Cycles, reduced to one turn before the float cast: cexpf would
             lose the fraction that actually matters on a ~5e7-cycle
             absolute phase. */
          double ph = state->carrier_hz * excess_samples / state->fs;
          ph -= floor (ph);
          if (ph != 0.0) /* an all-zero profile pays no multiply */
            out[n_out + j] *= cexpf ((float)(2.0 * M_PI * ph) * I);
        }

      /* The resampler stops offering input once out is full, so the clock
         advances by what it took, not by m (doppler#2643). */
      size_t took = dp_resamp_consumed (state->rs);
      state->n_in += took;
      n_out += got;
      off += took;
      if (took < m)
        break;
    }

  /* The last instantaneous d is the last CONSUMED sample's: ppm past an
     early stop described input this call did not take. A call that took
     nothing -- an empty one included -- changes nothing, so offset_hz keeps
     reporting whatever drove the stream before it (doppler#2643). */
  if (off)
    {
      state->prof_d   = ppm[off - 1] * 1e-6;
      state->profiled = 1u;
    }
  state->consumed = off;
  state->n_out += n_out;
  return (int64_t)n_out;
}

size_t
dp_doppler_channel_consumed (const dp_doppler_channel_state_t *state)
{
  return state->consumed;
}

double
dp_doppler_channel_get_elapsed_s (const dp_doppler_channel_state_t *state)
{
  return (double)state->n_out / state->fs;
}

double
dp_doppler_channel_get_offset_hz (const dp_doppler_channel_state_t *state)
{
  /* A stream a profile has driven is no longer described by the create-time
     ramp, so reporting the closed form would name a frequency the capture
     does not have. */
  if (state->profiled)
    return state->carrier_hz * state->prof_d;
  double t = dp_doppler_channel_get_elapsed_s (state);
  return state->carrier_hz
         * (state->doppler_ppm + state->doppler_rate_ppm_s * t) * 1e-6;
}

double
dp_doppler_channel_get_delay_samples (const dp_doppler_channel_state_t *state)
{
  return dp_resamp_get_delay (state->rs);
}

/* ---- state serialization ------------------------------------------------ */

/* Running state only: the two sample clocks, the profile's last d, plus the
   resampler's own blob (delay line + fractional accumulator). Configuration
   is restored by create(), so none of fs/carrier_hz/doppler_* is packed here.

   The profile carrier needs nothing of its own: it is read off the
   resampler's position, which is the resampler blob plus the two clocks.
   `prof_d` is only what offset_hz reports, and it is here because a resumed
   stream that forgot a profile had driven it would report the closed form
   again. Adding it is why the layout version is 2. */

size_t
dp_doppler_channel_state_bytes (const dp_doppler_channel_state_t *state)
{
  return sizeof (dp_state_hdr_t) + 3u * sizeof (uint64_t) + sizeof (double)
         + dp_resamp_state_bytes (state->rs);
}

void
dp_doppler_channel_get_state (const dp_doppler_channel_state_t *state,
                              void                             *blob)
{
  size_t      total = dp_doppler_channel_state_bytes (state);
  dp_writer_t w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, DP_DOPPLER_CHANNEL_STATE_MAGIC,
            DP_DOPPLER_CHANNEL_STATE_VERSION, total);
  dp_w_u64 (&w, state->n_in);
  dp_w_u64 (&w, state->n_out);
  dp_w_f64 (&w, state->prof_d);
  dp_w_u64 (&w, state->profiled);
  void *child = dp_w_reserve (&w, dp_resamp_state_bytes (state->rs));
  if (child)
    dp_resamp_get_state (state->rs, child);
}

int
dp_doppler_channel_set_state (dp_doppler_channel_state_t *state,
                              const void                 *blob)
{
  size_t total = dp_doppler_channel_state_bytes (state);
  int    rc = dp_state_validate (blob, total, DP_DOPPLER_CHANNEL_STATE_MAGIC,
                                 DP_DOPPLER_CHANNEL_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  /* DECODE the channel's own fields, restore the CHILD, then COMMIT: the
     fields are written only once the resampler has accepted its sub-blob,
     so a refusal changes nothing (doppler#2104). They used to be written
     first, and a refused child left them holding the blob's values. */
  dp_reader_t r = dp_reader_init (blob, total);
  (void)dp_r_reserve (&r, sizeof (dp_state_hdr_t)); /* skip the envelope */
  const uint64_t n_in     = dp_r_u64 (&r);
  const uint64_t n_out    = dp_r_u64 (&r);
  const double   prof_d   = dp_r_f64 (&r);
  const uint8_t  profiled = (uint8_t)(dp_r_u64 (&r) != 0u);
  /* The child blob is self-validating -- a wrong resampler payload is
     rejected by dp_resamp_set_state's own checks, not silently
     reinterpreted -- and they all run before it writes. DP_R_CHILD, so this
     site joins doppler#2104's sweep to the transacted form. */
  DP_R_CHILD (&r, dp_resamp, state->rs);
  state->n_in     = n_in;
  state->n_out    = n_out;
  state->prof_d   = prof_d;
  state->profiled = profiled;
  return DP_OK;
}
