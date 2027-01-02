/*
 * mpsk_receiver_core.c — the M-PSK receiver: one object, two front ends.
 *
 * Two things live here. The first half is dp_mpsk_rx_loops_t: the carrier
 * loop, the lock indicator and the demapper, plus lifecycle for the timing
 * loop embedded from ratesync. It has no front end of its own, which is
 * exactly why the complex- and real-input faces share it verbatim. The second
 * half is MpskReceiver itself: a matched DDC *or* a matched DDCR, those loops,
 * and the block API.
 *
 * The `real` tag is read on cold paths ONLY — create, destroy, reset,
 * telemetry, the frequency accessors and the state triplet. The hot path has
 * two entry points, so the front end is a compile-time fact inside the sample
 * loop (docs/design/mpsk.md §12).
 *
 * The per-output work is the force-inlined dp_mpsk_rx_take_output() in
 * mpsk_rx_loops.h, and the design arguments (why the carrier loop runs at two
 * rates, why the symbol rather than the filter input is rotated) live there.
 */
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/RateConverter/RateConverter_private.h"
#include "doppler/ddc/ddc_private.h"
#include "doppler/ddcr/ddcr_private.h"
#include "doppler/dp_one_body_private.h"
#include "doppler/mpsk_receiver/mpsk_receiver_private.h"
#include "doppler/ratesync/ratesync_private.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================================================================
 * The loops, front-end agnostic
 * ================================================================== */

/* Configure the carrier PI loop. Both discriminators fire once per recovered
   symbol, so the update period is one symbol and bn_carrier is normalised to
   the symbol rate — the same convention the timing loop uses, which is what
   makes one setting mean the same thing at every input rate. The loop filter
   then outputs a phase command per symbol; freq_scale turns that into the
   cycles per LO sample the front end's control port wants (rad -> cycles, then
   spread over the lo_sps samples a symbol spans). */
void
dp_mpsk_rx_config_carrier (dp_mpsk_rx_loops_t *l)
{
  /* bn_carrier is normalized to the SYMBOL rate; the filter's `t` is its
     update period in symbols, one here because the discriminator reads the
     on-time strobe. */
  double upd = dp_mpsk_rx_updates_per_symbol (l);
  dp_loop_filter_init (&l->car_lf, l->bn_carrier, l->zeta, 1.0 / upd);
  l->freq_scale = DP_CARRIER_NDA_INV_2PI * upd / l->lo_sps;
}

void
dp_mpsk_rx_loops_init (dp_mpsk_rx_loops_t *l, int m, double sps, double lo_sps,
                       size_t m_out, double bn_carrier, double zeta,
                       double bn_timing, double bn_agc_ratio, int ted,
                       double lock_thresh, int differential)
{
  l->m            = m;
  l->sps          = sps;
  l->lo_sps       = lo_sps;
  l->m_out        = m_out;
  l->bn_carrier   = bn_carrier;
  l->bn_agc_ratio = bn_agc_ratio;
  l->zeta         = zeta;
  l->differential = differential ? 1 : 0;

  /* The NDA M-th-power loop's stable points are the 0-grid (z^m = +1), but
     the QPSK constellation sits on the pi/4-offset grid, so an unrotated
     strobe would land every symbol exactly on a decision boundary. */
  l->sym_rot
      = (float _Complex) (cos (dp_mpsk_phi0 (m)) + sin (dp_mpsk_phi0 (m)) * I);

  memset (&l->tlm, 0, sizeof l->tlm);

  dp_ratesync_loop_init (&l->timing, sps, m_out, bn_timing, zeta, ted);

  /* Carrier lock indicator on the lock EMA: declare fast, drop reluctantly
     — level + time hysteresis so metric wobble at the threshold cannot
     chatter the reading a caller sizes its measurement window from. */
  dp_lockdet_init (&l->car_lock, lock_thresh,
                   DP_MPSK_RX_LOCK_DOWN * lock_thresh, DP_MPSK_RX_LOCK_N_UP,
                   DP_MPSK_RX_LOCK_N_DOWN);

  dp_mpsk_rx_config_carrier (l);
  dp_mpsk_rx_loops_reset (l);
}

void
dp_mpsk_rx_loops_reset (dp_mpsk_rx_loops_t *l)
{
  dp_ratesync_loop_reset (&l->timing);
  dp_loop_filter_reset (&l->car_lf);
  l->freq_ctrl     = 0.0;
  l->car_error     = 0.0;
  l->sym_count     = 0;
  l->lock_time     = -1;
  l->have_prev_idx = 0;
  l->prev_idx      = 0;
  dp_mpsk_rx_lock_reset (l);
}

void
dp_mpsk_rx_lock_reset (dp_mpsk_rx_loops_t *l)
{
  l->lock    = 0.0;
  l->blk_n   = 0;
  l->blk_num = l->blk_den = 0.0;
  dp_lockdet_reset (&l->car_lock);
}

double
dp_mpsk_rx_freq_est (const dp_mpsk_rx_loops_t *l)
{
  /* The INTEGRATOR is the frequency memory (loop_filter_core.h: "kp*e is the
     instantaneous phase nudge"), so the estimate excludes the proportional
     term. Reported in the receiver's convention — positive means the carrier
     sits above the centre the LO is tuned to. */
  return l->car_lf.integ * l->freq_scale;
}

void
dp_mpsk_rx_set_freq_est (dp_mpsk_rx_loops_t *l, double val)
{
  l->car_lf.integ = l->freq_scale > 0.0 ? val / l->freq_scale : 0.0;
  l->freq_ctrl    = -val;
}

int
dp_mpsk_rx_symbol_to_bits (dp_mpsk_rx_loops_t *l, float _Complex y,
                           uint8_t            *bits)
{
  float _Complex ahat;
  unsigned label = dp_mpsk_slice (y, l->m, &ahat);
  unsigned out_label;
  if (l->differential)
    {
      unsigned idx     = dp_mpsk_gray_decode (label & (unsigned)(l->m - 1));
      unsigned prev    = l->have_prev_idx ? l->prev_idx : 0u;
      unsigned diff    = (idx + (unsigned)l->m - prev) % (unsigned)l->m;
      l->prev_idx      = idx;
      l->have_prev_idx = 1;
      out_label        = dp_mpsk_gray_encode (diff);
    }
  else
    out_label = label;
  int bps = dp_mpsk_bps (l->m);
  for (int b = 0; b < bps; b++)
    bits[b] = (uint8_t)((out_label >> b) & 1u);
  return bps;
}

void
dp_mpsk_rx_tlm_cols (const dp_mpsk_rx_loops_t *l, int32_t *id, double *v,
                     size_t stride, size_t n)
{
  /* .sym is the symbol its row is ABOUT: it lands on the same sample as the
     loop state that produced it, so a reader rebuilds the constellation by
     zipping the two, with no way for them to disagree. */
  const int32_t own[7]
      = { l->tlm.id_lock,   l->tlm.id_e,     l->tlm.id_freq, l->tlm.id_nco,
          l->tlm.id_locked, l->tlm.id_sym_i, l->tlm.id_sym_q };
  memcpy (id, own, sizeof own);
  memcpy (id + 7 + DP_RATESYNC_TLM_COLS, l->tlm.id_block,
          sizeof l->tlm.id_block);
  dp_ratesync_loop_tlm_cols (&l->timing, id + 7, v + 7, stride, n);
  /* .car.freq as dp_mpsk_rx_freq_est() has it; .car.nco in the receiver's
     convention: the front end holds the conjugate. */
  for (; n--; v += stride)
    {
      v[2] *= l->freq_scale;
      v[3] = -v[3];
    }
}

