#include "doppler/despreader/despreader_core.h"
#include "doppler/dp_one_body_private.h"
#include "doppler/mpsk/mpsk_core.h" /* dp_mpsk_bpsk_bit -- the ONE polarity */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reset the bit-sync state (histogram + accumulators). */
static void
bitsync_reset (dp_despreader_state_t *ch)
{
  if (ch->flip_hist)
    memset (ch->flip_hist, 0, ch->periods_per_bit * sizeof (*ch->flip_hist));
  ch->epoch_count   = 0;
  ch->bit_phase     = 0;
  ch->epochs_in_bit = 0;
  ch->bit_acc       = 0.0;
  ch->prev_sign     = 0;
  ch->have_prev     = 0;
}

/* Both loops are embedded by value, so their arguments meet each one's own
   domain before either door writes anything (doppler#2103): the code
   loop's Dll (a NaN spacing read code[2^62] on the first sample), and the
   carrier loop's filter, which Costas runs at one update a symbol (a NaN
   bn_carrier gave NaN gains), and its FLL assist, which Costas and
   CarrierMpsk refuse through the same predicate (#2112, #2646). sps 0
   means 1, as it always has. */
static int
despreader_args_ok (const uint8_t *code, size_t code_len, size_t sps,
                    double init_chip, double bn_carrier, double bn_code,
                    double bn_fll, double zeta, double spacing)
{
  return code
         && dp_dll_params_ok (code_len, (double)(sps ? sps : 1), init_chip,
                              bn_code, zeta, spacing, 1)
         && dp_loop_filter_params_ok (bn_carrier, zeta, 1.0)
         && dp_loop_filter_fll_bn_ok (bn_fll);
}

int
dp_despreader_init (dp_despreader_state_t *ch, const uint8_t *code,
                    size_t code_len, size_t sps, double init_norm_freq,
                    double init_chip, double bn_carrier, double bn_code,
                    double bn_fll, double zeta, double spacing,
                    size_t periods_per_bit)
{
  if (!despreader_args_ok (code, code_len, sps, init_chip, bn_carrier, bn_code,
                           bn_fll, zeta, spacing))
    return DP_ERR_INVALID;
  /* The one allocation, before anything is written: a failure leaves @p ch
     as it was, never half-built (bits() would read a NULL histogram). */
  const size_t ppb  = periods_per_bit ? periods_per_bit : 1;
  size_t      *hist = NULL;
  if (ppb > 1 && !(hist = calloc (ppb, sizeof (*hist))))
    return DP_ERR_MEMORY;
  size_t tsamps = (code_len ? code_len : 1) * (sps ? sps : 1);
  /* one carrier-loop update per code period (the integrate-and-dump window) */
  dp_costas_init (&ch->car, bn_carrier, zeta, init_norm_freq, tsamps, bn_fll);
  /* Checked above (despreader_args_ok()), so the Dll cannot refuse. */
  (void)dp_dll_init (&ch->code, code, code_len, (double)(sps ? sps : 1),
                     init_chip, bn_code, zeta, spacing);
  ch->code_copy       = NULL;
  ch->tlm_ctx         = NULL; /* start detached (stack-embed safe) */
  ch->periods_per_bit = ppb;
  ch->flip_hist       = hist;
  bitsync_reset (ch);
  return DP_OK;
}

dp_despreader_state_t *
dp_despreader_create (const uint8_t *code, size_t code_len, size_t sps,
                      double init_norm_freq, double init_chip,
                      double bn_carrier, double bn_code, double bn_fll,
                      double zeta, double spacing, size_t periods_per_bit)
{
  /* Every argument checked before anything is allocated. */
  if (!despreader_args_ok (code, code_len, sps, init_chip, bn_carrier, bn_code,
                           bn_fll, zeta, spacing))
    return NULL;
  dp_despreader_state_t *ch = calloc (1, sizeof (*ch));
  if (!ch)
    return NULL;
  uint8_t *copy = malloc (code_len);
  if (!copy)
    {
      free (ch);
      return NULL;
    }
  memcpy (copy, code, code_len);
  if (dp_despreader_init (ch, copy, code_len, sps, init_norm_freq, init_chip,
                          bn_carrier, bn_code, bn_fll, zeta, spacing,
                          periods_per_bit)
      != DP_OK)
    {
      free (copy);
      free (ch);
      return NULL;
    }
  ch->code_copy = copy; /* despreader owns the code (dll borrows it) */
  return ch;
}

