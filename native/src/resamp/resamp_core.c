#include "doppler/resamp/resamp_core.h"
#include "doppler/dp_once.h"
#include "doppler/nco/nco_core.h"
#include "doppler/resamp/resamp_private.h"
#include "doppler/resample/resample_core.h"
#include <math.h>
#include <string.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#elif defined(__SSSE3__)
#include <immintrin.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Kaiser bank builder                                                 */
/* ------------------------------------------------------------------ */

static double
resamp_bessel_i0 (double x)
{
  double sum = 1.0, term = 1.0;
  for (int k = 1; k < 30; k++)
    {
      term *= (x / (2.0 * k)) * (x / (2.0 * k));
      sum += term;
      if (term < 1e-20 * sum)
        break;
    }
  return sum;
}

static unsigned
resamp_log2_u (size_t v)
{
  /* A size_t shift: an unsigned-int one never reaches a count above 2^31,
     so it shifted past its width and looped forever. v is a power of two
     (create_custom refuses any other), so r stops at most at w - 1. */
  unsigned r = 0;
  while (((size_t)1 << r) < v)
    r++;
  return r;
}

/* The built-in bank: 4096 phases, 60 dB, passband 0.4, stopband 0.6. The
   rate is not an input to it, so every default resampler reads this one
   table (doppler#3775). RESAMP_DEF_TAPS is what dp_kaiser_num_taps_eval()
   returns for these numbers, spelled out because it sizes a static array;
   test_resamp_core §21 holds the two together. */
#define RESAMP_DEF_PHASES 4096u
#define RESAMP_DEF_TAPS 19u
#define RESAMP_DEF_LEN (RESAMP_DEF_PHASES * RESAMP_DEF_TAPS)
#define RESAMP_DEF_ATTEN 60.0
#define RESAMP_DEF_PB 0.4
#define RESAMP_DEF_SB 0.6

/* The bank dp_resamp_execute() reads has this many zeros after its last arm:
   decim_run_19() reads an arm of 19 taps as five vectors of four, one float
   past its end. The second bank (dbank) has none, and is not read that way. */
#define RESAMP_BANK_SPARE 1u

static float     def_bank[RESAMP_DEF_LEN + RESAMP_BANK_SPARE];
static dp_once_t def_bank_once = DP_ONCE_INIT;

/* Fill def_bank, [phase][tap], from its Kaiser prototype. Each prototype
   value goes straight to its place: the build allocates nothing, so it
   cannot fail, and dp_once() has no second try to offer one that did. */
static void
def_bank_build (void)
{
  const double beta  = dp_kaiser_beta_eval (RESAMP_DEF_ATTEN);
  const double pb_ph = RESAMP_DEF_PB / (double)RESAMP_DEF_PHASES;
  const double sb_ph = RESAMP_DEF_SB / (double)RESAMP_DEF_PHASES;
  const double wc    = 2.0 * M_PI * (pb_ph + (sb_ph - pb_ph) * 0.5);

  /* The prototype is odd, one longer than the bank, so it has a middle
     tap; its last value has no place in the bank. */
  const size_t proto   = RESAMP_DEF_LEN + 1u;
  const int    halflen = (int)(proto / 2);
  const double b0      = resamp_bessel_i0 (beta);

  for (size_t i = 0; i < RESAMP_DEF_LEN; i++)
    {
      double m   = (double)i - halflen;
      double mid = (double)(proto - 1) * 0.5;
      double u   = 2.0 * ((double)i - mid) / (double)(proto - 1);
      double w   = resamp_bessel_i0 (beta * sqrt (1.0 - u * u)) / b0;
      double s   = (m == 0.0) ? 1.0 : sin (wc * m) / (wc * m);
      double g   = w * wc / M_PI * s * (double)RESAMP_DEF_PHASES;

      const size_t phase                      = i % RESAMP_DEF_PHASES;
      const size_t tap                        = i / RESAMP_DEF_PHASES;
      def_bank[phase * RESAMP_DEF_TAPS + tap] = (float)g;
    }
}

/* ------------------------------------------------------------------ */
/* Internal create from conditioned bank                               */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* The resampling step, as a 32-bit phase increment -- MODULAR         */
/*                                                                      */
/* This is a RESAMPLING rule, not a phase-accumulator one, which is why */
/* it lives here instead of borrowing an NCO conversion.  The boundary  */
/* is the difference: an NCO phase must stay inside one period, so its  */
/* conversion SATURATES (dp_nco_phase_units).  A resampler step of one     */
/* whole period per tick is not a limit case -- it IS rate == 1 -- and  */
/* in a phase word that is 0.                                           */
/*                                                                      */
/* Under the interpolator's rule (emit every tick, load when the        */
/* accumulator fails to advance) 0 is exactly right: u never changes,   */
/* so `u(k) <= u(k-1)` holds every tick, one input is consumed per      */
/* output, and the phase stays pinned to ONE arm -- so the path is that */
/* arm's filter.  test_resamp_core's R == 1 case owns that statement    */
/* and measures it.  Nothing is being resampled at rate 1, so a phase   */
/* that never advances is the correct answer, not a tolerated one.      */
/*                                                                      */
/* Saturating here is wrong but undramatic, and the number matters      */
/* because an earlier version of this comment guessed it: measured      */
/* through this path, inc = 2^32-1 emits 4097 outputs for 4096 inputs   */
/* (1.000244) where 0 emits exactly 4096.  A slow drift, not the "two   */
/* outputs per input" previously claimed here.                          */
/*                                                                      */
/* The all-zero `Synth(sps=1)` waveform that the conversion             */
/* consolidation fixed belongs to the OLDER rule, where emission was    */
/* gated on the phase advancing and 0 therefore emitted nothing at all  */
/* -- which is also why unity needed a memcpy short-circuit to look     */
/* correct.  Saturating restored output under that rule.  This rule     */
/* makes 0 correct outright, and the short-circuit is gone.             */
/*                                                                      */
/* Thirty-two bits are sufficient precisely because the load test is    */
/* `u(k) <= u(k-1)` and not a carry-out: equality is what carries the   */
/* "a full period elapsed" case that 0 encodes.                         */
/* ------------------------------------------------------------------ */

static inline uint32_t
resamp_step_inc (double rate, int upsample)
{
  /* The arithmetic is resamp's -- which reciprocal, and which branch -- and
     the CONVERSION is nco_core.h's, like every other double-valued phase
     quantity in the library.  The modular face is the one this rule wants:
     `q` reaches exactly 2^32 at rate 1 (the upsample branch requires
     rate >= 1, so 2^32/rate <= 2^32 with equality only there), and one whole
     period per tick is not a limit to clamp but rate 1 itself, which the
     `u(k) <= u(k-1)` load test reads back from 0 as "a period elapsed".
     This used to convert here, through int64_t.  The reasoning was right and
     the location was not: owning a cast locally is what let a second one
     grow beside it in this same file, and that one carried a live defect.
     See dp_nco_phase_units_mod. */
  double q = upsample ? 4294967296.0 / rate : rate * 4294967296.0;
  return dp_nco_phase_units_mod (q);
}