/* What the kernel leaves of each symbol. */
typedef struct
{
  size_t at[DP_TLM_ROWS]; /* the sample of the block it came out on */
  double v[DP_TLM_ROWS][DP_MPSK_RX_TLM_COLS];
} mpsk_rx_rows_t;

/* dp_tlm_want()'s: both loops' flags. */
JM_FORCEINLINE static unsigned
mpsk_rx_flags (const dp_mpsk_rx_loops_t *l)
{
  return (l->car_lock.locked != 0) | (l->timing.lock.locked != 0) << 1;
}

static void
mpsk_rx_tlm (const dp_mpsk_rx_loops_t *l, mpsk_rx_rows_t *r, size_t n)
{
  int32_t id[DP_MPSK_RX_TLM_COLS];
  if (!l->tlm.ctx || !n)
    return;
  const int due = dp_tlm_rows_due (l->tlm.ctx, &l->tlm.symbol, r->at[n - 1]);
  dp_mpsk_rx_tlm_cols (l, id, r->v[0], DP_MPSK_RX_TLM_COLS, due ? n : 0);
  dp_tlm_events (l->tlm.ctx, &l->tlm.symbol, id, DP_MPSK_RX_TLM_COLS, r->at,
                 r->v[0], n);
}

void
dp_mpsk_rx_tlm_flush (const dp_mpsk_rx_loops_t *l, float _Complex y)
{
  mpsk_rx_rows_t r;
  r.at[0] = 0;
  dp_mpsk_rx_tlm_row (l, y, r.v[0]);
  mpsk_rx_tlm (l, &r, 1);
}

int
dp_mpsk_rx_set_telemetry (dp_mpsk_rx_loops_t *l, dp_tlm_t *tlm,
                          const char *prefix, uint32_t decim)
{
  return dp_mpsk_rx_set_telemetry_on (l, tlm, prefix, decim, DP_TLM_OWN);
}

int
dp_mpsk_rx_set_telemetry_on (dp_mpsk_rx_loops_t *l, dp_tlm_t *tlm,
                             const char *prefix, uint32_t decim, int enable)
{
  if (!tlm) /* detach the receiver AND the timing loop */
    {
      l->tlm.ctx = NULL;
      (void)dp_ratesync_loop_set_telemetry (&l->timing, NULL, prefix, decim);
      return DP_OK;
    }
  const char *p = prefix ? prefix : "rx";
  /* Every name, including the timing loop's "<prefix>.sync", is built before
   * any registration: an overlong prefix refuses with nothing registered. */
  static const char *const sfx[7]
      = { "lock",       "car.e", "car.freq", "car.nco",
          "car.locked", "sym.i", "sym.q" };
  char name[7][DP_TLM_NAME_MAX];
  char sync[DP_TLM_NAME_MAX];
  for (size_t i = 0; i < 7; i++)
    if (dp_tlm_name_join (name[i], p, sfx[i]) != DP_OK)
      return DP_ERR_INVALID;
  if (dp_tlm_name_join (sync, p, "sync") != DP_OK)
    return DP_ERR_INVALID;
  /* One event for both loops: the symbol. The timing loop attaches first: it
   * validates its own names before its first probe, so a refusal from it
   * leaves this loop set untouched too. */
  dp_tlm_event_t ev;
  const int      en = dp_tlm_event_attach (&ev, tlm, enable, p, "symbol");
  if (en < 0)
    return DP_ERR_INVALID; /* no room for the enable, or not one of tlm's */
  int rc
      = dp_ratesync_loop_set_telemetry_on (&l->timing, tlm, sync, decim, en);
  if (rc != DP_OK)
    return rc;
  int id_lock = dp_tlm_probe_on (tlm, name[0], decim, en);
  int id_e    = dp_tlm_probe_on (tlm, name[1], decim, en);
  /* A loop that is off holds a frequency of 0, which would read as "no
     carrier offset": its two frequency probes are not registered, and an
     emit to -1 is dropped. */
  const bool loop_on = l->bn_carrier > 0.0;
  int id_freq = loop_on ? dp_tlm_probe_on (tlm, name[2], decim, en) : -1;
  /* The command that actually drives the LO -- integ + kp*e, not the
     integrator alone. That sum is the frequency the receiver is APPLYING and
     is what a consumer watching a Doppler profile wants; `car.freq` is the
     integrator, i.e. the frequency MEMORY the loop carries, and on a
     ramp the two differ by exactly the proportional term. Publishing only the
     integrator made a correctly-tracking loop look like it was lagging. */
  int id_nco    = loop_on ? dp_tlm_probe_on (tlm, name[3], decim, en) : -1;
  int id_locked = dp_tlm_probe_state (tlm, name[4], en);
  int id_sym_i  = dp_tlm_probe_on (tlm, name[5], decim, en);
  int id_sym_q  = dp_tlm_probe_on (tlm, name[6], decim, en);
  if (id_lock < 0 || id_e < 0 || (loop_on && (id_freq < 0 || id_nco < 0))
      || id_locked < 0 || id_sym_i < 0 || id_sym_q < 0)
    {
      /* Table full: undo the timing loop so nothing is left half-armed. */
      (void)dp_ratesync_loop_set_telemetry (&l->timing, NULL, sync, decim);
      return DP_ERR_INVALID;
    }
  for (size_t i = 0; i < sizeof l->tlm.id_block / sizeof *l->tlm.id_block; i++)
    l->tlm.id_block[i] = -1; /* a composer's, which names them itself */
  l->tlm.id_sym_i  = id_sym_i;
  l->tlm.id_sym_q  = id_sym_q;
  l->tlm.id_lock   = id_lock;
  l->tlm.id_e      = id_e;
  l->tlm.id_freq   = id_freq;
  l->tlm.id_nco    = id_nco;
  l->tlm.id_locked = id_locked;
  l->tlm.symbol    = ev;
  l->tlm.ctx       = tlm; /* set last: emit sites gate on ctx */
  return DP_OK;
}

/* ── Serializable state — the loops ────────────────────────────────────────
 *
 * Scalars, then two self-validating children (timing loop, carrier loop
 * filter). `freq_scale` is pure config — restored by the
 * owner's create() and never packed.
 *
 * There used to be a third child, the Costas arm's boxcar, packed
 * unconditionally even though only one tap filled it. gh-768 removed the arm,
 * so the choice it forced (a fixed layout carrying an unused child, versus a
 * layout that changed shape with the tap) no longer exists. */

/* freq_ctrl, car_error, lock */
#define DP_MRX_DOUBLES 3
/* sym_count, have_prev_idx, prev_idx, lock_time */
#define DP_MRX_U64S 4