void
dp_despreader_destroy (dp_despreader_state_t *state)
{
  if (!state)
    return;
  free (state->flip_hist);
  free (state->code_copy);
  free (state);
}

void
dp_despreader_reset (dp_despreader_state_t *state)
{
  dp_costas_reset (&state->car);
  dp_dll_reset (&state->code);
  bitsync_reset (state);
  dp_tlm_event_restart (state->tlm_ctx, &state->tlm_epoch);
}

int
dp_despreader_set_telemetry (dp_despreader_state_t *state, dp_tlm_t *tlm,
                             const char *prefix, uint32_t decim)
{
  return dp_despreader_set_telemetry_on (state, tlm, prefix, decim,
                                         DP_TLM_OWN);
}

int
dp_despreader_set_telemetry_on (dp_despreader_state_t *state, dp_tlm_t *tlm,
                                const char *prefix, uint32_t decim, int enable)
{
  if (!tlm) /* detach both embedded loops */
    {
      state->tlm_ctx = NULL;
      (void)dp_costas_set_telemetry (&state->car, NULL, prefix, decim);
      (void)dp_dll_set_telemetry (&state->code, NULL, prefix, decim);
      return DP_OK;
    }
  const char *p = prefix ? prefix : "ch";
  char        car[DP_TLM_NAME_MAX], code[DP_TLM_NAME_MAX];
  /* Both child prefixes are built before either child registers anything,
   * so an overlong prefix is refused with the registry untouched. */
  if (dp_tlm_name_join (car, p, "car") != DP_OK
      || dp_tlm_name_join (code, p, "code") != DP_OK)
    return DP_ERR_INVALID;
  /* Whole or nothing (#1897's shape, the correlator's dry run, #2647): a
   * registry cannot unregister, so a child refusing after the other has
   * registered would leave its names behind. Which child holds the longest
   * name moves as probes are added -- the code loop's "code.offset_pwr"
   * (7772ced26) overtook the carrier's "car.freq_rate" -- so the check is
   * the attach itself, on a scratch registry, and then whether the
   * caller's table has room for what it lacks. The dry run detaches both
   * children; a refusal leaves the despreader detached whole. */
  dp_tlm_t *scratch = dp_tlm_create (1);
  if (!scratch)
    return DP_ERR_MEMORY;
  /* A composer's enable is on its context already, and needs no room: the
   * block's stands for it here. */
  dp_tlm_event_t ev;
  int            en = dp_tlm_event_attach (
      &ev, scratch, enable == DP_TLM_OWN ? DP_TLM_OWN : 0, p, "epoch");
  int rc = en < 0 ? DP_ERR_INVALID
                  : dp_costas_set_telemetry_on (&state->car, scratch, car,
                                                decim, en);
  if (rc == DP_OK)
    rc = dp_dll_set_telemetry_on (&state->code, scratch, code, decim, en);
  if (rc == DP_OK && !dp_tlm_has_room_for (tlm, scratch))
    rc = DP_ERR_INVALID;
  (void)dp_costas_set_telemetry (&state->car, NULL, p, decim);
  (void)dp_dll_set_telemetry (&state->code, NULL, p, decim);
  dp_tlm_destroy (scratch);
  if (rc == DP_OK)
    {
      en = dp_tlm_event_attach (&ev, tlm, enable, p, "epoch");
      if (en < 0) /* not one of tlm's */
        rc = DP_ERR_INVALID;
    }
  if (rc != DP_OK)
    {
      state->tlm_ctx = NULL;
      return rc;
    }
  /* Pure forwarder: the carrier loop under "<prefix>.car", the code loop
   * under "<prefix>.code". After the dry run neither can refuse; if one
   * did, the first is unwound so nothing is left half-armed. */
  rc = dp_costas_set_telemetry_on (&state->car, tlm, car, decim, en);
  if (rc != DP_OK)
    return rc;
  rc = dp_dll_set_telemetry_on (&state->code, tlm, code, decim, en);
  if (rc != DP_OK)
    {
      (void)dp_costas_set_telemetry (&state->car, NULL, p, decim);
      return rc;
    }
  state->tlm_epoch = ev;
  state->tlm_ctx   = tlm; /* the block loops gate on this */
  return DP_OK;
}

/* What a block leaves of each code period: both loops', which this object
   closes the periods of. */