/* `bank_own` is the heap copy this state frees, or NULL to read the shared
   built-in bank. It is freed here on failure. */
static dp_resamp_state_t *
resamp_create_from_bank (size_t num_phases, size_t num_taps, float *bank_own,
                         double rate)
{
  dp_resamp_state_t *s = calloc (1, sizeof (*s));
  if (!s)
    {
      free (bank_own);
      return NULL;
    }

  s->rate        = rate;
  s->num_phases  = num_phases;
  s->num_taps    = num_taps;
  s->log2_phases = resamp_log2_u (num_phases);
  s->upsample    = (rate >= 1.0);
  s->bank        = bank_own ? bank_own : def_bank;
  s->bank_own    = bank_own;
  s->phase       = 0;
  s->phase_inc   = resamp_step_inc (rate, s->upsample);
  s->ctrl_phase  = 0;
  s->ctrl_debt   = 0;
  s->ctrl_ahead  = 0;

  /* delay line: power-of-2 dual buffer */
  s->delay_cap = 1;
  while (s->delay_cap < num_taps)
    s->delay_cap <<= 1;
  s->delay_mask = s->delay_cap - 1;
  s->delay_head = 0;
  s->delay_buf  = dp_callocn (2, s->delay_cap, sizeof (float _Complex));
  if (!s->delay_buf)
    {
      free (s->bank_own);
      free (s);
      return NULL;
    }

  s->decim_iad = calloc (num_taps, sizeof (float _Complex));
  s->decim_tfd
      = calloc (num_taps > 1 ? num_taps - 1 : 1, sizeof (float _Complex));
  if (!s->decim_iad || !s->decim_tfd)
    {
      free (s->decim_tfd);
      free (s->decim_iad);
      free (s->delay_buf);
      free (s->bank_own);
      free (s);
      return NULL;
    }

  return s;
}

/* ------------------------------------------------------------------ */
/* Public lifecycle                                                    */
/* ------------------------------------------------------------------ */

int
dp_resamp_rate_ok (double rate)
{
  /* A NaN fails the comparison; 0 and a negative rate have no resampling
     meaning (0 emits zeros, a negative rate a negated copy), and an infinite
     one makes the phase step meaningless. */
  return rate > 0.0 && isfinite (rate);
}

dp_resamp_state_t *
dp_resamp_create (double rate)
{
  if (!dp_resamp_rate_ok (rate))
    return NULL;

  /* The first default create may be several at once (any GIL-free caller):
     one builds the bank and the rest wait for it. */
  dp_once (&def_bank_once, def_bank_build);
  return resamp_create_from_bank (RESAMP_DEF_PHASES, RESAMP_DEF_TAPS, NULL,
                                  rate);
}

dp_resamp_state_t *
dp_resamp_create_custom (size_t num_phases, size_t num_taps, const float *bank,
                         double rate)
{
  /* get_branch() selects the arm from the top log2(num_phases) bits of the
     phase word, rounded UP, so a non-power-of-two count would address arms
     past the end of the bank: 48 phases reach arm 63 (doppler#2640).

     The phase word is a uint32_t and get_branch() shifts it right by
     32 - log2(num_phases).  C99 6.5.7p3 defines that shift only for a count
     in [0, 31], so log2(num_phases) <= 32: at exactly 2^32 the count is 0
     and the arm is the whole word, every one of 2^32 arms reachable and
     none past the end.  Above it the count is negative -- undefined -- and
     a 32-bit word cannot name more arms anyway.  Refused here, before the
     bank is copied: 2^33 phases would otherwise copy 32 GiB first.  (The
     comparison is in uint64_t because 2^32 does not fit a 32-bit size_t,
     where no count can exceed the cap at all.) */
  if (!num_phases || (num_phases & (num_phases - 1u)) != 0u
      || (uint64_t)num_phases > DP_RESAMP_MAX_PHASES || !num_taps || !bank
      || !dp_resamp_rate_ok (rate))
    return NULL;

  size_t len;
  if (!dp_size_mul (num_phases, num_taps, &len)
      || len > SIZE_MAX - RESAMP_BANK_SPARE)
    return NULL;
  float *b = dp_mallocn (len + RESAMP_BANK_SPARE, sizeof (float));
  if (!b)
    return NULL;
  memcpy (b, bank, len * sizeof (float));
  b[len] = 0.0f;
  return resamp_create_from_bank (num_phases, num_taps, b, rate);
}

void
dp_resamp_destroy (dp_resamp_state_t *s)
{
  if (!s)
    return;
  free (s->decim_tfd);
  free (s->decim_iad);
  free (s->delay_buf);
  free (s->dbank);
  free (s->bank_own);
  free (s);
}

int
dp_resamp_set_dbank (dp_resamp_state_t *s, const float *dbank)
{
  /* The second bank is the first bank's shape by definition (its arms are
     read at the same arm the phase word selects), so there is no shape to
     pass and none to refuse: the caller hands num_phases x num_taps. */
  if (!dbank)
    {
      free (s->dbank);
      s->dbank = NULL;
      return 0;
    }
  size_t len;
  if (!dp_size_mul (s->num_phases, s->num_taps, &len))
    return -1;
  float *b = dp_mallocn (len, sizeof (float));
  if (!b)
    return -1;
  memcpy (b, dbank, len * sizeof (float));
  free (s->dbank);
  s->dbank = b;
  return 0;
}

int
dp_resamp_has_dbank (const dp_resamp_state_t *s)
{
  return s->dbank != NULL;
}

void
dp_resamp_reset (dp_resamp_state_t *s)
{
  s->phase      = 0;
  s->ctrl_phase = 0;
  s->ctrl_debt  = 0;
  s->ctrl_ahead = 0;
  s->consumed   = 0;
  s->delay_head = 0;
  memset (s->delay_buf, 0, 2 * s->delay_cap * sizeof (float _Complex));
  memset (s->decim_iad, 0, s->num_taps * sizeof (float _Complex));
  if (s->num_taps > 1)
    memset (s->decim_tfd, 0, (s->num_taps - 1) * sizeof (float _Complex));
}

/* ── Serializable state — standard envelope (see dp_state.h) ─────────────────
 * Order: phase, delay_head, ctrl phase, debt, ahead, then delay_buf
 * decim_iad (num_taps), decim_tfd (num_taps-1 when num_taps>1). */