size_t
dp_mpsk_rx_loops_state_bytes (const dp_mpsk_rx_loops_t *l)
{
  return sizeof (dp_state_hdr_t) + DP_MRX_DOUBLES * sizeof (double)
         + DP_MRX_U64S * sizeof (uint64_t)
         + 2 * sizeof (uint32_t) /* car_lock cnt/locked */
         + 2 * sizeof (uint32_t) /* blk_len, blk_n */
         + 2 * sizeof (double)   /* blk_num, blk_den */
         + dp_ratesync_loop_state_bytes (&l->timing)
         + dp_loop_filter_state_bytes (&l->car_lf);
}

void
dp_mpsk_rx_loops_get_state (const dp_mpsk_rx_loops_t *l, void *blob)
{
  const size_t total = dp_mpsk_rx_loops_state_bytes (l);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, DP_MPSK_RX_LOOPS_STATE_MAGIC, DP_MPSK_RX_LOOPS_STATE_VERSION,
            total);
  dp_w_f64 (&w, l->freq_ctrl);
  dp_w_f64 (&w, l->car_error);
  dp_w_f64 (&w, l->lock);
  dp_w_u64 (&w, (uint64_t)l->sym_count);
  dp_w_u64 (&w, (uint64_t)(l->have_prev_idx ? 1u : 0u));
  dp_w_u64 (&w, (uint64_t)l->prev_idx);
  /* -1 (never locked) round-trips as a two's-complement u64. */
  dp_w_u64 (&w, (uint64_t)l->lock_time);
  dp_w_u32 (&w, l->car_lock.cnt);
  dp_w_u32 (&w, (uint32_t)l->car_lock.locked);
  dp_w_u32 (&w, l->blk_len); /* a reject key: it is the owner's config */
  dp_w_u32 (&w, l->blk_n);
  dp_w_f64 (&w, l->blk_num);
  dp_w_f64 (&w, l->blk_den);

  char *p = (char *)blob + w.off;
  dp_ratesync_loop_get_state (&l->timing, p);
  p += dp_ratesync_loop_state_bytes (&l->timing);
  dp_loop_filter_get_state (&l->car_lf, p);
}

int
dp_mpsk_rx_loops_set_state (dp_mpsk_rx_loops_t *l, const void *blob)
{
  const size_t total = dp_mpsk_rx_loops_state_bytes (l);
  int rc = dp_state_validate (blob, total, DP_MPSK_RX_LOOPS_STATE_MAGIC,
                              DP_MPSK_RX_LOOPS_STATE_VERSION);
  if (rc != DP_OK)
    return rc;

  /* DECODE the loops' own fields, restore both CHILDREN, then COMMIT the
     fields, so a refused child never leaves them holding the blob's values
     (doppler#2104). A carrier-filter refusal after the timing loop took its
     part is the two-child case #2104's transaction covers. */
  dp_reader_t r             = dp_reader_init (blob, total);
  r.off                     = sizeof (dp_state_hdr_t);
  const double   freq_ctrl  = dp_r_f64 (&r);
  const double   car_error  = dp_r_f64 (&r);
  const double   lock       = dp_r_f64 (&r);
  const size_t   sym_count  = (size_t)dp_r_u64 (&r);
  const uint64_t flags      = dp_r_u64 (&r);
  const unsigned prev_idx   = (unsigned)dp_r_u64 (&r);
  const int64_t  lock_time  = (int64_t)dp_r_u64 (&r);
  const uint32_t car_cnt    = dp_r_u32 (&r);
  const int      car_locked = (int)dp_r_u32 (&r);
  const uint32_t blk_len    = dp_r_u32 (&r);
  const uint32_t blk_n      = dp_r_u32 (&r);
  const double   blk_num    = dp_r_f64 (&r);
  const double   blk_den    = dp_r_f64 (&r);
  /* What looks leave: a count inside the block, |num| <= den, and nothing at
     a block's start or with the block lock off. */
  if (blk_len != l->blk_len || (blk_len ? blk_n >= blk_len : blk_n != 0)
      || !(isfinite (blk_num) && isfinite (blk_den))
      || !(fabs (blk_num) <= blk_den * (1.0 + 1e-12))
      || (blk_n == 0 && blk_den != 0.0))
    return DP_ERR_INVALID;

  const char *p = (const char *)blob + r.off;
  rc            = dp_ratesync_loop_set_state (&l->timing, p);
  if (rc != DP_OK)
    return rc;
  p += dp_ratesync_loop_state_bytes (&l->timing);
  rc = dp_loop_filter_set_state (&l->car_lf, p);
  if (rc != DP_OK)
    return rc;

  l->freq_ctrl       = freq_ctrl;
  l->car_error       = car_error;
  l->lock            = lock;
  l->sym_count       = sym_count;
  l->prev_idx        = prev_idx;
  l->lock_time       = lock_time;
  l->have_prev_idx   = (flags & 1u) ? 1 : 0;
  l->car_lock.cnt    = car_cnt;
  l->car_lock.locked = car_locked;
  l->blk_n           = blk_n;
  l->blk_num         = blk_num;
  l->blk_den         = blk_den;
  return DP_OK;
}

/* ==================================================================
 * MpskReceiver — one front end (complex or real) plus those loops
 * ================================================================== */

/* The cascade both front ends own, reached without knowing which one it is.
   Every accessor that only wants the RateConverter goes through here, so the
   tag is read in one place rather than copied into each of them. */
static dp_RateConverter_state_t *
mpsk_rx_fe_rc (const dp_mpsk_receiver_state_t *s)
{
  return s->real ? s->fe.r->rc : s->fe.c->rc;
}

/* Inputs a block takes at most, and room for the terminal outputs of one: a
   symbol's, and those its last input can add. */
#define MPSK_RX_BLOCK 512u
#define MPSK_RX_OUTS 16u
/* The fewest inputs worth asking how long the controls stand still: with
   fewer, the asking costs what the block saves. validate_resample_call_length,
   gcc and clang on Zen 5 and on a Snapdragon X2. */
#ifndef MPSK_RX_BLOCK_MIN
#define MPSK_RX_BLOCK_MIN 4u
#endif

/* One construction body. `real` decides three things and nothing else: which
   bound `sps` (and therefore a derived `m_out`) must clear, which front end is
   built and with what tuning law, and what the LO's own rate is. Every
   derivation, every validator and the whole loop setup is shared — which is
   the point of the collapse, because a rule that exists twice is a rule free
   to drift (docs/design/mpsk.md §12.1). */