enum
{
  DESPREAD_COLS = DP_COSTAS_TLM_COLS + DP_DLL_TLM_COLS
};
typedef struct
{
  size_t        n;               /* periods in it                          */
  size_t        at[DP_TLM_ROWS]; /* the sample of the block each closed on */
  double        v[DP_TLM_ROWS][DESPREAD_COLS];
  size_t        x_len; /* inputs of the block                    */
  dp_tlm_want_t want;  /* which periods get a row                */
} despread_rows_t;

/* dp_tlm_want()'s: both loops' flags. */
static unsigned
despreader_flags (const dp_despreader_state_t *ch)
{
  return (ch->car.lock.locked != 0) | (ch->code.lock.locked != 0) << 1;
}

/* What is wanted from input `at` of the block on. */
static void
despreader_ask (const dp_despreader_state_t *ch, despread_rows_t *r, size_t at)
{
  const int32_t id[2] = { ch->car.tlm.id_locked, ch->code.tlm.id_locked };
  r->want = dp_tlm_want (ch->tlm_ctx, &ch->tlm_epoch, at, r->x_len, id, 2,
                         despreader_flags (ch));
}

/* The periods in `r`, as records; and none are left in it. */
static void
despreader_tlm (const dp_despreader_state_t *ch, despread_rows_t *r)
{
  const size_t n = r->n;
  int32_t      id[DESPREAD_COLS];
  r->n = 0;
  if (!ch->tlm_ctx)
    return;
  if (n)
    {
      dp_costas_tlm_cols (&ch->car, id, r->v[0], DESPREAD_COLS, n);
      dp_dll_tlm_cols (&ch->code, id + DP_COSTAS_TLM_COLS,
                       r->v[0] + DP_COSTAS_TLM_COLS, DESPREAD_COLS, n);
      dp_tlm_events (ch->tlm_ctx, &ch->tlm_epoch, id, DESPREAD_COLS, r->at,
                     r->v[0], n);
    }
  dp_tlm_left (ch->tlm_ctx, &ch->tlm_epoch, &r->want);
}

/* Sample `at` of the block closed a period: its row, if it is wanted. */
static void
despreader_row (const dp_despreader_state_t *ch, despread_rows_t *r, size_t at)
{
  if (!dp_tlm_wanted (&r->want, at, despreader_flags (ch)))
    return;
  r->at[r->n] = at;
  dp_costas_tlm_row (&ch->car, r->v[r->n]);
  dp_dll_tlm_row (&ch->code, r->v[r->n] + DP_COSTAS_TLM_COLS);
  if (++r->n == r->want.rows)
    {
      despreader_tlm (ch, r);
      despreader_ask (ch, r, at + 1);
    }
}

/* Serializable state — costas + dll children as nested sub-blobs, then the
 * running bit-sync histogram + scalars; the owned code copy is config
 * (create). */
size_t
dp_despreader_state_bytes (const dp_despreader_state_t *s)
{
  return sizeof (dp_state_hdr_t) + dp_costas_state_bytes (&s->car)
         + dp_dll_state_bytes (&s->code)
         + (s->flip_hist ? s->periods_per_bit * sizeof (size_t) : 0)
         + 3 * sizeof (uint64_t) + sizeof (double) + 2 * sizeof (uint32_t);
}

void
dp_despreader_get_state (const dp_despreader_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_DESPREADER_STATE_MAGIC, DP_DESPREADER_STATE_VERSION,
               dp_despreader_state_bytes (s));
  DP_W_CHILD (&_w, dp_costas, &s->car);
  DP_W_CHILD (&_w, dp_dll, &s->code);
  if (s->flip_hist)
    dp_w_bytes (&_w, s->flip_hist, s->periods_per_bit * sizeof (size_t));
  dp_w_u64 (&_w, s->epoch_count);
  dp_w_u64 (&_w, s->bit_phase);
  dp_w_u64 (&_w, s->epochs_in_bit);
  dp_w_f64 (&_w, s->bit_acc);
  dp_w_u32 (&_w, (uint32_t)s->prev_sign);
  dp_w_u32 (&_w, (uint32_t)s->have_prev);
}

int
dp_despreader_set_state (dp_despreader_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_DESPREADER_STATE_MAGIC, DP_DESPREADER_STATE_VERSION,
               dp_despreader_state_bytes (s));
  DP_R_CHILD (&_r, dp_costas, &s->car);
  DP_R_CHILD (&_r, dp_dll, &s->code);
  if (s->flip_hist)
    dp_r_bytes (&_r, s->flip_hist, s->periods_per_bit * sizeof (size_t));
  s->epoch_count   = (size_t)dp_r_u64 (&_r);
  s->bit_phase     = (size_t)dp_r_u64 (&_r);
  s->epochs_in_bit = (size_t)dp_r_u64 (&_r);
  s->bit_acc       = dp_r_f64 (&_r);
  s->prev_sign     = (int)dp_r_u32 (&_r);
  s->have_prev     = (int)dp_r_u32 (&_r);
  dp_tlm_event_restart (s->tlm_ctx, &s->tlm_epoch);
  return DP_OK;
}