size_t
dp_resamp_state_bytes (const dp_resamp_state_t *s)
{
  size_t b = sizeof (dp_state_hdr_t) + sizeof (uint32_t) + sizeof (size_t)
             + 3 * sizeof (uint32_t)
             + 2 * s->delay_cap * sizeof (float _Complex)
             + s->num_taps * sizeof (float _Complex);
  if (s->num_taps > 1)
    b += (s->num_taps - 1) * sizeof (float _Complex);
  return b;
}

void
dp_resamp_get_state (const dp_resamp_state_t *s, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_resamp_state_bytes (s));
  dp_w_hdr (&w, DP_RESAMP_STATE_MAGIC, DP_RESAMP_STATE_VERSION,
            dp_resamp_state_bytes (s));
  dp_w_u32 (&w, s->phase);
  dp_w_bytes (&w, &s->delay_head, sizeof (size_t));
  dp_w_u32 (&w, s->ctrl_phase);
  dp_w_u32 (&w, s->ctrl_debt);
  dp_w_u32 (&w, s->ctrl_ahead);
  dp_w_cf32 (&w, s->delay_buf, 2 * s->delay_cap);
  dp_w_cf32 (&w, s->decim_iad, s->num_taps);
  if (s->num_taps > 1)
    dp_w_cf32 (&w, s->decim_tfd, s->num_taps - 1);
}