static dp_mpsk_receiver_state_t *
mpsk_rx_create_impl (int real, int m, double sps, size_t m_out, int pulse,
                     double rrc_beta, int rrc_span, double bn_carrier,
                     double zeta, double bn_timing, double lock_thresh,
                     double init_norm_freq, int differential,
                     size_t num_phases, int agc, double bn_agc_ratio, int ted)
{
  if (m != 2 && m != 4 && m != 8)
    return NULL; /* only BPSK / QPSK / 8PSK */
  if (ted != DP_RATESYNC_TED_GARDNER && ted != DP_RATESYNC_TED_DTTL)
    return NULL;
  /* DTTL decides each rail by its sign. That is the nearest decision for
     BPSK and QPSK and not for 8PSK, so the decision-directed error is wrong
     at m = 8 (async-dsss-receiver-measurements.md D9 §1). */
  if (ted == DP_RATESYNC_TED_DTTL && m == 8)
    return NULL;
  /* BPSK at the carrier loop's lock is on the real rail alone, and the DTTL
     on both would take half its noise from the other (doppler#3598). */
  if (ted == DP_RATESYNC_TED_DTTL && m == 2)
    ted = DP_RATESYNC_TED_DTTL_INPHASE;
  if (pulse != DP_MPSK_RX_PULSE_IANDD && pulse != DP_MPSK_RX_PULSE_RRC)
    return NULL;

  /* Derive what is not a design axis (doppler#644). Zero asks for the
     object's own answer; every validator below previously REJECTED zero, so
     no working call site can be relying on it. The derivation runs BEFORE the
     validation so a derived value is checked by the same guards a supplied
     one is — a rule that produced an invalid answer must still be caught.

     The ONE difference between the faces is the rate handed to the m_out
     rule: the real cascade sits behind the R2C halfband and therefore sees
     `sps/2`, strictly. That is how design/mpsk.md §8's second rule falls out
     of the shared one instead of being a second rule to keep in step. */
  if (m_out == 0u)
    m_out = real ? dp_mpsk_rx_derive_m_out (0.5 * sps, 1) /* sps > 2*m_out */
                 : dp_mpsk_rx_derive_m_out (sps, 0);      /* sps >= m_out  */
  if (zeta == 0.0)
    zeta = DP_MPSK_RX_ZETA_DEFAULT;
  if (num_phases == 0u)
    num_phases = DP_MPSK_RX_NUM_PHASES_DEFAULT;
  if (lock_thresh == 0.0)
    lock_thresh = DP_MPSK_RX_LOCK_THRESH_DEFAULT;
  if (bn_agc_ratio == 0.0)
    bn_agc_ratio = DP_MPSK_RX_AGC_RATIO_DEFAULT;
  /* Written as !(x >= y) so a NaN parameter is rejected, not accepted. The
     real face's bound is 2*m_out and strict: the cascade behind the R2C
     halfband runs at twice the overall rate, and Ddcr requires that below
     0.5. */
  const int sps_ok = real ? dp_mpsk_rx_m_out_ok (0.5 * sps, m_out, 1)
                          : dp_mpsk_rx_m_out_ok (sps, m_out, 0);
  if (!sps_ok || !(rrc_beta >= 0.0) || !(rrc_beta <= 1.0)
      || rrc_span < 1
      /* The loop filter's own domain, once per loop (doppler#2103). */
      || !dp_loop_filter_params_ok (bn_carrier, zeta, 1.0)
      || !dp_loop_filter_params_ok (bn_timing, zeta, 1.0) || num_phases < 2u
      || (num_phases & (num_phases - 1u)) != 0u
      /* An AGC at or above the bandwidth of a loop it feeds corrects the
         excursions that loop is producing; the two then integrate against
         each other. The invariant is structural rather than advisory. */
      || !(bn_agc_ratio > 0.0) || !(bn_agc_ratio < 1.0))
    return NULL;

  dp_mpsk_receiver_state_t *rx = calloc (1, sizeof (*rx));
  if (!rx)
    return NULL;
  rx->real = real ? 1 : 0;

  /* Both LOs use the conjugate convention of the old carrier_nda NCO: a
     carrier at +f is brought to DC by tuning the LO to -f. init_norm_freq
     keeps its caller-facing meaning (the carrier offset to remove) on both
     faces, so the sign flips exactly here and nowhere else.

     Ddcr's law carries two more terms, and they are its contract rather than
     a guess (ddcr_core.h): its LO runs at the INTERMEDIATE rate (fs_in/2) and
     the R2C halfband has an fs/4 shift baked in, so tuning a real tone at
     input-normalised f_c to DC is norm_freq = -(2*f_c + 0.5). Differentiating
     that gives the 0.5 the readbacks below carry — a deviation of d at the
     intermediate rate is d/2 in input-normalised terms. */
  if (real)
    rx->fe.r = dp_ddcr_create_matched (
        -(2.0 * init_norm_freq + 0.5), (double)m_out / sps, pulse, rrc_beta,
        (size_t)rrc_span, (double)m_out, num_phases);
  else
    rx->fe.c = dp_ddc_create_matched (-init_norm_freq, (double)m_out / sps,
                                      pulse, rrc_beta, (size_t)rrc_span,
                                      (double)m_out, num_phases);
  if (!(real ? (void *)rx->fe.r : (void *)rx->fe.c))
    {
      free (rx);
      return NULL;
    }
  /* One strobe per input (doppler#3289): the front end's steered rate is
     held at dp_ratesync_rate_bound(m_out), the derivation there. The nominal
     rate is under it, which the binding below asserts (doppler#3408). */
  (real ? rx->fe.r->rc : rx->fe.c->rc)->ctrl_rate_max
      = dp_ratesync_rate_bound (m_out);
  rx->centre_freq = init_norm_freq;

  /* A complex front end mixes at the input rate, so the LO sees `sps` samples
     per symbol; the real one's halfband decimates 2:1 first, so its LO sees
     `sps/2`. That is the whole reason dp_mpsk_rx_loops_init() takes lo_sps
     separately from sps rather than assuming they are equal. */
  dp_mpsk_rx_loops_init (&rx->l, m, sps, real ? 0.5 * sps : sps, m_out,
                         bn_carrier, zeta, bn_timing, bn_agc_ratio, ted,
                         lock_thresh, differential);
  dp_ratesync_loop_bind_cascade (&rx->l.timing, mpsk_rx_fe_rc (rx));

  /* The cascade sizes its buffers on use. One block of zeros does it here, so
     that no push allocates (doppler#2504). */
  float _Complex block[MPSK_RX_BLOCK] = { 0 }, out[MPSK_RX_BLOCK];
  (void)dp_RateConverter_execute (mpsk_rx_fe_rc (rx), block, MPSK_RX_BLOCK,
                                  out, MPSK_RX_BLOCK);
  dp_RateConverter_reset (mpsk_rx_fe_rc (rx));

  /* The front end levels itself so the TED's construct-time slope means what
     it says. With both loops off there is nothing to be slower than, so the
     derived AGC bandwidth is zero and enable_agc declines -- the receiver is
     then simply un-levelled.

     The wedge goes in the same place on both faces: inside the cascade,
     before the terminal matched stage. Behind the halfband on the real face,
     the AGC therefore sees the analytic signal at the intermediate rate,
     which is also where the noise has already been filtered -- so the level
     it sets does not depend on how far the front end oversamples. */
  if (agc)
    (void)dp_RateConverter_enable_agc (
        mpsk_rx_fe_rc (rx),
        dp_mpsk_rx_agc_bn (bn_carrier, bn_timing, bn_agc_ratio),
        DP_MPSK_RX_AGC_ALPHA);
  return rx;
}

dp_mpsk_receiver_state_t *
dp_mpsk_receiver_create (int m, double sps, size_t m_out, int pulse,
                         double rrc_beta, int rrc_span, double bn_carrier,
                         double zeta, double bn_timing, double lock_thresh,
                         double init_norm_freq, int differential,
                         size_t num_phases, int agc, double bn_agc_ratio)
{
  return mpsk_rx_create_impl (0, m, sps, m_out, pulse, rrc_beta, rrc_span,
                              bn_carrier, zeta, bn_timing, lock_thresh,
                              init_norm_freq, differential, num_phases, agc,
                              bn_agc_ratio, DP_RATESYNC_TED_GARDNER);
}