/* The most samples mixed in one go: the wipe-off's scratch, on the stack.
   Eight of dp_lo_mix_down()'s own blocks, so what a call spends setting up
   is spread. */
#define DESPREAD_RUN 1024u

/* Process x[*n] up to and including the sample that closes the code period,
 * at most DESPREAD_RUN of them; add what was taken to *n. The carrier loop
 * steers only at a period's close, so one frequency holds for the run and
 * the next applies from the sample after it. On a code-period boundary, dump
 * the prompt, update both loops, and return 1 with the normalised prompt in
 * *prompt. One body, for steps() and bits(), watched or not. */
DP_ONE_BODY static int
process_run (dp_despreader_state_t *ch, const float _Complex *x, size_t x_len,
             size_t *n, float _Complex *prompt)
{
  float _Complex d[DESPREAD_RUN];
  size_t k = x_len - *n;
  if (k > DESPREAD_RUN)
    k = DESPREAD_RUN;
  const uint64_t inc = ch->code.code_nco.phase_inc;
  if (inc) /* a code phase that does not advance closes nothing */
    {
      /* ceil((2^32 - phase) / inc): the sample whose step wraps */
      const uint64_t to_wrap
          = (((uint64_t)1 << 32) - ch->code.code_nco.phase + inc - 1) / inc;
      if (to_wrap < k)
        k = (size_t)to_wrap;
    }
  dp_lo_mix_down (&ch->car.nco, x + *n, k, 0.0, d, k); /* carrier wipe-off */
  *n += k;
  int wrapped = 0;
  for (size_t i = 0; i < k; i++)
    {
      dp_dll_lock_accumulate (&ch->code, d[i]);      /* off-peak noise tap */
      wrapped = dp_dll_accumulate (&ch->code, d[i]); /* E/P/L correlate */
    }
  if (!wrapped)
    return 0;
  /* code-period boundary */
  float _Complex P = ch->code.acc_p;
  dp_dll_update (&ch->code);      /* code loop on the early/late envelopes */
  dp_costas_update (&ch->car, P); /* carrier loop on the prompt symbol */
  /* Fold this period into the code-lock detector (full-epoch look) and
   * re-draw the noise offset — the same always-on CFAR detector dp_dll_steps
   * runs, so `code.locked` / `code.lock_stat` are live in composition. */
  dp_dll_lock_look (&ch->code, (double)(ch->code.sf * ch->code.sps));
  ch->code.acc_e = ch->code.acc_p = ch->code.acc_l = 0.0f;
  dp_dll_lock_epoch (&ch->code);
  *prompt = P / (float)(ch->code.sf * ch->code.sps);
  return 1;
}

size_t
dp_despreader_steps_max_out (dp_despreader_state_t *state)
{
  (void)state;
  return 0; /* one prompt per code period, so prompts <= inputs */
}

size_t
dp_despreader_steps (dp_despreader_state_t *state, const float _Complex *x,
                     size_t x_len, float _Complex *out, size_t max_out)
{
  size_t          emitted = 0;
  despread_rows_t rows;
  rows.n     = 0;
  rows.x_len = x_len;
  dp_tlm_event_take (state->tlm_ctx, &state->tlm_epoch, x_len);
  despreader_ask (state, &rows, 0);
  for (size_t n = 0; n < x_len;)
    {
      float _Complex prompt;
      if (!process_run (state, x, x_len, &n, &prompt))
        continue;
      if (emitted < max_out)
        out[emitted++] = prompt;
      despreader_row (state, &rows, n - 1);
    }
  despreader_tlm (state, &rows);
  return emitted;
}

/* Feed one prompt to the bit-sync; emit a hard data bit when an aligned group
 * of periods_per_bit prompts completes. Returns 1 (and sets *bit) when a bit
 * is emitted. For periods_per_bit == 1 every prompt is a bit. */