int
dp_resamp_set_state (dp_resamp_state_t *s, const void *blob)
{
  int rc = dp_state_validate (blob, dp_resamp_state_bytes (s),
                              DP_RESAMP_STATE_MAGIC, DP_RESAMP_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r = dp_reader_init (blob, dp_resamp_state_bytes (s));
  r.off         = sizeof (dp_state_hdr_t);
  /* The envelope never reads a payload field, so one forged field keeps the
     size. delay_head is the only running field that indexes memory: the
     next output reads num_taps samples from delay_buf[delay_head], and a
     live head is always masked below delay_cap, so anything else is refused
     before a field is written (doppler#2111). The phases select an arm
     through get_branch()'s shift, in range for any word, and ctrl_debt and
     ctrl_ahead are counts that index nothing. */
  const uint32_t phase = dp_r_u32 (&r);
  size_t         head  = 0;
  dp_r_bytes (&r, &head, sizeof head);
  if (head >= s->delay_cap)
    return DP_ERR_INVALID;
  s->phase      = phase;
  s->delay_head = head;
  s->ctrl_phase = dp_r_u32 (&r);
  s->ctrl_debt  = dp_r_u32 (&r);
  s->ctrl_ahead = dp_r_u32 (&r);
  dp_r_cf32 (&r, s->delay_buf, 2 * s->delay_cap);
  dp_r_cf32 (&r, s->decim_iad, s->num_taps);
  if (s->num_taps > 1)
    dp_r_cf32 (&r, s->decim_tfd, s->num_taps - 1);
  return DP_OK;
}

/* ------------------------------------------------------------------ */
/* Properties                                                          */
/* ------------------------------------------------------------------ */

double
dp_resamp_get_rate (const dp_resamp_state_t *s)
{
  return s->rate;
}

double
dp_resamp_get_actual_rate (const dp_resamp_state_t *s)
{
  /* The step execute() advances by, read back. 0 is a whole period a tick on
     either path (`u(k) <= u(k-1)` holds at every one): rate 1. */
  if (s->phase_inc == 0u)
    return 1.0;
  const double step = dp_nco_word_to_norm (s->phase_inc);
  return s->upsample ? 1.0 / step : step;
}

int
dp_resamp_set_rate (dp_resamp_state_t *s, double rate)
{
  if (!dp_resamp_rate_ok (rate))
    return DP_ERR_INVALID;
  int upsample = (rate >= 1.0);
  /* Crossing 1 hands execute() to the other path, whose running state was
     never advanced (the interpolator's delay line and the decimator's
     integrate-and-dump registers are filled by different loops) and whose
     phase word meant a different step.  Start it as a fresh create would,
     rather than from that stale state (doppler#2640). */
  if (upsample != s->upsample)
    dp_resamp_reset (s);
  s->rate      = rate;
  s->upsample  = upsample;
  s->phase_inc = resamp_step_inc (rate, s->upsample);
  return DP_OK;
}

size_t
dp_resamp_get_num_phases (const dp_resamp_state_t *s)
{
  return s->num_phases;
}

size_t
dp_resamp_get_num_taps (const dp_resamp_state_t *s)
{
  return s->num_taps;
}

/* The prototype's centre over the phases: 9.5 for the built-in bank, in
   the units of the rate the filter runs at. resamp_build_bank makes the
   length odd, so halflen is exact. */
static double
resamp_centre (const dp_resamp_state_t *s)
{
  size_t proto   = (s->num_phases * s->num_taps) | 1u;
  size_t halflen = proto / 2;
  return (double)halflen / (double)s->num_phases;
}

double
dp_resamp_get_execute_delay (const dp_resamp_state_t *s)
{
  /* Interpolating (rate >= 1) dp_resamp_execute() runs the interpolating
     structure: dp_resamp_get_delay(), centre + 1 input samples. Decimating
     (rate < 1) it runs decim_execute(), the transposed form, at the OUTPUT
     rate: an input is accumulated into the current interval's dump, which
     emits as the interval closes, one output period ahead of the centre --
     centre - 1 output samples, (centre - 1) / rate input samples, 8.5 /
     rate for the built-in bank. The async DSSS receiver's hand-off read
     the decimator's timeline through dp_resamp_get_delay() and landed 1.2
     to 6.5 input samples off (measured: 9.34 at rate 0.910, 16.98 at
     0.500). */
  return s->upsample ? dp_resamp_get_delay (s)
                     : (resamp_centre (s) - 1.0) / s->rate;
}

double
dp_resamp_get_delay (const dp_resamp_state_t *s)
{
  /* The prototype's centre (resamp_build_bank makes the length odd, so
     halflen is exact) over the phases, plus the one input the pipeline
     holds back: the output is formed before the offered sample loads. The
     interpolating structure's, which the ctrl and push forms run at every
     rate (dp_resamp_get_execute_delay() is the free form's). */
  return resamp_centre (s) + 1.0;
}

double
dp_resamp_dc_gain (const dp_resamp_state_t *s)
{
  double sum = 0.0;
  for (size_t t = 0; t < s->num_taps; t++)
    sum += (double)s->bank[t];
  return sum;
}

double
dp_resamp_get_ctrl_acc (const dp_resamp_state_t *s)
{
  /* The phase word as a fraction of one input interval: in [0, 1) by
     construction, which is what this accessor has always promised, and
     which is exactly dp_nco_word_to_norm's range. */
  return dp_nco_word_to_norm (s->ctrl_phase);
}

double
dp_resamp_get_ctrl_lead (const dp_resamp_state_t *s)
{
  return (double)s->ctrl_debt - (double)s->ctrl_ahead
         + dp_nco_word_to_norm (s->ctrl_phase);
}

/* ------------------------------------------------------------------ */
/* Scalar dot product: Σ w[j] × h[j], CF32 × F32                     */
/* ------------------------------------------------------------------ */

static inline float _Complex dot_cf32 (const float _Complex *w, const float *h,
                                       size_t n)
{
  float si = 0.0f, sq = 0.0f;
  for (size_t j = 0; j < n; j++)
    {
      si += crealf (w[j]) * h[j];
      sq += cimagf (w[j]) * h[j];
    }
  return CMPLXF (si, sq);
}

/* ------------------------------------------------------------------ */
/* Dual-buffer delay line helpers                                      */
/* ------------------------------------------------------------------ */

static inline void
dl_push (dp_resamp_state_t *s, float _Complex x)
{
  s->delay_head               = (s->delay_head - 1) & s->delay_mask;
  s->delay_buf[s->delay_head] = x;
  s->delay_buf[s->delay_head + s->delay_cap] = x;
}

static inline const float _Complex *
dl_ptr (const dp_resamp_state_t *s)
{
  return &s->delay_buf[s->delay_head];
}

static inline size_t get_arm (const dp_resamp_state_t *s, uint32_t ph);

static inline const float *
get_branch (const dp_resamp_state_t *s, uint32_t ph)
{
  return &s->bank[get_arm (s, ph) * s->num_taps];
}

/* The arm the phase word selects: one index, read by the bank and by the
   second bank alike, so a pair is always one timing hypothesis. */
static inline size_t
get_arm (const dp_resamp_state_t *s, uint32_t ph)
{
  /* num_phases == 1 gives log2_phases == 0, and `ph >> 32` on a uint32_t is
     UNDEFINED (C99 6.5.7p3) -- x86 masks the count to 5 bits, so it
     evaluates to `ph` itself and indexes bank[ph * num_taps], a wild read
     far outside a one-arm bank. A single-phase bank has exactly one arm, so
     the phase selects nothing and the answer is 0 by construction.

     This was reachable but masked: the only single-phase user is
     wfm_synth's polyphase RRC shaper at sps == 1, whose rate is then
     exactly 1.0 -- and the phase_inc conversion at that rate was ITSELF
     undefined, yielding 0 on x86, which pinned `ph` at 0 and made the bad
     shift return a harmless 0. One undefined conversion was hiding the
     other, so fixing either alone turns a silently dead waveform into a
     segfault.

     The other end is create's: it refuses num_phases above 2^32, so
     log2_phases <= 32 and the count below is never negative. */
  return s->log2_phases ? (size_t)(ph >> (32u - s->log2_phases)) : 0u;
}

/* ------------------------------------------------------------------ */
/* Interpolation path — output-driven                                  */
/* One NCO tick per output sample; overflow pushes next input.        */
/* ------------------------------------------------------------------ */

#if defined(__x86_64__) || defined(_M_X64)
/* Inputs laid out per block, the fewest worth laying out (about 8 on Zen 5,
   by validate_resample_call_length), and the longest bank that goes this way.
   x86-64 only, where it pays: see hbdecim_private.h. */
#define INTERP_BLOCK 256u
#define INTERP_RUN_MIN 8u
#define INTERP_TAPS_MAX 128u

/* interp_execute()'s outputs with no load behind its own store. It writes one
   sample and reads it straight back inside a vector; a vector wider than that
   store cannot be forwarded and waits for it (doppler#4295). Here a block of
   inputs is laid out first, newest at the lowest address as in the ring, and
   the window then walks down over it. The ring ends as dl_push() would have
   left it. *took is the inputs loaded. */
static size_t
interp_blocks (dp_resamp_state_t *s, const float _Complex *in, size_t num_in,
               float _Complex *out, size_t max_out, size_t *took)
{
  const size_t N = s->num_taps;
  float _Complex w[INTERP_BLOCK + INTERP_TAPS_MAX];
  size_t   xi = 0, oi = 0;
  uint32_t ph = s->phase, inc = s->phase_inc;

  memcpy (w, dl_ptr (s), N * sizeof *w);
  while (xi < num_in && oi < max_out)
    {
      const size_t c = num_in - xi < INTERP_BLOCK ? num_in - xi : INTERP_BLOCK;
      memmove (w + c, w, N * sizeof *w);
      for (size_t i = 0; i < c; i++)
        w[c - 1 - i] = in[xi + i];
      const float _Complex *p = w + c;
      while (p != w && oi < max_out)
        {
          out[oi++]             = dot_cf32 (p, get_branch (s, ph), N);
          const uint32_t new_ph = ph + inc; /* load on u(k) <= u(k-1) */
          p -= new_ph <= ph;
          ph = new_ph;
        }
      xi += (size_t)(w + c - p);
    }
  /* The ring: only the last delay_cap inputs are still in it. */
  const size_t keep = xi < s->delay_cap ? xi : s->delay_cap;
  s->delay_head     = (s->delay_head - (xi - keep)) & s->delay_mask;
  for (size_t i = xi - keep; i < xi; i++)
    dl_push (s, in[i]);
  s->phase = ph;
  *took    = xi;
  return oi;
}
#endif

static size_t
interp_execute (dp_resamp_state_t *s, const float _Complex *in, size_t num_in,
                float _Complex *out, size_t max_out)
{
#ifdef INTERP_RUN_MIN
  if (num_in >= INTERP_RUN_MIN && s->num_taps <= INTERP_TAPS_MAX)
    return interp_blocks (s, in, num_in, out, max_out, &s->consumed);
#endif
  size_t   xi = 0, oi = 0;
  uint32_t ph = s->phase, inc = s->phase_inc;

  while (xi < num_in && oi < max_out)
    {
      out[oi++] = dot_cf32 (dl_ptr (s), get_branch (s, ph), s->num_taps);
      /* Emit at every tick; LOAD when the accumulator fails to advance.
         `u(k) <= u(k-1)` -- the carry-out test this replaces was `<`, and
         so missed the equality case, which is exactly rate == 1. */
      uint32_t new_ph = ph + inc;
      if (new_ph <= ph)
        dl_push (s, in[xi++]);
      ph = new_ph;
    }
  s->phase    = ph;
  s->consumed = xi;
  return oi;
}

/* ------------------------------------------------------------------ */
/* Streaming interpolation — output-count driven                       */
/* Same per-output kernel as interp_execute, but it always emits       */
/* max_out outputs (no "input exhausted" early exit), so a producer     */
/* can feed exactly the inputs the overflow count requires.            */
/* ------------------------------------------------------------------ */

size_t
dp_resamp_interp_inputs_needed (const dp_resamp_state_t *s, size_t max_out)
{
  /* Overflows in max_out ticks from the current phase: the high 32 bits of
     (phase + max_out * phase_inc), computed in 64-bit so it can't wrap. */
  /* inc == 0 is rate 1: the accumulator never advances, so every tick
     loads, and the closed form below would wrongly say none do. */
  if (s->phase_inc == 0u)
    return max_out;
  uint64_t end
      = (uint64_t)s->phase + (uint64_t)max_out * (uint64_t)s->phase_inc;
  return (size_t)(end >> 32);
}

size_t
dp_resamp_interp_fill (dp_resamp_state_t *s, const float _Complex *in,
                       float _Complex *out, size_t max_out)
{
  size_t xi = 0, oi = 0;
#ifdef INTERP_RUN_MIN
  /* By blocks up to the last load; the loop below then loads nothing. */
  const size_t needed = dp_resamp_interp_inputs_needed (s, max_out);
  if (needed >= INTERP_RUN_MIN && s->num_taps <= INTERP_TAPS_MAX)
    oi = interp_blocks (s, in, needed, out, max_out, &xi);
#endif
  uint32_t ph = s->phase, inc = s->phase_inc;

  for (; oi < max_out; oi++)
    {
      out[oi]         = dot_cf32 (dl_ptr (s), get_branch (s, ph), s->num_taps);
      uint32_t new_ph = ph + inc; /* load on u(k) <= u(k-1) */
      if (new_ph <= ph)
        dl_push (s, in[xi++]);
      ph = new_ph;
    }
  s->phase = ph;
  return xi;
}

/* ------------------------------------------------------------------ */
/* Decimation path — input-driven, transposed polyphase form          */
/*                                                                    */
/* Mirrors the reference Python _decimate():                          */
/*   For each input sample:                                           */
/*     1. Select polyphase arm from the pre-advance phase.            */
/*     2. Accumulate x[n] × bank[arm][N-1-t] into iad[t] for every t.*/
/*        Taps are reversed so iad[0] feeds the current output slot.  */
/*        Coefficients are pre-scaled by rate for unity passband gain. */
/*     3. Advance NCO.                                                */
/*     4. On overflow: dump I&D accumulators through the transposed   */
/*        tapped delay line and emit one output.                      */
/* ------------------------------------------------------------------ */

static size_t
decim_execute (dp_resamp_state_t *s, const float _Complex *in, size_t num_in,
               float _Complex *out, size_t max_out)
{
  size_t          oi = 0;
  size_t          N  = s->num_taps;
  uint32_t        ph = s->phase, inc = s->phase_inc;
  float           scale = (float)s->rate;
  float _Complex *iad   = s->decim_iad;
  float _Complex *tfd   = s->decim_tfd;

  size_t xi = 0;
  for (; xi < num_in && oi < max_out; xi++)
    {
      /* 1. Accumulate x[n] × reversed_h into integrate-and-dump */
      /* Register 0 goes first, alone, so the loop's vectors start at
         register 1 -- where the dump's shift reads them (iad[t] for
         t >= 1) and its clear writes them. A store read back at another
         offset cannot be forwarded: with the loop starting at 0, every
         vector the dump loaded straddled two of this loop's stores, and
         the dump cost more than the 19 multiply-adds (6.8 ns against
         3.9, x86-64-v2, gcc 16). Each register is still one multiply-add
         of its own, so the split moves no bit. */
      const float *h    = get_branch (s, ph);
      float _Complex xv = in[xi] * scale;
      iad[0] += xv * h[N - 1];
      for (size_t t = 1; t < N; t++)
        iad[t] += xv * h[N - 1 - t];

      /* 2. Advance NCO */
      /* The dual side of the same rule: the step is output periods per
         INPUT, and an output is due when the accumulator fails to advance.
         inc > 0 here because this path only runs for rate < 1. */
      uint32_t new_ph = ph + inc;
      if (new_ph <= ph)
        {
          /* 3. Dump I&D through transposed tapped delay line */
          float _Complex y = iad[0] + (N > 1 ? tfd[0] : 0.0f);
          for (size_t t = 1; t + 1 < N; t++)
            tfd[t - 1] = iad[t] + tfd[t];
          if (N > 1)
            tfd[N - 2] = iad[N - 1];
          /* Cleared on the accumulate loop's own split (0, then 1 up),
             not by memset, so the stores it reads next line up with its
             loads. */
          iad[0] = 0.0f;
          for (size_t t = 1; t < N; t++)
            iad[t] = 0.0f;
          out[oi++] = y;
        }
      ph = new_ph;
    }
  s->phase    = ph;
  s->consumed = xi;
  return oi;
}

/* The built-in bank's 19 taps, four lanes at a time, with the running sums
   held in registers. The integrate-and-dump sums and the delay line they
   dump into are one set of sums here, stored highest register first, so an
   arm is read in its own order and an output is a one-lane shift. The phase
   word, and so which input lands in which output, is the scalar loop's. */
#if defined(__aarch64__) || defined(__SSSE3__)
#define DECIM_KERNEL_TAPS 19
#if defined(__aarch64__)
typedef float32x4_t decim_v4;
#define DV_LOAD(p) vld1q_f32 (p)
#define DV_STORE(p, v) vst1q_f32 (p, v)
#define DV_SPLAT(x) vdupq_n_f32 (x)
#define DV_MAC(a, b, c) vfmaq_f32 (a, b, c)
#define DV_SHIFT(hi, lo) vextq_f32 (lo, hi, 3)
#define DV_LANE2(v) vgetq_lane_f32 (v, 2)
#define DV_SHIFT0(v) vextq_f32 (vdupq_n_f32 (0.0f), v, 3)
#else
typedef __m128 decim_v4;
#define DV_LOAD(p) _mm_loadu_ps (p)
#define DV_STORE(p, v) _mm_storeu_ps (p, v)
#define DV_SPLAT(x) _mm_set1_ps (x)
#if defined(__FMA__)
#define DV_MAC(a, b, c) _mm_fmadd_ps (b, c, a)
#else
#define DV_MAC(a, b, c) _mm_add_ps (a, _mm_mul_ps (b, c))
#endif
#define DV_SHIFT(hi, lo)                                                      \
  _mm_castsi128_ps (                                                          \
      _mm_alignr_epi8 (_mm_castps_si128 (hi), _mm_castps_si128 (lo), 12))
#define DV_LANE2(v) _mm_cvtss_f32 (_mm_movehl_ps (v, v))
/* No zero register: x86-64-v2 has 16, and the loop needs the one it frees. */
#define DV_SHIFT0(v)                                                          \
  _mm_castsi128_ps (_mm_slli_si128 (_mm_castps_si128 (v), 4))
#endif

/* The loop alone, on plain arrays. Unpacking the state here as well makes gcc
   keep two of the ten sums on the stack through the whole loop (gcc 15,
   x86-64-v2), so the caller does that. */
#if defined(_MSC_VER) && !defined(__clang__)
__declspec (noinline)
#else
__attribute__ ((noinline))
#endif
static size_t
decim_run_19 (dp_resamp_state_t *s, float *re, float *im,
              const float _Complex *in, size_t num_in, float _Complex *out,
              size_t max_out)
{
  const float scale = (float)s->rate;
  decim_v4    r0 = DV_LOAD (re), r1 = DV_LOAD (re + 4), r2 = DV_LOAD (re + 8),
              r3 = DV_LOAD (re + 12), r4 = DV_LOAD (re + 16);
  decim_v4    q0 = DV_LOAD (im), q1 = DV_LOAD (im + 4), q2 = DV_LOAD (im + 8),
              q3 = DV_LOAD (im + 12), q4 = DV_LOAD (im + 16);
  const uint32_t inc = s->phase_inc;
  uint32_t       ph  = s->phase;
  size_t         oi = 0, xi = 0;
  for (; xi < num_in && oi < max_out; xi++)
    {
      const float   *h = get_branch (s, ph);
      const decim_v4 a = DV_SPLAT (crealf (in[xi]) * scale);
      const decim_v4 b = DV_SPLAT (cimagf (in[xi]) * scale);
      decim_v4       c = DV_LOAD (h);
      r0               = DV_MAC (r0, a, c);
      q0               = DV_MAC (q0, b, c);
      c                = DV_LOAD (h + 4);
      r1               = DV_MAC (r1, a, c);
      q1               = DV_MAC (q1, b, c);
      c                = DV_LOAD (h + 8);
      r2               = DV_MAC (r2, a, c);
      q2               = DV_MAC (q2, b, c);
      c                = DV_LOAD (h + 12);
      r3               = DV_MAC (r3, a, c);
      q3               = DV_MAC (q3, b, c);
      c                = DV_LOAD (h + 16);
      r4               = DV_MAC (r4, a, c);
      q4               = DV_MAC (q4, b, c);

      const uint32_t new_ph = ph + inc;
      if (new_ph <= ph)
        {
          out[oi++] = CMPLXF (DV_LANE2 (r4), DV_LANE2 (q4));
          r4        = DV_SHIFT (r4, r3);
          r3        = DV_SHIFT (r3, r2);
          r2        = DV_SHIFT (r2, r1);
          r1        = DV_SHIFT (r1, r0);
          r0        = DV_SHIFT0 (r0);
          q4        = DV_SHIFT (q4, q3);
          q3        = DV_SHIFT (q3, q2);
          q2        = DV_SHIFT (q2, q1);
          q1        = DV_SHIFT (q1, q0);
          q0        = DV_SHIFT0 (q0);
        }
      ph = new_ph;
    }
  DV_STORE (re, r0);
  DV_STORE (re + 4, r1);
  DV_STORE (re + 8, r2);
  DV_STORE (re + 12, r3);
  DV_STORE (re + 16, r4);
  DV_STORE (im, q0);
  DV_STORE (im + 4, q1);
  DV_STORE (im + 8, q2);
  DV_STORE (im + 12, q3);
  DV_STORE (im + 16, q4);
  s->phase    = ph;
  s->consumed = xi;
  return oi;
}

static size_t
decim_execute_19 (dp_resamp_state_t *s, const float _Complex *in,
                  size_t num_in, float _Complex *out, size_t max_out)
{
  enum
  {
    N = DECIM_KERNEL_TAPS
  };
  float re[20] = { 0 }, im[20] = { 0 };
  for (size_t t = 0; t < N; t++)
    {
      float _Complex a = s->decim_iad[t] + (t + 1 < N ? s->decim_tfd[t] : 0);
      re[N - 1 - t]    = crealf (a);
      im[N - 1 - t]    = cimagf (a);
    }
  const size_t oi = decim_run_19 (s, re, im, in, num_in, out, max_out);
  for (size_t t = 0; t < N; t++)
    s->decim_iad[t] = CMPLXF (re[N - 1 - t], im[N - 1 - t]);
  memset (s->decim_tfd, 0, (N - 1) * sizeof (float _Complex));
  return oi;
}
#endif

/* ------------------------------------------------------------------ */
/* Public execute — dispatches on upsample flag                       */
/* ------------------------------------------------------------------ */

size_t
dp_resamp_execute (dp_resamp_state_t *s, const float _Complex *in,
                   size_t num_in, float _Complex *out, size_t max_out)
{
  if (s->upsample)
    return interp_execute (s, in, num_in, out, max_out);
#ifdef DECIM_KERNEL_TAPS
  if (s->num_taps == DECIM_KERNEL_TAPS)
    return decim_execute_19 (s, in, num_in, out, max_out);
#endif
  return decim_execute (s, in, num_in, out, max_out);
}

/* ------------------------------------------------------------------ */
/* Room a block needs                                                  */
/* ------------------------------------------------------------------ */

size_t
dp_resamp_execute_max_out (const dp_resamp_state_t *s, size_t num_in)
{
  if (num_in == 0u)
    return 0u;
  /* An increment of 0 is one whole period a tick (resamp_step_inc): one
     output an input, on either path. */
  const uint64_t inc = s->phase_inc;
  if (inc == 0u)
    return num_in;
  if (s->upsample)
    {
      /* The ticks that load num_in inputs: ceil (num_in * 2^32 / inc), the
         count from phase 0. A later phase is nearer its next load, so it
         emits no more. Divided in two steps, to stay inside 64 bits. */
      const uint64_t whole = num_in / inc;
      const uint64_t part  = (num_in % inc) << 32;
      if (whole >= UINT32_MAX)
        return SIZE_MAX;
      const uint64_t n
          = (whole << 32) + part / inc + (uint64_t)(part % inc != 0u);
      return n > SIZE_MAX ? SIZE_MAX : (size_t)n;
    }
  /* The decimator stops offering input once `out` is full, so the last input
     needs a place free whether or not it emits: the most the inputs before it
     can emit, which is from the last phase before a wrap, and one more. */
  const uint64_t m   = (uint64_t)num_in - 1u;
  const uint64_t top = UINT32_MAX;
  return (size_t)((m >> 32) * inc + (((m & top) * inc + top) >> 32) + 1u);
}

/* The input time one steered output takes, in words of 2^-32 of an input: the
   whole and fractional parts ctrl_push_impl() steps by, as one number. Its
   whole part is at most 1 / DP_RESAMP_CTRL_RATE_MIN there and here. */
static uint64_t
ctrl_step_words (const dp_resamp_state_t *s, double ctrl)
{
  double delta = s->rate + ctrl;
  if (!(delta > DP_RESAMP_CTRL_RATE_MIN))
    delta = DP_RESAMP_CTRL_RATE_MIN;
  const double t_in = 1.0 / delta;
  return ((uint64_t)floor (t_in) << 32) + dp_nco_norm_phase_to_word (t_in);
}

/* Room for the ticks: the last load needs a place free too, whether or not a
   tick comes with it, because the loop stops once `out` is full. */
static size_t
ctrl_room (uint64_t all, uint64_t before_last_load)
{
  const uint64_t n = all > before_last_load ? all : before_last_load + 1u;
  return n > SIZE_MAX ? SIZE_MAX : (size_t)n;
}

/* The ticks that load `loads` samples from phase 0: ceil (loads * 2^32 /
   step). A later phase is nearer its next load, so it emits no more.
   UINT64_MAX where the count does not fit. */
static uint64_t
ctrl_ticks (uint64_t loads, uint64_t step)
{
  const uint64_t one = (uint64_t)1 << 32;
  if (loads == 0u)
    return 0u;
  if (step == 0u)
    return UINT64_MAX;
  /* A tick loads one sample at least here. It also keeps the shift below,
     whose operand is under `step`, inside 64 bits. */
  if (step >= one && loads >= one)
    return loads;
  const uint64_t whole = loads / step, part = (loads % step) << 32;
  if (whole >= UINT32_MAX)
    return UINT64_MAX;
  return (whole << 32) + part / step + (uint64_t)(part % step != 0u);
}

size_t
dp_resamp_execute_ctrl_push_max_out (const dp_resamp_state_t *s, size_t num_in,
                                     double ctrl)
{
  if (num_in == 0u)
    return 0u;
  const uint64_t step  = ctrl_step_words (s, ctrl);
  const uint64_t loads = (uint64_t)num_in + s->ctrl_ahead;
  const uint64_t all   = ctrl_ticks (loads, step);
  return all == UINT64_MAX ? SIZE_MAX
                           : ctrl_room (all, ctrl_ticks (loads - 1u, step));
}

/* ------------------------------------------------------------------ */
/* execute_ctrl_push — the same rule, with the rate steered per input  */
/* ------------------------------------------------------------------ */
/*
 * The control port rides the INTERPOLATING structure — dl_push() plus a dot
 * product over the delay line — because that is the only one of the two
 * forms that can be steered through unity in both directions, which is what
 * closing a timing loop requires.  So it obeys the interpolator's rule:
 * emit at every tick, load when the accumulator fails to advance.
 *
 * One thing differs from the free-running path, and only one.  There the
 * rate is fixed and at or above unity, so a tick loads at most one input
 * and the 32-bit `u(k) <= u(k-1)` says everything.  Here the steered rate
 * may fall BELOW unity, and a tick then spans more than one input — so the
 * whole intervals are counted in ctrl_debt and the fraction stays in
 * ctrl_phase.  Together they are the same quantity the single phase word
 * carries above, split only because a uint32 cannot hold a value >= 1.
 *
 * The debt is also, for free, what defers an output the caller had no room
 * for: clamping a count to max_out and walking away would destroy it, and a
 * lost output is a strobe-parity shift downstream.
 *
 * What this replaces was `acc += R; while (acc >= 1) acc -= 1` — the
 * DECIMATOR's accumulator on the interpolator's structure.  That is exact
 * only at R == 1, where the two are the same recurrence, which is why unity
 * looked healthy while every other rate carried a sawtooth timing error.
 * Measured as tone purity (a resampled pure tone must still be a pure
 * tone): -12 to -17 dB before, -71 to -75 dB after.
 *
 * Only the real part of ctrl[] is used.
 */

static inline size_t
ctrl_push_impl (dp_resamp_state_t *s, float _Complex x, double ctrl,
                float _Complex *out, size_t max_out, double *pos,
                size_t call_idx, int *took, float _Complex *dout,
                uint32_t *arm)
{
  /* NOTE the sample is NOT pushed here.  Nothing enters an interpolator's
     delay line without a load request: a tick emits, the accumulator fails
     to advance, and only THEN is an input consumed.  Pushing on entry --
     which this function used to do -- is an unrequested load, and it showed
     up as exactly one sample of group delay between this entry point and
     the block form, which loads only inside its load branch. */
  double delta = s->rate + ctrl;
  if (!(delta > DP_RESAMP_CTRL_RATE_MIN))
    delta = DP_RESAMP_CTRL_RATE_MIN;

  /* Input intervals per output, split into whole and fractional parts by
     ONE conversion.  Folding two quantities separately and adding the words
     truncates twice, which at a composite of exactly 1.0 sums to 2^32-1 and
     reads as a completed period that never happened. */
  double t_in  = 1.0 / delta;
  double whole = floor (t_in);

  /* The fraction of an input interval is a PHASE, so it converts where every
     other double-valued phase in the library converts. This site used to
     hold its own `(uint32_t)(frac_part * 2^32 + 0.5)`, and the private copy
     had both failure modes nco_core.h warns about.
     It ROUNDED where the library truncates -- the exact drift that made the
     conversion canonical in the first place -- and the rounding could reach
     a full period: with the fractional part within 0.5/2^32 of 1.0 the
     `+ 0.5` carries the product to 2^32, whose cast to uint32_t is undefined
     (C99 6.3.1.4) and on x86 lands as 0. Read back, 0 said "no fraction"
     while floor(t_in) said "no whole interval" either, so ctrl_debt came out
     0, no input was ever consumed, and the call emitted max_out copies of
     one sample off an unchanged delay line.
     Folding into [0, 1) and truncating cannot reach 2^32 at all, so the
     boundary stops being a case to handle. Reachable, not theoretical: the
     window was delta in (1.0, 1.0 + ~1.16e-10], and a Doppler ramp through
     zero sweeps a receiver's composite rate straight across it -- which is
     what cost async_dsss_receiver_415_demo its lock at closest approach. */
  uint32_t frac = dp_nco_norm_phase_to_word (t_in);
  uint32_t skip = whole >= 4294967295.0 ? 0xFFFFFFFFu : (uint32_t)whole;

  int    offered = 1; /* the caller's sample, not yet loaded */
  size_t n       = 0;

  while (offered && n < max_out)
    {
      if (s->ctrl_debt == 0u)
        {
          /* The arm IS the accumulator: a fraction of one INPUT interval,
             which is what a polyphase arm indexes, and in [0, 1) by
             construction -- so it cannot leave the bank and no clamp is
             reachable.  The saturating `arm >= num_phases` guard this
             replaces was a symptom of running the decimator's accumulator
             here, not of a range that needed guarding. */
          /* Where this output sits on the INPUT timeline, in input samples
             relative to the first sample of the stream this chunk belongs to:
             the newest sample under the taps and the fraction of an interval
             past it. A tick is only ever emitted while this call's own sample
             is still unloaded (`offered` is 1 for the whole loop), so the
             newest loaded sample is the previous call's: call_idx - 1. The
             accumulator already holds the fraction, so this is a read, not a
             second accumulator. */
          if (pos)
            pos[n]
                = (double)call_idx - 1.0 + dp_nco_word_to_norm (s->ctrl_phase);
          /* The pair: the second bank's arm at the SAME arm index over the
             SAME delay line, so y and dy are one timing hypothesis. y is
             computed exactly as the unpaired call computes it. */
          if (dout || arm)
            {
              const size_t a = get_arm (s, s->ctrl_phase);
              if (arm)
                arm[n] = (uint32_t)a;
              if (dout)
                dout[n] = s->dbank ? dot_cf32 (dl_ptr (s),
                                               &s->dbank[a * s->num_taps],
                                               s->num_taps)
                                   : 0.0f;
            }
          out[n++] = dot_cf32 (dl_ptr (s), get_branch (s, s->ctrl_phase),
                               s->num_taps);
          uint32_t new_ph = s->ctrl_phase + frac;
          /* STRICT wrap, unlike the free-running path's `<=`: there a whole
             period is encoded as an increment of 0 and equality decodes it,
             whereas here the whole intervals are already in `skip`, so
             counting equality too would count them twice -- which is
             exactly what an integer T (rate 1, 1/2, 1/3 ...) hits. */
          s->ctrl_debt  = skip + (new_ph < s->ctrl_phase ? 1u : 0u);
          s->ctrl_phase = new_ph;
        }
      if (s->ctrl_debt)
        {
          if (s->ctrl_ahead) /* satisfy from a sample already loaded */
            {
              s->ctrl_ahead--;
              s->ctrl_debt--;
            }
          else
            {
              dl_push (s, x);
              offered = 0;
              s->ctrl_debt--;
            }
        }
    }

  /* max_out ended the call before any tick asked for the sample.  The API
     cannot decline it, so load it and remember that it arrived unrequested;
     the next request is served from here.  This is also what defers an
     output the caller had no room for -- clamping a count and walking away
     would destroy it, and a lost output is a strobe-parity shift. */
  if (offered)
    {
      /* A block form CAN decline: it stops here and reports the sample as
         not consumed, so the ticks still owed before it are emitted on the
         next call against the same delay line, exactly as one whole call
         emits them (doppler#2643). Loading it ahead instead would put those
         ticks one sample late. */
      if (took)
        {
          *took = 0;
          return n;
        }
      dl_push (s, x);
      s->ctrl_ahead++;
    }
  if (took)
    *took = 1;
  return n;
}

size_t
dp__resamp_pushes_until (const dp_resamp_state_t *s, size_t k, double ctrl)
{
  /* The samples an output waits for are its debt, and each tick before it
     adds its own: the words of the steps are those ctrl_push_impl() adds. A
     push loads one sample, and the output comes on the push after the last
     of them, unless samples loaded ahead have paid for some. */
  uint64_t due = s->ctrl_debt;
  if (k > 1u)
    due += ((uint64_t)s->ctrl_phase + (k - 1u) * ctrl_step_words (s, ctrl))
           >> 32;
  return 1u + (size_t)(due > s->ctrl_ahead ? due - s->ctrl_ahead : 0u);
}

size_t
dp_resamp_execute_ctrl_push (dp_resamp_state_t *s, float _Complex x,
                             double ctrl, float _Complex *out, size_t max_out)
{
  s->consumed = DP__RESAMP_PUSHED;
  return ctrl_push_impl (s, x, ctrl, out, max_out, NULL, 0, NULL, NULL, NULL);
}

size_t
dp_resamp_execute_ctrl_push_pos (dp_resamp_state_t *s, float _Complex x,
                                 double ctrl, float _Complex *out, double *pos,
                                 size_t max_out)
{
  s->consumed = DP__RESAMP_PUSHED;
  return ctrl_push_impl (s, x, ctrl, out, max_out, pos, 0, NULL, NULL, NULL);
}

size_t
dp_resamp_execute_ctrl_push_pair (dp_resamp_state_t *s, float _Complex x,
                                  double ctrl, float _Complex *out,
                                  float _Complex *dout, uint32_t *arm,
                                  size_t max_out)
{
  s->consumed = DP__RESAMP_PUSHED;
  return ctrl_push_impl (s, x, ctrl, out, max_out, NULL, 0, NULL, dout, arm);
}

/* ------------------------------------------------------------------ */
/* execute_ctrl — the block form, a loop over the push form            */
/* so the two cannot drift.  ctrl is real double, as the push form takes. */
/* ------------------------------------------------------------------ */

size_t
dp_resamp_execute_ctrl (dp_resamp_state_t *s, const float _Complex *in,
                        const double *ctrl, size_t num_in, float _Complex *out,
                        size_t max_out)
{
  size_t oi = 0, xi = 0;
  while (xi < num_in && oi < max_out)
    {
      int took;
      oi += ctrl_push_impl (s, in[xi], ctrl[xi], out + oi, max_out - oi, NULL,
                            0, &took, NULL, NULL);
      if (!took)
        break; /* out filled with ticks still owed before in[xi] */
      xi++;
    }
  s->consumed = xi;
  return oi;
}

size_t
dp_resamp_execute_ctrl_pos (dp_resamp_state_t *s, const float _Complex *in,
                            const double *ctrl, size_t num_in,
                            float _Complex *out, double *pos, size_t max_out)
{
  size_t oi = 0, xi = 0;
  while (xi < num_in && oi < max_out)
    {
      int took;
      oi += ctrl_push_impl (s, in[xi], ctrl[xi], out + oi, max_out - oi,
                            pos + oi, xi, &took, NULL, NULL);
      if (!took)
        break; /* out filled with ticks still owed before in[xi] */
      xi++;
    }
  s->consumed = xi;
  return oi;
}

size_t
dp_resamp_execute_ctrl_pair (dp_resamp_state_t *s, const float _Complex *in,
                             const double *ctrl, size_t num_in,
                             float _Complex *out, float _Complex *dout,
                             uint32_t *arm, size_t max_out)
{
  size_t oi = 0, xi = 0;
  while (xi < num_in && oi < max_out)
    {
      int took;
      oi += ctrl_push_impl (s, in[xi], ctrl[xi], out + oi, max_out - oi, NULL,
                            0, &took, dout + oi, arm + oi);
      if (!took)
        break; /* out filled with ticks still owed before in[xi] */
      xi++;
    }
  s->consumed = xi;
  return oi;
}

size_t
dp_resamp_consumed (const dp_resamp_state_t *s)
{
  /* Only a push can lose an output. A block's count stands also while one is
     owed: a caller resumes there, and a 0 would never let it go on. */
  return s->consumed != DP__RESAMP_PUSHED ? s->consumed
                                          : (size_t)!dp__resamp_owes (s);
}