dp_mpsk_receiver_state_t *
dp__mpsk_receiver_create_ted (int m, double sps, size_t m_out, int pulse,
                              double rrc_beta, int rrc_span, double bn_carrier,
                              double zeta, double bn_timing,
                              double lock_thresh, double init_norm_freq,
                              int differential, size_t num_phases, int agc,
                              double bn_agc_ratio, int ted)
{
  return mpsk_rx_create_impl (0, m, sps, m_out, pulse, rrc_beta, rrc_span,
                              bn_carrier, zeta, bn_timing, lock_thresh,
                              init_norm_freq, differential, num_phases, agc,
                              bn_agc_ratio, ted);
}

int
dp__mpsk_receiver_set_block_lock (dp_mpsk_receiver_state_t *state,
                                  uint32_t len, double pfa, uint32_t n_up,
                                  uint32_t n_down)
{
  if (state->l.m != 2 || len < 2 || len > DP_CARRIER_NDA_BLOCK_MAX_LEN
      || !(pfa > 0.0 && pfa < 0.5) || n_up == 0 || n_down == 0)
    return DP_ERR_INVALID;
  const double thr = dp_det_ratio_threshold (pfa, (int)len);
  state->l.blk_len = len;
  dp_lockdet_configure (&state->l.car_lock, thr, thr, n_up, n_down);
  dp_mpsk_rx_lock_reset (&state->l);
  return DP_OK;
}

dp_mpsk_receiver_state_t *
dp_mpsk_receiver_create_real (int m, double sps, size_t m_out, int pulse,
                              double rrc_beta, int rrc_span, double bn_carrier,
                              double zeta, double bn_timing,
                              double lock_thresh, double init_norm_freq,
                              int differential, size_t num_phases, int agc,
                              double bn_agc_ratio)
{
  return mpsk_rx_create_impl (1, m, sps, m_out, pulse, rrc_beta, rrc_span,
                              bn_carrier, zeta, bn_timing, lock_thresh,
                              init_norm_freq, differential, num_phases, agc,
                              bn_agc_ratio, DP_RATESYNC_TED_GARDNER);
}

double
dp_mpsk_receiver_get_agc_gain_db (const dp_mpsk_receiver_state_t *state)
{
  return dp_RateConverter_agc_gain_db (mpsk_rx_fe_rc (state));
}

/* The Hz face. A pure delegate -- but the conversion it performs is the
   whole reason it exists, so it is written out
   rather than inlined into the call: `sps` is a RATIO the caller should never
   have had to compute, and the LO centre is a normalised frequency they
   should never have had to express. Both are derived here, once, from units
   somebody reading a capture actually has.

   The two refusals are worth their lines. A non-positive rate makes `sps`
   undefined or negative, and a carrier outside Nyquist is a mis-stated
   capture rather than a tuning request -- returning NULL for either says so
   at construction instead of at the first strobe that lands nowhere. */
dp_mpsk_receiver_state_t *
dp_mpsk_receiver_create_bpsk (double sample_rate_hz, double symbol_rate_hz,
                              double carrier_freq_hz, int pulse,
                              double rrc_beta, int rrc_span, double bn_carrier,
                              double bn_timing, int differential, int agc)
{
  if (!(sample_rate_hz > 0.0) || !(symbol_rate_hz > 0.0))
    return NULL;
  if (fabs (carrier_freq_hz) >= 0.5 * sample_rate_hz)
    return NULL;
  return dp_mpsk_receiver_create (
      2,                                          /* m -- the type says it */
      sample_rate_hz / symbol_rate_hz, 0u,        /* m_out        -> derived */
      pulse, rrc_beta, rrc_span, bn_carrier, 0.0, /* zeta  -> derived */
      bn_timing, 0.0,                             /* lock_thresh -> derived */
      carrier_freq_hz / sample_rate_hz, differential, 0u, /* num_phases */
      agc, 0.0); /* bn_agc_ratio -> derived */
}

void
dp_mpsk_receiver_destroy (dp_mpsk_receiver_state_t *state)
{
  if (!state)
    return;
  if (state->real)
    dp_ddcr_destroy (state->fe.r);
  else
    dp_ddc_destroy (state->fe.c);
  free (state);
}

void
dp_mpsk_receiver_reset (dp_mpsk_receiver_state_t *state)
{
  if (state->real)
    dp_ddcr_reset (state->fe.r);
  else
    dp_ddc_reset (state->fe.c);
  dp_mpsk_rx_loops_reset (&state->l);
  dp_tlm_event_restart (state->l.tlm.ctx, &state->l.tlm.symbol);
}

/* ── the block API: one body per verb, two input types ─────────────────────
 *
 * `real` arrives as a LITERAL from each entry point below, so the dtype and
 * front-end branches fold away. Written once rather than copied per face
 * because two copies of this loop is exactly the drift the collapse removes:
 * the previous real-input twin's steps() had already grown its own telemetry
 * hoist, its own capacity guard and its own comment about both. */

/* dp_mpsk_receiver_step_ted() with each output's place kept (doppler#3177):
   the same push (the tap form's, through the one ddc_push_impl) and the one
   fold, so the symbol is the same bit for bit. The strobe's time is the
   emitted output's place on this sample's input clock. The complex face
   alone: the real one's R2C stage has no place to report yet (#3564). */
JM_FORCEINLINE static int
mpsk_rx_step_at (dp_mpsk_receiver_state_t *s, const float _Complex *x,
                 size_t i, float _Complex *y, double *t, double decim,
                 double gd)
{
  float _Complex ys[DP_RATESYNC_FOLD_MAX];
  double       pos[DP_RATESYNC_FOLD_MAX];
  double       p = NAN;
  const size_t n = dp__ddc_execute_ctrl_push_pos (
      s->fe.c, x[i], s->l.timing.ctrl, s->l.freq_ctrl, ys, pos,
      DP_RATESYNC_FOLD_MAX);
  const int took = dp_mpsk_rx_fold (&s->l, ys, n, y, s->l.timing.ted, pos, &p);
  *t             = (double)i + dp__RateConverter_pos_to_input (p, decim, gd);
  return took;
}

/* How far a call has got. */
typedef struct
{
  size_t at;      /* inputs taken        */
  size_t emitted; /* and symbols written */
} mpsk_rx_run_t;

/* Both controls move on a strobe and stand still up to the next one, so the
   front end takes the inputs up to it, of the *n there are, in a block.
   Returns its terminal outputs, and in *n the inputs. A function of its own:
   its scratch is then no cost to a call too short for it. */
DP_ONE_BODY static size_t
mpsk_rx_block (dp_mpsk_receiver_state_t *s, const void *x, size_t *n,
               float _Complex *ys)
{
  float _Complex mix[MPSK_RX_BLOCK];
  const size_t most = MPSK_RX_OUTS - DP_RATESYNC_FOLD_MAX + 1u;
  size_t       k    = dp_ratesync_loop_outputs_to_strobe (&s->l.timing);
  k                 = k < most ? k : most;
  *n                = *n < MPSK_RX_BLOCK ? *n : MPSK_RX_BLOCK;
  return s->real ? dp__ddcr_push_until (s->fe.r, x, n, k, s->l.timing.ctrl,
                                        s->l.freq_ctrl, mix, ys, MPSK_RX_OUTS)
                 : dp__ddc_push_until (s->fe.c, x, n, k, s->l.timing.ctrl,
                                       s->l.freq_ctrl, mix, ys, MPSK_RX_OUTS);
}