static int
bit_sync (dp_despreader_state_t *ch, float _Complex P, uint8_t *bit)
{
  size_t N  = ch->periods_per_bit;
  double re = (double)crealf (P);
  if (N <= 1)
    {
      *bit = dp_mpsk_bpsk_bit (re);
      ch->epoch_count++;
      return 1;
    }
  /* histogram the prompt-sign-flip positions; the bit boundary is where data
   * transitions cluster (the sign is constant within a locked data bit). */
  int s = (re >= 0.0) ? 1 : -1;
  if (ch->have_prev && s != ch->prev_sign)
    ch->flip_hist[ch->epoch_count % N]++;
  ch->prev_sign = s;
  ch->have_prev = 1;
  size_t best = 0, bv = ch->flip_hist[0];
  for (size_t i = 1; i < N; i++)
    if (ch->flip_hist[i] > bv)
      {
        bv   = ch->flip_hist[i];
        best = i;
      }
  ch->bit_phase = best;
  int emitted   = 0;
  if ((ch->epoch_count % N) == ch->bit_phase)
    {
      /* boundary: emit the just-completed bit if it spanned a full period */
      if (ch->epochs_in_bit == N)
        {
          *bit    = dp_mpsk_bpsk_bit (ch->bit_acc);
          emitted = 1;
        }
      ch->bit_acc       = 0.0;
      ch->epochs_in_bit = 0;
    }
  ch->bit_acc += re;
  ch->epochs_in_bit++;
  ch->epoch_count++;
  return emitted;
}

size_t
dp_despreader_bits_max_out (dp_despreader_state_t *state)
{
  (void)state;
  return 0; /* one bit per periods_per_bit periods, so bits <= inputs */
}

size_t
dp_despreader_bits (dp_despreader_state_t *state, const float _Complex *x,
                    size_t x_len, uint8_t *out, size_t max_out)
{
  size_t          emitted = 0;
  despread_rows_t rows;
  rows.n     = 0;
  rows.x_len = x_len;
  dp_tlm_event_take (state->tlm_ctx, &state->tlm_epoch, x_len);
  despreader_ask (state, &rows, 0);
  for (size_t n = 0; n < x_len;)
    {
      float _Complex prompt;
      if (!process_run (state, x, x_len, &n, &prompt))
        continue;
      despreader_row (state, &rows, n - 1);
      uint8_t bit;
      if (bit_sync (state, prompt, &bit) && emitted < max_out)
        out[emitted++] = bit;
    }
  despreader_tlm (state, &rows);
  return emitted;
}

double
dp_despreader_get_norm_freq (const dp_despreader_state_t *state)
{
  return state->car.nco.norm_freq;
}

void
dp_despreader_set_norm_freq (dp_despreader_state_t *state, double val)
{
  dp_costas_set_norm_freq (&state->car, val);
}

double
dp_despreader_get_code_phase (const dp_despreader_state_t *state)
{
  return state->code.chip_pos;
}

double
dp_despreader_get_code_rate (const dp_despreader_state_t *state)
{
  return state->code.code_rate;
}

double
dp_despreader_get_lock_metric (const dp_despreader_state_t *state)
{
  return state->car.lock_metric;
}

int
dp_despreader_get_carrier_locked (const dp_despreader_state_t *state)
{
  return state->car.lock.locked;
}

int
dp_despreader_get_code_locked (const dp_despreader_state_t *state)
{
  return state->code.lock.locked;
}

void
dp_despreader_configure_carrier_lock (dp_despreader_state_t *state,
                                      double up_thresh, double down_thresh,
                                      uint32_t n_up, uint32_t n_down)
{
  dp_costas_configure_lock (&state->car, up_thresh, down_thresh, n_up, n_down);
}

int
dp_despreader_configure_code_lock (dp_despreader_state_t *state, double pfa,
                                   size_t n_looks, double ref_snr_db)
{
  return dp_dll_configure_lock (&state->code, pfa, n_looks, ref_snr_db);
}

size_t
dp_despreader_get_bit_phase (const dp_despreader_state_t *state)
{
  return state->bit_phase;
}

double
dp_despreader_get_bn_carrier (const dp_despreader_state_t *state)
{
  return state->car.bn;
}

int
dp_despreader_set_bn_carrier (dp_despreader_state_t *state, double val)
{
  return dp_costas_set_bn (&state->car, val);
}

double
dp_despreader_get_bn_code (const dp_despreader_state_t *state)
{
  return state->code.bn;
}

int
dp_despreader_set_bn_code (dp_despreader_state_t *state, double val)
{
  return dp_dll_set_bn (&state->code, val);
}