/* The front end on the next inputs of x[*i, to): a block, or one where too
   few are left for a block. Returns its terminal outputs, and moves *i. */
JM_FORCEINLINE static size_t
mpsk_rx_ahead (dp_mpsk_receiver_state_t *s, const void *x, size_t to,
               size_t *i, float _Complex *ys, int real)
{
  const size_t at = *i;
  /* Laid out of the way: it is a call in any case, and a short call is all
     in what follows. */
  if (JM_UNLIKELY (to - at >= MPSK_RX_BLOCK_MIN))
    {
      size_t       n   = to - at;
      const size_t got = mpsk_rx_block (
          s,
          real ? (const void *)((const float *)x + at)
               : (const void *)((const float _Complex *)x + at),
          &n, ys);
      *i = at + n;
      return got;
    }
  *i = at + 1u;
  return real ? dp_ddcr_execute_ctrl_push_tap2 (
                    s->fe.r, ((const float *)x)[at], s->l.timing.ctrl,
                    s->l.freq_ctrl, ys, DP_RATESYNC_FOLD_MAX, NULL, NULL, NULL,
                    NULL)
              : dp_ddc_execute_ctrl_push_tap2 (
                    s->fe.c, ((const float _Complex *)x)[at], s->l.timing.ctrl,
                    s->l.freq_ctrl, ys, DP_RATESYNC_FOLD_MAX, NULL, NULL, NULL,
                    NULL);
}

/* The inputs from run->at on, until `to` or until the rows are full; returns
   the rows. No probe in it and nothing that asks for one: with telemetry
   attached or not, the same machine code runs. The bodies below are its
   faces. `at` is NULL, or receives where each symbol's strobe was. */
JM_FORCEINLINE static size_t
mpsk_rx_run (dp_mpsk_receiver_state_t *state, const void *x, size_t to,
             float _Complex *out, size_t max_out, mpsk_rx_run_t *run,
             mpsk_rx_rows_t *rows, dp_tlm_want_t *want, int real, double *at,
             double decim, double gd)
{
  size_t i = run->at, emitted = run->emitted, r = 0;
  while (i < to)
    {
      float _Complex y = 0.0f; /* written when a symbol comes out */
      double t         = 0.0;
      int    took;
      if (at)
        took = mpsk_rx_step_at (state, (const float _Complex *)x, i++, &y, &t,
                                decim, gd);
      else
        {
          /* A block holds one strobe at most, and on its last input. */
          float _Complex ys[MPSK_RX_OUTS];
          const size_t n = mpsk_rx_ahead (state, x, to, &i, ys, real);
          took = dp_mpsk_rx_fold (&state->l, ys, n, &y, state->l.timing.ted,
                                  NULL, NULL);
        }
      if (!took)
        continue;
      if (emitted < max_out)
        {
          if (at)
            at[emitted] = t;
          out[emitted++] = y;
        }
      if (!dp_tlm_wanted (want, i - 1, mpsk_rx_flags (&state->l)))
        continue;
      rows->at[r] = i - 1;
      dp_mpsk_rx_tlm_row (&state->l, y, rows->v[r]);
      if (++r == want->rows)
        break;
    }
  run->at      = i;
  run->emitted = emitted;
  return r;
}

/* steps() and bits() call these, and each is one body: they give one stream
   of symbols. */
DP_ONE_BODY static size_t
mpsk_rx_run_complex (dp_mpsk_receiver_state_t *state, const void *x, size_t to,
                     float _Complex *out, size_t max_out, mpsk_rx_run_t *run,
                     mpsk_rx_rows_t *rows, dp_tlm_want_t *want)
{
  return mpsk_rx_run (state, x, to, out, max_out, run, rows, want, 0, NULL,
                      0.0, 0.0);
}

DP_ONE_BODY static size_t
mpsk_rx_run_real (dp_mpsk_receiver_state_t *state, const void *x, size_t to,
                  float _Complex *out, size_t max_out, mpsk_rx_run_t *run,
                  mpsk_rx_rows_t *rows, dp_tlm_want_t *want)
{
  return mpsk_rx_run (state, x, to, out, max_out, run, rows, want, 1, NULL,
                      0.0, 0.0);
}

DP_ONE_BODY static size_t
mpsk_rx_run_at (dp_mpsk_receiver_state_t *state, const void *x, size_t to,
                float _Complex *out, size_t max_out, mpsk_rx_run_t *run,
                mpsk_rx_rows_t *rows, dp_tlm_want_t *want, double *at)
{
  /* The conversion's two constants, read once a call: neither moves while the
     cascade's plan stands, and nothing in a call re-plans it. */
  const dp_RateConverter_state_t *rc = mpsk_rx_fe_rc (state);
  return mpsk_rx_run (state, x, to, out, max_out, run, rows, want, 0, at,
                      dp__RateConverter_pre_decim (rc),
                      dp_RateConverter_get_group_delay (rc));
}

/* Inputs [from, to) of a block the caller has counted, and what they report.
   The state and `at` choose the face. */
static size_t
mpsk_rx_symbols (dp_mpsk_receiver_state_t *state, const void *x, size_t from,
                 size_t to, float _Complex *out, size_t max_out, double *at)
{
  mpsk_rx_run_t  run = { .at = from };
  mpsk_rx_rows_t rows;
  const int32_t  id[2]
      = { state->l.tlm.id_locked, state->l.timing.tlm.id_locked };
  while (run.at < to)
    {
      dp_tlm_want_t want
          = dp_tlm_want (state->l.tlm.ctx, &state->l.tlm.symbol, run.at, to,
                         id, 2, mpsk_rx_flags (&state->l));
      const size_t r = state->real
                           ? mpsk_rx_run_real (state, x, to, out, max_out,
                                               &run, &rows, &want)
                       : at ? mpsk_rx_run_at (state, x, to, out, max_out, &run,
                                              &rows, &want, at)
                            : mpsk_rx_run_complex (state, x, to, out, max_out,
                                                   &run, &rows, &want);
      mpsk_rx_tlm (&state->l, &rows, r);
      dp_tlm_left (state->l.tlm.ctx, &state->l.tlm.symbol, &want);
    }
  return run.emitted;
}

static size_t
mpsk_rx_steps (dp_mpsk_receiver_state_t *state, const void *x, size_t x_len,
               float _Complex *out, size_t max_out, double *at)
{
  dp_tlm_event_take (state->l.tlm.ctx, &state->l.tlm.symbol, x_len);
  return mpsk_rx_symbols (state, x, 0, x_len, out, max_out, at);
}

/* Inputs a run of bits() takes: at most as many symbols, on the stack. */
#define MPSK_BITS_RUN 256u

/* steps(), and each symbol decided. */
static size_t
mpsk_rx_bits (dp_mpsk_receiver_state_t *state, const void *x, size_t x_len,
              uint8_t *out, size_t max_out)
{
  size_t emitted = 0;
  float _Complex y[MPSK_BITS_RUN];
  dp_tlm_event_take (state->l.tlm.ctx, &state->l.tlm.symbol, x_len);
  for (size_t from = 0; from < x_len; from += MPSK_BITS_RUN)
    {
      const size_t left = x_len - from;
      const size_t to   = from + (left < MPSK_BITS_RUN ? left : MPSK_BITS_RUN);
      const size_t n
          = mpsk_rx_symbols (state, x, from, to, y, MPSK_BITS_RUN, NULL);
      for (size_t k = 0; k < n; k++)
        {
          uint8_t bits[3];
          int     nb = dp_mpsk_rx_symbol_to_bits (&state->l, y[k], bits);
          for (int b = 0; b < nb && emitted < max_out; b++)
            out[emitted++] = bits[b];
        }
    }
  return emitted;
}

size_t
dp_mpsk_receiver_steps_max_out (dp_mpsk_receiver_state_t *state)
{
  (void)state;
  return 0; /* sps >= m_out >= 2, so symbols <= inputs */
}

size_t
dp_mpsk_receiver_steps (dp_mpsk_receiver_state_t *state,
                        const float _Complex *x, size_t x_len,
                        float _Complex *out, size_t max_out)
{
  return mpsk_rx_steps (state, x, x_len, out, max_out, NULL);
}

size_t
dp__mpsk_receiver_steps_at (dp_mpsk_receiver_state_t *state,
                            const float _Complex *x, size_t x_len,
                            float _Complex *out, double *at, size_t max_out)
{
  /* dp_mpsk_receiver_steps() with `at`: the one body, so the symbols and the
     loops' telemetry are its own. */
  return mpsk_rx_steps (state, x, x_len, out, max_out, at);
}

size_t
dp_mpsk_receiver_steps_real_max_out (dp_mpsk_receiver_state_t *state)
{
  (void)state;
  return 0; /* sps > 2*m_out, so symbols <= inputs */
}

size_t
dp_mpsk_receiver_steps_real (dp_mpsk_receiver_state_t *state, const float *x,
                             size_t x_len, float _Complex *out, size_t max_out)
{
  return mpsk_rx_steps (state, x, x_len, out, max_out, NULL);
}

size_t
dp_mpsk_receiver_bits_max_out (dp_mpsk_receiver_state_t *state, size_t x_len)
{
  /* At most one symbol per input sample (dp_mpsk_receiver_step_ted() says
     why), and log2(M) bits per symbol. The old "0, size to the input" was one
     bit per symbol, which 8PSK at sps below 3 outruns, and the excess bits
     were dropped silently (doppler#2643). */
  return x_len * (size_t)dp_mpsk_bps (state->l.m);
}

size_t
dp_mpsk_receiver_bits (dp_mpsk_receiver_state_t *state,
                       const float _Complex *x, size_t x_len, uint8_t *out,
                       size_t max_out)
{
  return mpsk_rx_bits (state, x, x_len, out, max_out);
}

size_t
dp_mpsk_receiver_bits_real_max_out (dp_mpsk_receiver_state_t *state,
                                    size_t                    x_len)
{
  return dp_mpsk_receiver_bits_max_out (state, x_len);
}

size_t
dp_mpsk_receiver_bits_real (dp_mpsk_receiver_state_t *state, const float *x,
                            size_t x_len, uint8_t *out, size_t max_out)
{
  return mpsk_rx_bits (state, x, x_len, out, max_out);
}

/* ── the frequency accessors: the rate convention, and nothing else ────────
 *
 * The real face's LO runs at the intermediate rate (fs_in/2), so a deviation
 * of d there is d/2 in the input-normalised cycles/sample every caller-facing
 * frequency on this object is quoted in. That factor is the ONLY thing the
 * tag buys here — the estimate itself is the shared loop's. */
static double
mpsk_rx_lo_to_input (const dp_mpsk_receiver_state_t *s)
{
  return s->real ? 0.5 : 1.0;
}

double
dp_mpsk_receiver_get_norm_freq (const dp_mpsk_receiver_state_t *state)
{
  return state->centre_freq
         + mpsk_rx_lo_to_input (state) * dp_mpsk_rx_freq_est (&state->l);
}

double
dp_mpsk_receiver_get_nco_freq (const dp_mpsk_receiver_state_t *state)
{
  /* The instantaneous command includes the proportional nudge, and is held in
     the front end's (conjugate) convention — report the receiver's. */
  return state->centre_freq - mpsk_rx_lo_to_input (state) * state->l.freq_ctrl;
}

/* The centre and the front end's LO it maps to, set together: one mapping
   for set_norm_freq() and for a restore, which carries the centre because
   set_norm_freq() moves it (#2022's rule, doppler#2642) while the LO leaf's
   blob does not carry its frequency. */
static void
mpsk_rx_apply_centre (dp_mpsk_receiver_state_t *state, double val)
{
  state->centre_freq = val;
  if (state->real)
    dp_ddcr_set_norm_freq (state->fe.r, -(2.0 * val + 0.5));
  else
    dp_ddc_set_norm_freq (state->fe.c, -val);
}

void
dp_mpsk_receiver_set_norm_freq (dp_mpsk_receiver_state_t *state, double val)
{
  mpsk_rx_apply_centre (state, val);
  dp_mpsk_rx_set_freq_est (&state->l, 0.0);
}

double
dp_mpsk_receiver_get_lock (const dp_mpsk_receiver_state_t *state)
{
  return state->l.lock;
}

int
dp_mpsk_receiver_get_locked (const dp_mpsk_receiver_state_t *state)
{
  return state->l.car_lock.locked;
}

int
dp_mpsk_receiver_get_sync_locked (const dp_mpsk_receiver_state_t *state)
{
  return state->l.timing.lock.locked;
}

int64_t
dp_mpsk_receiver_get_lock_time (const dp_mpsk_receiver_state_t *state)
{
  return state->l.lock_time;
}

double
dp_mpsk_receiver_get_settle_time (const dp_mpsk_receiver_state_t *state)
{
  const double t = dp_ratesync_loop_settle_time (&state->l.timing);
  if (!(state->l.bn_carrier > 0.0)) /* off: nothing of it settles */
    return t;
  return t
         + dp_loop_filter_settle_time (state->l.bn_carrier, state->l.zeta,
                                       DP_LOOP_FILTER_SETTLE_EPS);
}

double
dp_mpsk_receiver_get_last_error (const dp_mpsk_receiver_state_t *state)
{
  return state->l.car_error;
}

int
dp_mpsk_receiver_set_telemetry (dp_mpsk_receiver_state_t *state, dp_tlm_t *tlm,
                                const char *prefix, uint32_t decim)
{
  return dp_mpsk_receiver_set_telemetry_on (state, tlm, prefix, decim,
                                            DP_TLM_OWN);
}

int
dp_mpsk_receiver_set_telemetry_on (dp_mpsk_receiver_state_t *state,
                                   dp_tlm_t *tlm, const char *prefix,
                                   uint32_t decim, int enable)
{
  /* The front end's AGC under "<prefix>.agc". It is the third loop in this
     receiver and was the only one emitting nothing, which made its settling
     the one thing a caller had to infer rather than read -- see
     dp_mpsk_rx_agc_bn() for why that loop is the slowest of the three and so
     the one that sets how long the receiver takes to become usable.
     Its name is built before the loops register, so a refused prefix leaves
     the receiver exactly as it was. A detach ignores the name. */
  char name[DP_TLM_NAME_MAX] = "";
  if (tlm && dp_tlm_name_join (name, prefix ? prefix : "rx", "agc") != DP_OK)
    return DP_ERR_INVALID;
  int rc = dp_mpsk_rx_set_telemetry_on (&state->l, tlm, prefix, decim, enable);
  if (rc != DP_OK)
    return rc;
  int rc_agc = state->real
                   ? dp_ddcr_set_telemetry (state->fe.r, tlm, name, decim)
                   : dp_ddc_set_telemetry (state->fe.c, tlm, name, decim);
  if (rc_agc != DP_OK) /* fails whole: undo the loops we just attached */
    {
      (void)dp_mpsk_rx_set_telemetry (&state->l, NULL, prefix, decim);
      return rc_agc;
    }
  return DP_OK;
}

double
dp_mpsk_receiver_get_timing_rate (const dp_mpsk_receiver_state_t *state)
{
  return state->l.timing.rate_est;
}

int
dp_mpsk_receiver_get_m (const dp_mpsk_receiver_state_t *state)
{
  return state->l.m;
}

double
dp_mpsk_receiver_get_sps (const dp_mpsk_receiver_state_t *state)
{
  return state->l.sps;
}

size_t
dp_mpsk_receiver_get_m_out (const dp_mpsk_receiver_state_t *state)
{
  return state->l.m_out;
}

/* The derived-parameter readbacks. design/mpsk.md §8.1: everything derived is
   REPORTED, on the same argument as RateConverter.stages — a caller who can
   read back what was chosen can check it. Without these, `0` would be an
   instruction whose result nobody can see. */
double
dp_mpsk_receiver_get_zeta (const dp_mpsk_receiver_state_t *state)
{
  return state->l.zeta;
}

double
dp_mpsk_receiver_get_bn_agc_ratio (const dp_mpsk_receiver_state_t *state)
{
  return state->l.bn_agc_ratio;
}

double
dp_mpsk_receiver_get_lock_thresh (const dp_mpsk_receiver_state_t *state)
{
  return state->l.car_lock.up_thresh;
}

double
dp_mpsk_receiver_get_lock_drop_thresh (const dp_mpsk_receiver_state_t *state)
{
  return state->l.car_lock.down_thresh;
}

double
dp_mpsk_receiver_get_sync_lock_thresh (const dp_mpsk_receiver_state_t *state)
{
  return state->l.timing.lock.up_thresh;
}

double
dp_mpsk_receiver_get_sync_lock_drop_thresh (
    const dp_mpsk_receiver_state_t *state)
{
  return state->l.timing.lock.down_thresh;
}

dp_lockdet_rule_t
dp_mpsk_receiver_get_lock_rule (const dp_mpsk_receiver_state_t *state)
{
  return dp_lockdet_rule (&state->l.car_lock);
}

dp_lockdet_rule_t
dp_mpsk_receiver_get_sync_lock_rule (const dp_mpsk_receiver_state_t *state)
{
  return dp_lockdet_rule (&state->l.timing.lock);
}

size_t
dp_mpsk_receiver_get_num_phases (const dp_mpsk_receiver_state_t *state)
{
  return mpsk_rx_fe_rc (state)->num_phases;
}

int
dp_mpsk_receiver_get_clipped (const dp_mpsk_receiver_state_t *state)
{
  return (state->real ? dp_ddcr_get_clipped (state->fe.r)
                      : dp_ddc_get_clipped (state->fe.c))
             ? 1
             : 0;
}

/* ── Serializable state — two children, no scalars of our own ───────────────
 *
 * One triplet over both faces: the layout is [hdr][front end][loops] either
 * way, and only the front end's own child blob differs in size and content.
 * The `real` tag is config — create() restores it — so it is not packed; what
 * carries it across the wire is the ENVELOPE MAGIC, which is keyed on the
 * face precisely so a complex blob handed to a real receiver is refused by
 * name here rather than reinterpreted or caught three levels down. */

static size_t
mpsk_rx_fe_state_bytes (const dp_mpsk_receiver_state_t *s)
{
  return s->real ? dp_ddcr_state_bytes (s->fe.r)
                 : dp_ddc_state_bytes (s->fe.c);
}

static uint32_t
mpsk_rx_state_magic (const dp_mpsk_receiver_state_t *s)
{
  return s->real ? DP_MPSK_RECEIVER_R_STATE_MAGIC
                 : DP_MPSK_RECEIVER_STATE_MAGIC;
}

static uint16_t
mpsk_rx_state_version (const dp_mpsk_receiver_state_t *s)
{
  return s->real ? DP_MPSK_RECEIVER_R_STATE_VERSION
                 : DP_MPSK_RECEIVER_STATE_VERSION;
}

size_t
dp_mpsk_receiver_state_bytes (const dp_mpsk_receiver_state_t *s)
{
  return sizeof (dp_state_hdr_t) + sizeof (double) + mpsk_rx_fe_state_bytes (s)
         + dp_mpsk_rx_loops_state_bytes (&s->l);
}

void
dp_mpsk_receiver_get_state (const dp_mpsk_receiver_state_t *s, void *blob)
{
  const size_t total = dp_mpsk_receiver_state_bytes (s);
  dp_writer_t  w     = dp_writer_init (blob, total);
  dp_w_hdr (&w, mpsk_rx_state_magic (s), mpsk_rx_state_version (s), total);
  dp_w_f64 (&w, s->centre_freq);
  char *p = (char *)blob + w.off;
  if (s->real)
    dp_ddcr_get_state (s->fe.r, p);
  else
    dp_ddc_get_state (s->fe.c, p);
  p += mpsk_rx_fe_state_bytes (s);
  dp_mpsk_rx_loops_get_state (&s->l, p);
}

int
dp_mpsk_receiver_set_state (dp_mpsk_receiver_state_t *s, const void *blob)
{
  const size_t total = dp_mpsk_receiver_state_bytes (s);
  int          rc    = dp_state_validate (blob, total, mpsk_rx_state_magic (s),
                                          mpsk_rx_state_version (s));
  if (rc != DP_OK)
    return rc;
  dp_reader_t r       = dp_reader_init (blob, total);
  r.off               = sizeof (dp_state_hdr_t);
  const double centre = dp_r_f64 (&r);
  const char  *p      = (const char *)blob + r.off;
  rc                  = s->real ? dp_ddcr_set_state (s->fe.r, p)
                                : dp_ddc_set_state (s->fe.c, p);
  if (rc != DP_OK)
    return rc;
  p += mpsk_rx_fe_state_bytes (s);
  rc = dp_mpsk_rx_loops_set_state (&s->l, p);
  if (rc != DP_OK)
    return rc;
  /* Last, once both children accepted: the centre, and the LO it maps to,
     which the front end's blob restored at the target's own frequency. */
  mpsk_rx_apply_centre (s, centre);
  dp_tlm_event_restart (s->l.tlm.ctx, &s->l.tlm.symbol);
  return DP_OK;
}
