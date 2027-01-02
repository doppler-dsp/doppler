/**
 * @file async_dsss_pool_core.c
 * @brief AsyncDsssPool: N receivers, one controller. See
 *        async_dsss_pool_core.h for the rules and
 *        docs/design/async-dsss-receiver.md §8 for why.
 */
#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/async_dsss_pool/async_dsss_pool_private.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/correlation/correlation_core.h"
#include "doppler/correlator/correlator_private.h"
#include "doppler/dp_tlm/dp_tlm_private.h"
#include "doppler/dsss_receiver/bpsk_only_private.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What `threads` runs as: the online cores for 0, and never more workers
   than tasks: push() hands out one receiver a task, and the search beside
   them is one more. With one receiver the two never run together. */
static int
effective_threads (int threads, size_t n_receivers)
{
  long t = threads;
  if (t == 0)
    {
      t = dp_cpu_count ();
      if (t < 1)
        t = 1;
    }
  const size_t tasks = n_receivers > 1 ? n_receivers + 1 : 1;
  if ((size_t)t > tasks)
    t = (long)tasks;
  return (int)t;
}

/* The receivers' telemetry while the workers run: a lane each, and which
   probes of the context are whose. */
struct dp_async_dsss_pool_lanes
{
  size_t        events; /* a lane's room, in events an enable              */
  int           fit;    /* the lanes hold what this push can write         */
  uint32_t      known;  /* the context's probes when on[] was made          */
  size_t        n_on;   /* probes of the receivers, on[]; on[i] is of[i]'s */
  uint16_t      on[DP_TLM_MAX_PROBES];
  uint8_t       of[DP_TLM_MAX_PROBES];
  dp_tlm_lane_t lane[DP_ASYNC_DSSS_POOL_MAX_RECEIVERS];
  /* Where each period of the group ended in the lane. */
  size_t mark[DP_ASYNC_DSSS_POOL_MAX_RECEIVERS]
             [DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN];
};

static void
lanes_destroy (dp_async_dsss_pool_state_t *s)
{
  if (s->lanes)
    for (size_t i = 0; i < s->n_receivers; i++)
      free (s->lanes->lane[i].r);
  free (s->lanes);
  s->lanes = NULL;
}

/* The most events an enable of any receiver can have in a group. */
static size_t
group_events (const dp_async_dsss_pool_state_t *s)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      const size_t e = dp__async_dsss_receiver_events_max (
          s->rx[i], s->group, DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN);
      most = e > most ? e : most;
    }
  return most;
}

/* Lanes for receivers registered on `t` under `p`, where `threads` needs them
   and there are none. Returns 0 only when memory ran out. */
static int
lanes_ready (dp_async_dsss_pool_state_t *s, const dp_tlm_t *t, const char *p,
             int threads)
{
  if (s->lanes || effective_threads (threads, s->n_receivers) == 1)
    return 1;
  char first[DP_TLM_NAME_MAX];
  if (dp_tlm_name_join (first, p, "r0") != DP_OK)
    return 1; /* the attach says so */
  size_t probes = 0;
  for (uint32_t k = 0; k < t->n_probes; k++)
    probes += t->probes[k].kind != DP_TLM_KIND_SAMPLER
              && dp_tlm_name_under (t->probes[k].name, first);
  s->lanes = calloc (1, sizeof *s->lanes);
  if (!s->lanes)
    return 0;
  s->lanes->events = group_events (s);
  /* An event gives a probe one record, or one for each of its samplers:
     last, min, max and mean. */
  const size_t cap = dp_size_mul_sat (4 * probes, s->lanes->events);
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      dp_tlm_lane_t *l = &s->lanes->lane[i];
      size_t         bytes;
      if (dp_size_mul (cap, sizeof *l->r, &bytes))
        l->r = malloc (bytes);
      if (!l->r)
        {
          lanes_destroy (s);
          return 0;
        }
      l->cap = cap;
    }
  return 1;
}

/* Which probes of the attached context are whose. */
static void
lanes_map (dp_async_dsss_pool_state_t *s)
{
  if (!s->lanes || !s->tlm)
    return;
  s->lanes->n_on  = 0;
  s->lanes->known = s->tlm->n_probes;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      char sfx[24], name[DP_TLM_NAME_MAX];
      (void)snprintf (sfx, sizeof sfx, "r%zu", i);
      (void)dp_tlm_name_join (name, s->tlm_prefix, sfx); /* it registered */
      for (uint32_t k = 0; k < s->tlm->n_probes; k++)
        if (dp_tlm_name_under (s->tlm->probes[k].name, name))
          {
            s->lanes->on[s->lanes->n_on]   = (uint16_t)k;
            s->lanes->of[s->lanes->n_on++] = (uint8_t)i;
          }
    }
}

/* The receivers' records into their lanes, or into the context's ring. */
static void
lanes_use (dp_async_dsss_pool_state_t *s, int use)
{
  for (size_t k = 0; k < s->lanes->n_on; k++)
    s->tlm->probes[s->lanes->on[k]].lane
        = use ? &s->lanes->lane[s->lanes->of[k]] : NULL;
}

/* After the join: the group's records into the ring in the order one worker
   writes them, period by period and receiver by receiver. */
static void
lanes_bring (dp_async_dsss_pool_state_t *s)
{
  for (size_t k = 0; k < DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN; k++)
    for (size_t i = 0; i < s->n_receivers; i++)
      {
        assert (s->lanes->lane[i].lost == 0
                && "a receiver wrote more records than its bound");
        dp__tlm_bring (s->tlm, &s->lanes->lane[i], s->lanes->mark[i][k]);
      }
  for (size_t i = 0; i < s->n_receivers; i++)
    dp__tlm_empty (s->tlm, &s->lanes->lane[i]);
}

/* Rebuild the workers for `threads`. One worker is serial: no helpers,
   and dp_pool_run() runs every task inline on the caller. The workers step
   the receivers, and the search beside them; where the search runs before
   them (feed_group()) it has its own, on the requested count, and
   dp_correlator_set_threads() caps that at one worker a tile at D = 1 (and
   takes it whole at D > 1). On bare metal
   the fan takes a full-span dwell to 0.35-0.58 of the serial time at 2-8
   workers; on WSL2 it costs the scene example 1.8x and an all-cores pool
   1.27x, which #2775 owns (async-dsss-receiver-measurements.md §9.7). */
static void
build_workers (dp_async_dsss_pool_state_t *s, int threads)
{
  dp_pool_destroy (s->workers);
  s->threads    = threads;
  const int eff = effective_threads (threads, s->n_receivers);
  s->workers    = eff > 1 ? dp_pool_create (eff) : NULL;
  if (eff == 1)
    lanes_destroy (s);
  if (s->search)
    (void)dp_async_dsss_receiver_set_threads (s->search, threads);
}

dp_async_dsss_pool_state_t *
dp_async_dsss_pool_create_why (
    const uint8_t *code, size_t code_len, size_t n_receivers, double chip_rate,
    double symbol_rate, double sample_rate, int m, double cn0_dbhz, double pfa,
    double pd, double doppler_uncertainty, size_t segments, size_t sps,
    int differential, double refine_max_error_db,
    size_t refine_samples_per_symbol, double refine_design_margin_db,
    size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
    size_t refine_max_n_blocks, double carrier_freq_hz, double fade_hold_s,
    bool reacquire, const dp_wfm_frame_desc_t *frame, double doppler_rate,
    int threads, bool refine, int max_errors, size_t target_errors,
    double conf, const char **why)
{
  /* The receivers' own rule, asked first so that a refused order is named. */
  const char *order = dp_bpsk_only_why (m);
  if (why)
    *why = order;
  if (order)
    return NULL;
  if (n_receivers == 0 || n_receivers > DP_ASYNC_DSSS_POOL_MAX_RECEIVERS)
    {
      static _Thread_local char buf[96];
      (void)snprintf (buf, sizeof buf,
                      "n_receivers is %zu and must be 1 to %d: one receiver a "
                      "search peak",
                      n_receivers, (int)DP_ASYNC_DSSS_POOL_MAX_RECEIVERS);
      if (why)
        *why = buf;
      return NULL;
    }
  if (threads < 0)
    {
      static _Thread_local char buf[96];
      (void)snprintf (buf, sizeof buf,
                      "threads is %d and must be >= 0, 0 for the pool's own "
                      "choice",
                      threads);
      if (why)
        *why = buf;
      return NULL;
    }
  /* Fixed sizes from validated arguments: abort-on-OOM, no unwind path. */
  dp_async_dsss_pool_state_t *s = dp_xcalloc (1, sizeof *s);
  s->n_receivers                = n_receivers;
  s->rx                         = dp_xcalloc (n_receivers, sizeof *s->rx);
  s->n_sym                      = dp_xcalloc (n_receivers, sizeof *s->n_sym);
  for (size_t i = 0; i < n_receivers; i++)
    {
      /* The receiver validates every parameter it takes; the first refusal
         refuses the pool. Cold: none of these searches, so none pays for
         its search's memory. */
      s->rx[i] = dp__async_dsss_receiver_create_cold (
          code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz,
          pfa, pd, doppler_uncertainty, segments, sps, differential,
          refine_max_error_db, refine_samples_per_symbol,
          refine_design_margin_db, refine_n_fft, refine_zero_pad,
          refine_sequential, refine_max_n_blocks, carrier_freq_hz, fade_hold_s,
          reacquire, frame, doppler_rate, refine, max_errors, target_errors,
          conf, why);
      if (!s->rx[i])
        {
          dp_async_dsss_pool_destroy (s);
          return NULL;
        }
      /* N engines each starting a receiver's default workers would
         oversubscribe N-fold: the parallelism is across receivers
         instead. */
      (void)dp_async_dsss_receiver_set_threads (s->rx[i], 1);
      /* No search of its own: idle until the controller seeds it (§6). */
      (void)dp_async_dsss_receiver_set_pooled (s->rx[i], true);
    }
  /* The one search (§5): a receiver of the same parameters that reports
     each dwell's picks instead of seeding itself. It runs beside the
     receivers, or before them where a dwell ends (feed_group()). */
  s->search = dp_async_dsss_receiver_create_why (
      code, code_len, chip_rate, symbol_rate, sample_rate, m, cn0_dbhz, pfa,
      pd, doppler_uncertainty, segments, sps, differential,
      refine_max_error_db, refine_samples_per_symbol, refine_design_margin_db,
      refine_n_fft, refine_zero_pad, refine_sequential, refine_max_n_blocks,
      carrier_freq_hz, fade_hold_s, reacquire, frame, doppler_rate, refine,
      max_errors, target_errors, conf, why);
  if (!s->search)
    {
      dp_async_dsss_pool_destroy (s);
      return NULL;
    }
  (void)dp_async_dsss_receiver_set_search_only (s->search, n_receivers);
  /* The frame's gap set the search's depth. It emits no symbols, so it has
     none to read frames from or to put the sign of right. */
  (void)dp__async_dsss_receiver_set_frame (s->search, NULL, -1, 0, 0.0, NULL);
  (void)dp_async_dsss_receiver_configure_reference (s->search, 0);
  /* The search fans its per-block stages and runs its per-epoch ones
     inline (doppler#2775): on WSL2 the per-epoch fan cost this pool
     1.9-3.5x at D = 1, and inline it ties serial everywhere. A standalone
     engine keeps the fan, which pays there on bare metal. */
  if (s->search->acq)
    s->search->acq->search->epoch_fan = 0;
  /* One receiver block: a code period in whole samples (its floor when the
     period is not whole; the receivers' partials close on their code
     NCOs' phase, so the block need not be exactly a period). */
  s->period = s->rx[0]->tsamps;
  s->group  = s->period * DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN;
  s->carry  = dp_xcalloc (s->group, sizeof *s->carry);
  /* The ghost rule's clock is the controller's: one step a code period. The
     rate is the receivers' own: the argument is 0 when it was left out. */
  const double chips_hz = s->rx[0]->chip_rate;
  s->lattice_hz         = chips_hz / (2.0 * (double)code_len);
  s->ghost_window       = (size_t)llround (DP_ASYNC_DSSS_POOL_GHOST_WINDOW_S
                                           * chips_hz / (double)code_len);
  if (s->ghost_window < 2)
    s->ghost_window = 2;
  /* A row of ghost_window per receiver. dp_xcallocn checks the
     n_receivers x ghost_window count and its byte size, so a product too
     large for memory aborts here, never a short buffer. */
  s->car_hist
      = dp_xcallocn (n_receivers, s->ghost_window, sizeof *s->car_hist);
  s->cl_hist  = dp_xcallocn (n_receivers, s->ghost_window, sizeof *s->cl_hist);
  s->hist_len = dp_xcalloc (n_receivers, sizeof *s->hist_len);
  build_workers (s, threads);
  return s;
}

dp_async_dsss_pool_state_t *
dp_async_dsss_pool_create (
    const uint8_t *code, size_t code_len, size_t n_receivers, double chip_rate,
    double symbol_rate, double sample_rate, int m, double cn0_dbhz, double pfa,
    double pd, double doppler_uncertainty, size_t segments, size_t sps,
    int differential, double refine_max_error_db,
    size_t refine_samples_per_symbol, double refine_design_margin_db,
    size_t refine_n_fft, size_t refine_zero_pad, bool refine_sequential,
    size_t refine_max_n_blocks, double carrier_freq_hz, double fade_hold_s,
    bool reacquire, const dp_wfm_frame_desc_t *frame, double doppler_rate,
    int threads, bool refine, int max_errors, size_t target_errors,
    double conf)
{
  return dp_async_dsss_pool_create_why (
      code, code_len, n_receivers, chip_rate, symbol_rate, sample_rate, m,
      cn0_dbhz, pfa, pd, doppler_uncertainty, segments, sps, differential,
      refine_max_error_db, refine_samples_per_symbol, refine_design_margin_db,
      refine_n_fft, refine_zero_pad, refine_sequential, refine_max_n_blocks,
      carrier_freq_hz, fade_hold_s, reacquire, frame, doppler_rate, threads,
      refine, max_errors, target_errors, conf, NULL);
}

/* The pool at the 415.1-B-1 point: each receiver's arguments are
   dp_ccsds_415_rx()'s table, as dp_async_dsss_receiver_create_ccsds415()
   reads them, and a refusal names its cause. */
dp_async_dsss_pool_state_t *
dp_async_dsss_pool_create_ccsds415 (const uint8_t *code, size_t code_len,
                                    size_t n_receivers, double carrier_freq_hz,
                                    double sample_rate, double symbol_rate,
                                    int threads, const char **why)
{
  dp_ccsds_415_rx_t a;
  if (dp_ccsds_415_rx (&a, code_len, carrier_freq_hz, sample_rate, symbol_rate,
                       true, why)
      != 0)
    return NULL;
  return dp_async_dsss_pool_create_why (
      code, code_len, n_receivers, a.chip_rate, a.symbol_rate, a.sample_rate,
      a.m, a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz,
      a.fade_hold_s, a.reacquire, dp_ccsds_415_frame_default (),
      a.doppler_rate, threads, a.refine, -1, DP_BER_TARGET_ERRORS, DP_BER_CONF,
      why);
}

void
dp_async_dsss_pool_destroy (dp_async_dsss_pool_state_t *s)
{
  if (!s)
    return;
  dp_pool_destroy (s->workers);
  lanes_destroy (s);
  if (s->rx)
    for (size_t i = 0; i < s->n_receivers; i++)
      dp_async_dsss_receiver_destroy (s->rx[i]);
  dp_async_dsss_receiver_destroy (s->search);
  free (s->rx);
  free (s->n_sym);
  free (s->sym_buf);
  free (s->carry);
  free (s->car_hist);
  free (s->cl_hist);
  free (s->hist_len);
  free (s);
}

void
dp_async_dsss_pool_reset (dp_async_dsss_pool_state_t *s)
{
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      dp_async_dsss_receiver_reset (s->rx[i]); /* pooled: back to idle */
      s->n_sym[i] = 0;
    }
  dp_async_dsss_receiver_reset (s->search);
  (void)dp_async_dsss_receiver_set_exclusions (s->search, NULL, 0);
  (void)dp_async_dsss_receiver_set_search_only (s->search, s->n_receivers);
  s->searching      = false;
  s->search_periods = 0;
  s->samples        = 0;
  s->carry_len      = 0;
  /* The blob writes the whole carry and refuses a nonzero unused tail. */
  memset (s->carry, 0, s->group * sizeof *s->carry);
  s->released_lost      = 0;
  s->released_duplicate = 0;
  s->released_ghost     = 0;
  s->hist_pos           = 0;
  memset (s->car_hist, 0,
          s->n_receivers * s->ghost_window * sizeof *s->car_hist);
  memset (s->cl_hist, 0,
          s->n_receivers * s->ghost_window * sizeof *s->cl_hist);
  memset (s->hist_len, 0, s->n_receivers * sizeof *s->hist_len);
}

/* ── The controller ──────────────────────────────────────────────────── */

static int
holds (int state)
{
  return state == DP_ASYNC_DSSS_RX_REFINING
         || state == DP_ASYNC_DSSS_RX_TRACKING;
}

/* Whether holder `i` keeps the signal over holder `j`: tracking over
   refining, then the longer in its state (the first to get there), then
   the higher C/N0 estimate, then the lower index. */
static int
keeps (const dp_async_dsss_receiver_status_t *st, size_t i, size_t j)
{
  const int ti = st[i].state == DP_ASYNC_DSSS_RX_TRACKING;
  const int tj = st[j].state == DP_ASYNC_DSSS_RX_TRACKING;
  if (ti != tj)
    return ti;
  if (st[i].state_samples != st[j].state_samples)
    return st[i].state_samples > st[j].state_samples;
  if (st[i].cn0_dbhz_est != st[j].cn0_dbhz_est)
    return st[i].cn0_dbhz_est > st[j].cn0_dbhz_est;
  return i < j;
}

/* Receiver i's history starts again: every entry back to 0, so a ring
   holds nothing but its last hist_len steps (the blob is a function of the
   state). */
static void
hist_clear (dp_async_dsss_pool_state_t *s, size_t i)
{
  const size_t w = s->ghost_window;
  memset (s->car_hist + i * w, 0, w * sizeof *s->car_hist);
  memset (s->cl_hist + i * w, 0, w * sizeof *s->cl_hist);
  s->hist_len[i] = 0;
}

/* This step's carrier and code-lock flag into a tracking receiver's ring.
   A track that has ended adds nothing, and its ring is left for the
   controller, which runs at the group's end: a ring on a receiver that no
   longer tracks is how it sees one that let go by itself. No receiver starts a
   track again inside a group, since only the controller seeds one, so a ring
   is always one unbroken track. */
static void
hist_record (dp_async_dsss_pool_state_t *s, size_t i,
             const dp_async_dsss_receiver_status_t *st, size_t pos)
{
  const size_t w = s->ghost_window;
  if (st->state != DP_ASYNC_DSSS_RX_TRACKING)
    return;
  s->car_hist[i * w + pos] = st->doppler_hz;
  s->cl_hist[i * w + pos]  = (uint8_t)(st->code_locked != 0);
  if (s->hist_len[i] < w)
    s->hist_len[i]++;
}

/* Test 2 of the ghost rule: receiver j held code lock in fewer than
   DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC of the window's steps. A sidelobe is
   not the code's triangle, so the Dll's lock detector rarely sees one. */
static int
code_lock_low (const dp_async_dsss_pool_state_t *s, size_t j)
{
  const size_t   w  = s->ghost_window;
  const uint8_t *cl = s->cl_hist + j * w;
  size_t         n  = 0;
  for (size_t b = 0; b < w; b++)
    n += cl[b];
  return (double)n < DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC * (double)w;
}

/* The stillness limit on the carrier delta's standard deviation, Hz. */
static int
still (double sd)
{
  return sd < DP_ASYNC_DSSS_POOL_GHOST_STILL_HZ;
}

/* Test 1 of the ghost rule: j's carrier moves in lockstep with i's, a
   whole nonzero number of lattice steps away. A sidelobe of i's code sits
   on its parent's carrier offset by k / (2 T_E), so the delta is still
   and on the lattice; two emitters' carriers move apart. Both rings are
   full, and every ring is written at the same slots, so slot b of one is
   the same step as slot b of the other. `allow_k0` admits k = 0 as well:
   the rule's counterfactual, for the measurement that keeps it out
   (dp__async_dsss_pool_ghost_of_any_k()); the rule itself never sets it. */
static int
carrier_lockstep (const dp_async_dsss_pool_state_t *s, size_t i, size_t j,
                  int allow_k0)
{
  const size_t  w  = s->ghost_window;
  const double *fi = s->car_hist + i * w, *fj = s->car_hist + j * w;
  double        m = 0.0;
  for (size_t b = 0; b < w; b++)
    m += fj[b] - fi[b];
  m /= (double)w;
  const double k = (double)llround (m / s->lattice_hz);
  if ((k == 0.0 && !allow_k0)
      || fabs (m - k * s->lattice_hz) >= DP_ASYNC_DSSS_POOL_GHOST_EPS_HZ)
    return 0;
  double v = 0.0; /* two passes: the delta is ~1500 Hz, its spread ~5 */
  for (size_t b = 0; b < w; b++)
    {
      const double e = fj[b] - fi[b] - m;
      v += e * e;
    }
  return still (sqrt (v / (double)w));
}

static int
ghost_test (const dp_async_dsss_pool_state_t *s, size_t i, size_t j,
            int allow_k0)
{
  const size_t w = s->ghost_window;
  if (i >= s->n_receivers || j >= s->n_receivers || i == j
      || s->hist_len[i] < w || s->hist_len[j] < w)
    return 0;
  return code_lock_low (s, j) && carrier_lockstep (s, i, j, allow_k0);
}

int
dp_async_dsss_pool_ghost_of (const dp_async_dsss_pool_state_t *s, size_t i,
                             size_t j)
{
  return ghost_test (s, i, j, 0);
}

int
dp__async_dsss_pool_ghost_of_any_k (const dp_async_dsss_pool_state_t *s,
                                    size_t i, size_t j)
{
  return ghost_test (s, i, j, 1);
}

/* Header step 3. Serial, at each group's end, and a function of
   the receivers' statuses alone, so it is the same at any thread count.
   Returns the holders it leaves. */
static size_t
control (dp_async_dsss_pool_state_t *s)
{
  const size_t                    n = s->n_receivers;
  dp_async_dsss_receiver_status_t st[DP_ASYNC_DSSS_POOL_MAX_RECEIVERS];
  const double                    code_len = (double)s->rx[0]->code_len;
  for (size_t i = 0; i < n; i++)
    {
      st[i] = dp_async_dsss_receiver_status (s->rx[i]);
      if (st[i].state == DP_ASYNC_DSSS_RX_LOST)
        {
          dp__async_dsss_receiver_release (s->rx[i]);
          st[i] = dp_async_dsss_receiver_status (s->rx[i]);
        }
      /* A track ended since the last step, and the two rules below reset a
         receiver only after this: it lost its signal, whether it let go by
         itself (reacquire) or was reset here. */
      if (s->hist_len[i] && st[i].state != DP_ASYNC_DSSS_RX_TRACKING)
        {
          hist_clear (s, i);
          s->released_lost++;
        }
    }
  /* Duplicates, pair by pair in index order, on the receivers' own key
     (dp_correlator_same_code_phase()), so a duplicate here is exactly a
     phase a search would have excluded. A loser is reset at once, so it
     holds nothing in the pairs after it. */
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n && holds (st[i].state); j++)
      {
        if (!holds (st[j].state)
            || !dp_correlator_same_code_phase (st[i].chip_phase,
                                               st[j].chip_phase, code_len))
          continue;
        const size_t loser = keeps (st, i, j) ? j : i;
        dp__async_dsss_receiver_release (s->rx[loser]);
        st[loser] = dp_async_dsss_receiver_status (s->rx[loser]);
        hist_clear (s, loser);
        s->released_duplicate++;
      }
  /* Ghosts: j, a whole window tracking, is a Doppler-offset sidelobe of a
     stronger holder i -- the carrier test against i AND its own code-lock
     test, both over the same window (doppler#2529). The code-lock test is
     j's alone, so it goes first and screens nearly every pair out. */
  for (size_t j = 0; j < n; j++)
    {
      if (s->hist_len[j] < s->ghost_window || !code_lock_low (s, j))
        continue;
      for (size_t i = 0; i < n; i++)
        if (st[i].cn0_dbhz_est > st[j].cn0_dbhz_est
            && dp_async_dsss_pool_ghost_of (s, i, j))
          {
            dp__async_dsss_receiver_release (s->rx[j]);
            st[j] = dp_async_dsss_receiver_status (s->rx[j]);
            hist_clear (s, j);
            s->released_ghost++;
            break;
          }
    }
  /* Seeds: the search's picks of the period just fed, strongest first,
     into the idle receivers in index order (§8). Its exclusions were
     every holder at the period's start, so no pick is a signal held. */
  double       ph[DP_ASYNC_DSSS_RX_MAX_PEAKS], dop[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  double       cn0[DP_ASYNC_DSSS_RX_MAX_PEAKS];
  const size_t n_picks = dp_async_dsss_receiver_take_picks (
      s->search, ph, dop, cn0, DP_ASYNC_DSSS_RX_MAX_PEAKS);
  for (size_t k = 0, i = 0; k < n_picks && i < n; i++)
    if (st[i].state == DP_ASYNC_DSSS_RX_IDLE
        && dp_async_dsss_receiver_seed (s->rx[i], ph[k], dop[k], cn0[k])
               == DP_OK)
      {
        st[i] = dp_async_dsss_receiver_status (s->rx[i]);
        k++;
      }
  /* The search's levers for the next period: every holder's phase as its
     exclusions, the seeded ones included, and a pick for each receiver
     still idle. */
  double excl[DP_ASYNC_DSSS_POOL_MAX_RECEIVERS];
  size_t holders = 0, idle = 0;
  for (size_t i = 0; i < n; i++)
    {
      if (holds (st[i].state))
        excl[holders++] = st[i].chip_phase;
      idle += st[i].state == DP_ASYNC_DSSS_RX_IDLE;
    }
  (void)dp_async_dsss_receiver_set_exclusions (s->search, excl, holders);
  (void)dp_async_dsss_receiver_set_search_only (s->search, idle ? idle : 1);
  return holders;
}

/* One receiver's share of a group: each period in its own call, the
   symbols appended to its own row, and its status after each into its own
   ghost ring at that period's slot -- the ring is the receiver's alone,
   so the workers never share a write. */
static void
feed_period (dp_async_dsss_pool_state_t *s, size_t i, size_t k)
{
  float _Complex *row = s->sym_buf + i * s->sym_cap;
  /* The pool holds the samples, so it says where the period lies. */
  dp_tlm_event_block (s->tlm, &s->rx[i]->tlm_call,
                      s->feed_place + k * s->period, NULL);
  s->n_sym[i] += dp_async_dsss_receiver_steps (
      s->rx[i], s->feed_x + k * s->period, s->period, row + s->n_sym[i],
      s->sym_cap - s->n_sym[i]);
  /* Sized from the receiver's bound, every call takes its period; one that
     did not would leave the period unfed with nothing to say so (#3398). */
  assert (dp_async_dsss_receiver_get_consumed (s->rx[i]) == s->period
          && "the pool's row refused a period: it is sized below the "
             "receiver's bound");
  const dp_async_dsss_receiver_status_t st
      = dp_async_dsss_receiver_status (s->rx[i]);
  hist_record (s, i, &st, (s->hist_pos + k) % s->ghost_window);
  if (s->lanes)
    s->lanes->mark[i][k] = s->lanes->lane[i].n;
}

static void
feed_one (size_t i, void *ctx)
{
  for (size_t k = 0; k < DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN; k++)
    feed_period (ctx, i, k);
}

/* The search's share of a group, period by period. */
static void
feed_search (dp_async_dsss_pool_state_t *s)
{
  for (size_t k = 0; k < DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN; k++)
    {
      float _Complex none[1];
      (void)dp_async_dsss_receiver_steps (s->search, s->feed_x + k * s->period,
                                          s->period, none, 0);
      /* search-only produces nothing, so it takes every period */
      assert (dp_async_dsss_receiver_get_consumed (s->search) == s->period
              && "the search refused a period: search-only produces "
                 "nothing, so it takes every one");
      s->search_periods++;
    }
}

/* A group's tasks when the search runs beside the receivers: the search,
   then receiver i - 1. */
static void
feed_beside (size_t i, void *ctx)
{
  if (i)
    feed_one (i - 1, ctx);
  else
    feed_search (ctx);
}

static size_t
count_holders (const dp_async_dsss_pool_state_t *s)
{
  size_t h = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    h += holds (s->rx[i]->state);
  return h;
}

/* One group: to the search while any receiver is idle (§5: with every
   receiver holding there is nobody to hand a detection to, so it stops, and
   restarts on the group one is free), and to every receiver, across the
   workers when at least two tasks have work -- an idle receiver costs
   nothing, so fanning idle ones out would pay a join for no work; then the
   controller. `place` is x[0]'s on the telemetry's index. */
static void
feed_group (dp_async_dsss_pool_state_t *s, const float _Complex *x,
            uint64_t place)
{
  size_t idle = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    idle += s->rx[i]->state == DP_ASYNC_DSSS_RX_IDLE;
  if (idle && !s->searching)
    dp_async_dsss_receiver_reset (s->search); /* a fresh search, aligned */
  s->searching  = idle > 0;
  s->feed_x     = x;
  s->feed_n     = s->group;
  s->feed_place = place;
  /* With a receiver to run beside it the search is one more task, on one
     thread. The step that ends a dwell is the exception: it is most of a
     dwell's work and spreads over the search's own workers, so there the
     search goes first, as it does with no receiver to run beside. The two
     share nothing until control(), so either way gives the same bytes. */
  const size_t busy = s->n_receivers - idle;
  const int    fan  = s->workers && (!s->tlm || (s->lanes && s->lanes->fit));
  const int    beside
      = idle && busy && fan
        && !dp__async_dsss_receiver_dwell_ends_in (s->search, s->group);
  if (idle && !beside)
    feed_search (s);
  /* Across the workers, receiver by receiver; serial, period by period,
     so every receiver reads a period while it is still in cache. The
     receivers are independent inside a group, so the order changes no
     byte. */
  const int apart = s->tlm && fan && (beside || busy >= 2);
  if (apart)
    lanes_use (s, 1);
  if (beside)
    {
      int              planned;
      dp_pool_t *const own
          = dp__search_take_workers (s->search->acq, &planned);
      dp_pool_run (s->workers, s->n_receivers + 1, feed_beside, s);
      dp__search_give_workers (s->search->acq, own, planned);
    }
  else if (busy >= 2 && fan)
    dp_pool_run (s->workers, s->n_receivers, feed_one, s);
  else
    for (size_t k = 0; k < DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN; k++)
      for (size_t i = 0; i < s->n_receivers; i++)
        feed_period (s, i, k);
  if (apart)
    {
      lanes_use (s, 0);
      lanes_bring (s);
    }
  s->feed_x = NULL;
  s->hist_pos
      = (s->hist_pos + DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN) % s->ghost_window;
  (void)control (s);
}

size_t
dp_async_dsss_pool_push (dp_async_dsss_pool_state_t *s,
                         const float _Complex *x, size_t x_len)
{
  /* A push feeds at most x_len / period + 2 joins' periods, each a call of
     one code period. The most one such call can produce is the receiver's
     own bound, whatever state it is in: its store's capacity
     (dp_async_dsss_receiver_steps_max_out() at a code period), read now,
     since a grid change resizes it (#3398). */
  size_t per_call = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    if (s->rx[i]->hold_cap > per_call)
      per_call = s->rx[i]->hold_cap;
  size_t need;
  if (!dp_size_mul (x_len / s->period
                        + 2 * DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN,
                    per_call, &need))
    abort (); /* as a row count that does not fit, below */
  if (need > s->sym_cap)
    {
      free (s->sym_buf);
      /* Trusted, like every allocation on this path: a row of `need` per
         receiver whose count does not fit aborts, and so does its byte
         size (dp_xmallocn), rather than wrapping to a short buffer. */
      size_t n_sym;
      if (!dp_size_mul (s->n_receivers, need, &n_sym))
        abort ();
      s->sym_buf = dp_xmallocn (n_sym, sizeof *s->sym_buf);
      s->sym_cap = need;
    }
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      s->n_sym[i] = 0;
      dp__async_dsss_receiver_gather_frames (s->rx[i]);
    }
  s->samples += x_len;
  /* Where x[0] lies on the telemetry's index. What the carry holds lies
     before it, and before sample 0 the count wraps: a receiver puts such a
     record on sample 0. */
  uint64_t place = 0;
  if (s->tlm)
    {
      dp_tlm_event_take (s->tlm, &s->tlm_push, x_len);
      place = s->tlm->enables[s->tlm_push.enable].first;
      if (s->lanes)
        {
          s->lanes->fit = group_events (s) <= s->lanes->events;
          /* A cadence set since may have added its samplers' probes. */
          if (s->lanes->known != s->tlm->n_probes)
            lanes_map (s);
        }
    }
  /* Every receiver call is exactly one period on the shared grid, so where
     each call starts and ends -- and where a receiver reads its release
     clock, once a period -- is a position in the stream. The carry first,
     then whole periods straight from x, then the rest into the carry. */
  size_t pos = 0;
  if (s->carry_len)
    {
      const size_t want = s->group - s->carry_len;
      const size_t take = x_len < want ? x_len : want;
      const size_t held = s->carry_len;
      memcpy (s->carry + s->carry_len, x, take * sizeof *x);
      s->carry_len += take;
      pos = take;
      if (s->carry_len < s->group)
        return count_holders (s);
      feed_group (s, s->carry, place - held);
      s->carry_len = 0;
    }
  for (; x_len - pos >= s->group; pos += s->group)
    feed_group (s, x + pos, place + pos);
  s->carry_len = x_len - pos;
  /* The tail, and zeros past it: the blob writes the whole buffer. */
  memcpy (s->carry, x + pos, s->carry_len * sizeof *x);
  memset (s->carry + s->carry_len, 0,
          (s->group - s->carry_len) * sizeof *s->carry);
  return count_holders (s);
}

void
dp_async_dsss_pool_end (dp_async_dsss_pool_state_t *state)
{
  for (size_t i = 0; i < state->n_receivers; i++)
    dp__async_dsss_receiver_gather_frames (state->rx[i]);
  /* The carry has not been fed to anyone. All get it, idle ones too: a frame's
     `at` is each receiver's own count of the input. The search gets it for
     its count and then starts afresh, whether or not anyone holds a signal:
     it would hand one that is over to a receiver. */
  float _Complex no_symbols[1];
  for (size_t i = 0; i < state->n_receivers; i++)
    dp__async_dsss_receiver_end_after (state->rx[i], state->carry,
                                       state->carry_len);
  (void)dp_async_dsss_receiver_steps (state->search, state->carry,
                                      state->carry_len, no_symbols, 0);
  dp_async_dsss_receiver_reset (state->search);
  state->searching = false;
  state->carry_len = 0;
  memset (state->carry, 0, state->group * sizeof *state->carry);
  (void)control (state);
}

dp_async_dsss_receiver_status_t
dp_async_dsss_pool_status (const dp_async_dsss_pool_state_t *s,
                           size_t                            receiver)
{
  if (receiver >= s->n_receivers)
    {
      dp_async_dsss_receiver_status_t none = { 0 };
      none.state                           = DP_ASYNC_DSSS_POOL_NO_RECEIVER;
      return none;
    }
  return dp_async_dsss_receiver_status (s->rx[receiver]);
}

int
dp_async_dsss_pool_set_fade_hold_s (dp_async_dsss_pool_state_t *state,
                                    double                      fade_hold_s)
{
  /* One set of arguments built them all, so the first refuses for all. */
  for (size_t i = 0; i < state->n_receivers; i++)
    if (dp_async_dsss_receiver_set_fade_hold_s (state->rx[i], fade_hold_s)
        != DP_OK)
      return DP_ERR_INVALID;
  return dp_async_dsss_receiver_set_fade_hold_s (state->search, fade_hold_s);
}

double
dp_async_dsss_pool_get_fade_hold_s (const dp_async_dsss_pool_state_t *state)
{
  return dp_async_dsss_receiver_get_fade_hold_s (state->rx[0]);
}

int
dp_async_dsss_pool_get_max_errors (const dp_async_dsss_pool_state_t *state)
{
  return dp_async_dsss_receiver_get_max_errors (state->rx[0]);
}

size_t
dp_async_dsss_pool_get_target_errors (const dp_async_dsss_pool_state_t *state)
{
  return dp_async_dsss_receiver_get_target_errors (state->rx[0]);
}

double
dp_async_dsss_pool_get_conf (const dp_async_dsss_pool_state_t *state)
{
  return dp_async_dsss_receiver_get_conf (state->rx[0]);
}

/* ── the frames, which are each receiver's ────────────────────────────── */

size_t
dp_async_dsss_pool_frames_max_out (const dp_async_dsss_pool_state_t *s)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      const size_t n = dp_async_dsss_receiver_frames_max_out (s->rx[i]);
      if (n > most)
        most = n;
    }
  return most;
}

size_t
dp_async_dsss_pool_frames (const dp_async_dsss_pool_state_t *s,
                           size_t receiver, dp_frame_reader_row_t *out,
                           size_t max_out)
{
  return receiver < s->n_receivers
             ? dp_async_dsss_receiver_frames (s->rx[receiver], 0, out, max_out)
             : 0;
}

static const char no_receiver[] = "the pool has no receiver of that number";

size_t
dp_async_dsss_pool_frame_data_max_out (const dp_async_dsss_pool_state_t *s)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      const size_t n = dp_async_dsss_receiver_frame_data_max_out (s->rx[i]);
      if (n > most)
        most = n;
    }
  return most;
}

size_t
dp_async_dsss_pool_frame_data (const dp_async_dsss_pool_state_t *s,
                               size_t receiver, size_t i, uint8_t *out,
                               size_t max_out, const char **why)
{
  if (receiver < s->n_receivers)
    return dp_async_dsss_receiver_frame_data (s->rx[receiver], i, out, max_out,
                                              why);
  if (why)
    *why = no_receiver;
  return 0;
}

size_t
dp_async_dsss_pool_frame_bits_max_out (const dp_async_dsss_pool_state_t *s)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      const size_t n = dp_async_dsss_receiver_frame_bits_max_out (s->rx[i]);
      if (n > most)
        most = n;
    }
  return most;
}

size_t
dp_async_dsss_pool_frame_bits (const dp_async_dsss_pool_state_t *s,
                               size_t receiver, size_t i, uint8_t *out,
                               size_t max_out, const char **why)
{
  if (receiver < s->n_receivers)
    return dp_async_dsss_receiver_frame_bits (s->rx[receiver], i, out, max_out,
                                              why);
  if (why)
    *why = no_receiver;
  return 0;
}

dp_rate_interval_t
dp_async_dsss_pool_fer (const dp_async_dsss_pool_state_t *s, size_t receiver)
{
  return receiver < s->n_receivers
             ? dp_async_dsss_receiver_fer (s->rx[receiver])
             : dp_ber_confidence (0, 0, DP_BER_CONF);
}

size_t
dp_async_dsss_pool_good_frames (const dp_async_dsss_pool_state_t *s,
                                size_t                            receiver)
{
  return receiver < s->n_receivers
             ? dp_async_dsss_receiver_get_good_frames (s->rx[receiver])
             : 0;
}

size_t
dp_async_dsss_pool_bad_frames (const dp_async_dsss_pool_state_t *s,
                               size_t                            receiver)
{
  return receiver < s->n_receivers
             ? dp_async_dsss_receiver_get_bad_frames (s->rx[receiver])
             : 0;
}

int
dp_async_dsss_pool_enough (const dp_async_dsss_pool_state_t *s,
                           size_t                            receiver)
{
  return receiver < s->n_receivers
         && dp_async_dsss_receiver_get_enough (s->rx[receiver]);
}

size_t
dp_async_dsss_pool_symbols_max_out (const dp_async_dsss_pool_state_t *s)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_receivers; i++)
    if (s->n_sym[i] > most)
      most = s->n_sym[i];
  return most;
}

size_t
dp_async_dsss_pool_symbols (const dp_async_dsss_pool_state_t *s,
                            size_t receiver, float _Complex *out,
                            size_t max_out)
{
  if (receiver >= s->n_receivers)
    return 0;
  size_t n = s->n_sym[receiver];
  if (n > max_out)
    n = max_out;
  if (n)
    memcpy (out, s->sym_buf + receiver * s->sym_cap, n * sizeof *out);
  return n;
}

int
dp_async_dsss_pool_set_threads (dp_async_dsss_pool_state_t *s, int n)
{
  if (n < 0)
    return DP_ERR_INVALID;
  if (s->tlm && !lanes_ready (s, s->tlm, s->tlm_prefix, n))
    return DP_ERR_MEMORY;
  build_workers (s, n);
  lanes_map (s);
  return DP_OK;
}

int
dp_async_dsss_pool_get_threads (const dp_async_dsss_pool_state_t *s)
{
  return effective_threads (s->threads, s->n_receivers);
}

size_t
dp_async_dsss_pool_get_coherent_bins (const dp_async_dsss_pool_state_t *s)
{
  return dp_async_dsss_receiver_get_coherent_bins (s->rx[0]);
}

/* Every receiver off any context. */
static void
tlm_detach (dp_async_dsss_pool_state_t *s)
{
  for (size_t i = 0; i < s->n_receivers; i++)
    (void)dp_async_dsss_receiver_set_telemetry (s->rx[i], NULL, NULL, 1);
  s->tlm = NULL;
}

/* Receiver i onto `tlm` as "<p>.r<i>", every one; on a refusal what
   registered stays registered and the caller detaches. */
static int
tlm_attach (dp_async_dsss_pool_state_t *s, dp_tlm_t *tlm, const char *p,
            uint32_t decim)
{
  if (dp_tlm_event_attach (&s->tlm_push, tlm, DP_TLM_OWN, p, "push") < 0)
    return DP_ERR_INVALID;
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      char sfx[24], name[DP_TLM_NAME_MAX];
      (void)snprintf (sfx, sizeof sfx, "r%zu", i);
      if (dp_tlm_name_join (name, p, sfx) != DP_OK
          || dp_async_dsss_receiver_set_telemetry (s->rx[i], tlm, name, decim)
                 != DP_OK)
        return DP_ERR_INVALID;
    }
  (void)snprintf (s->tlm_prefix, sizeof s->tlm_prefix, "%s", p);
  s->tlm_decim = decim;
  s->tlm       = tlm;
  lanes_map (s);
  return DP_OK;
}

int
dp_async_dsss_pool_set_telemetry (dp_async_dsss_pool_state_t *s, dp_tlm_t *tlm,
                                  const char *prefix, uint32_t decim)
{
  if (!tlm)
    {
      tlm_detach (s);
      lanes_destroy (s);
      return DP_OK;
    }
  const char *p = prefix ? prefix : "pool";
  if (decim == 0 || strlen (p) >= DP_TLM_NAME_MAX)
    return DP_ERR_INVALID;
  /* Keep the request this replaces, to put back on any refusal: the dry
     run below moves every receiver off whatever context it was on. */
  dp_tlm_t *const old_tlm   = s->tlm;
  const uint32_t  old_decim = s->tlm_decim;
  char            old_prefix[DP_TLM_NAME_MAX];
  memcpy (old_prefix, s->tlm_prefix, sizeof old_prefix);
  /* Every name must fit before ANY registers on the caller's context: the
     attach runs first on a scratch context, which then says whether the
     caller's table has room for the names it lacks. */
  dp_tlm_t *scratch = dp_tlm_create (1);
  int       fits    = 0;
  int       rc      = DP_ERR_INVALID;
  if (scratch)
    {
      fits = tlm_attach (s, scratch, p, decim) == DP_OK
             && dp_tlm_has_room_for (tlm, scratch);
      if (fits && old_tlm && s->lanes && group_events (s) > s->lanes->events)
        lanes_destroy (s); /* a chain changed: made anew below */
      if (fits && !lanes_ready (s, scratch, p, s->threads))
        {
          fits = 0;
          rc   = DP_ERR_MEMORY;
        }
      tlm_detach (s);
      dp_tlm_destroy (scratch);
    }
  if (fits)
    {
      if (tlm_attach (s, tlm, p, decim) == DP_OK)
        return DP_OK;
      tlm_detach (s); /* whole or nothing */
    }
  /* Refused: restore the previous request. Its names are already in its
     context, so re-registering them takes no slot and cannot fail. */
  if (old_tlm)
    (void)tlm_attach (s, old_tlm, old_prefix, old_decim);
  else
    lanes_destroy (s);
  return rc;
}

dp_async_dsss_receiver_state_t *
dp_async_dsss_pool_receiver (const dp_async_dsss_pool_state_t *s,
                             size_t                            receiver)
{
  return receiver < s->n_receivers ? s->rx[receiver] : NULL;
}

/* ── Serializable state ──────────────────────────────────────────────── */

typedef struct
{
  uint64_t n_receivers;
  int64_t  threads;
  uint64_t samples;
  uint64_t released_lost;
  uint64_t released_duplicate;
  uint64_t carry_len;
  uint64_t released_ghost;
  uint64_t hist_pos;
  uint64_t searching;      /* v5: 0 or 1, the search fed last period */
  uint64_t search_periods; /* v5: periods the search was fed          */
} async_dsss_pool_extra_t;

/* The ghost rule's history in the blob: each ring's length, then every
   carrier ring, then every code-lock ring, whole. */
static size_t
hist_bytes (const dp_async_dsss_pool_state_t *s)
{
  const size_t cells = s->n_receivers * s->ghost_window;
  return s->n_receivers * sizeof (uint64_t) + cells * sizeof *s->car_hist
         + cells * sizeof *s->cl_hist;
}

/* Whether ring slot b is one of a ring's last `len` steps, the head at
   `pos` (the slot the next step writes). */
static int
in_span (size_t b, size_t pos, size_t len, size_t w)
{
  return (pos + w - 1 - b) % w < len;
}

size_t
dp_async_dsss_pool_state_bytes (const dp_async_dsss_pool_state_t *s)
{
  size_t n = sizeof (dp_state_hdr_t) + sizeof (async_dsss_pool_extra_t)
             + s->group * sizeof *s->carry + hist_bytes (s);
  for (size_t i = 0; i < s->n_receivers; i++)
    n += dp_async_dsss_receiver_state_bytes (s->rx[i]);
  return n + dp_async_dsss_receiver_state_bytes (s->search);
}

void
dp_async_dsss_pool_get_state (const dp_async_dsss_pool_state_t *s, void *blob)
{
  DP_GET_OPEN (DP_ASYNC_DSSS_POOL_STATE_MAGIC,
               DP_ASYNC_DSSS_POOL_STATE_VERSION,
               dp_async_dsss_pool_state_bytes (s));
  async_dsss_pool_extra_t extra = {
    .n_receivers        = (uint64_t)s->n_receivers,
    .threads            = (int64_t)s->threads,
    .samples            = s->samples,
    .released_lost      = s->released_lost,
    .released_duplicate = s->released_duplicate,
    .carry_len          = (uint64_t)s->carry_len,
    .released_ghost     = s->released_ghost,
    .hist_pos           = (uint64_t)s->hist_pos,
    .searching          = (uint64_t)(s->searching != 0),
    .search_periods     = s->search_periods,
  };
  dp_w_bytes (&_w, &extra, sizeof extra);
  /* The whole buffer, its unused tail zeros (create, reset and every
     refill keep it so), so the blob is a function of the state alone. */
  dp_w_bytes (&_w, s->carry, s->group * sizeof *s->carry);
  /* The rings too: every entry outside a ring's span is 0 (hist_clear). */
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      const uint64_t len = (uint64_t)s->hist_len[i];
      dp_w_bytes (&_w, &len, sizeof len);
    }
  const size_t cells = s->n_receivers * s->ghost_window;
  dp_w_bytes (&_w, s->car_hist, cells * sizeof *s->car_hist);
  dp_w_bytes (&_w, s->cl_hist, cells * sizeof *s->cl_hist);
  for (size_t i = 0; i < s->n_receivers; i++)
    DP_W_CHILD (&_w, dp_async_dsss_receiver, s->rx[i]);
  DP_W_CHILD (&_w, dp_async_dsss_receiver, s->search);
}

/* The decode, child by child into the live receivers: a refusal part way
   leaves the earlier children restored, which the wrapper below undoes. */
static int
decode_state (dp_async_dsss_pool_state_t *s, const void *blob)
{
  DP_SET_OPEN (DP_ASYNC_DSSS_POOL_STATE_MAGIC,
               DP_ASYNC_DSSS_POOL_STATE_VERSION,
               dp_async_dsss_pool_state_bytes (s));
  /* Zeroed: dp_r_bytes leaves its destination alone on an errored reader,
     and the checks below read it before the error is looked at. */
  async_dsss_pool_extra_t extra = { 0 };
  dp_r_bytes (&_r, &extra, sizeof extra);
  if (extra.n_receivers != (uint64_t)s->n_receivers || extra.threads < 0
      || extra.threads > INT_MAX || extra.carry_len >= (uint64_t)s->group
      || extra.searching > 1)
    return DP_ERR_INVALID;
  const float _Complex *carry
      = dp_r_reserve (&_r, s->group * sizeof *s->carry);
  if (!carry)
    return DP_ERR_INVALID;
  /* Only what push() can leave: zeros past the carried samples. */
  for (size_t k = (size_t)extra.carry_len; k < s->group; k++)
    if (carry[k] != 0)
      return DP_ERR_INVALID;
  /* The rings, likewise only what control() can leave: a length up to the
     window, flags of 0 or 1, and zeros outside each ring's span. */
  const size_t n = s->n_receivers, w = s->ghost_window;
  if (extra.hist_pos >= (uint64_t)w)
    return DP_ERR_INVALID;
  const uint64_t *lens = dp_r_reserve (&_r, n * sizeof *lens);
  const double   *car  = dp_r_reserve (&_r, n * w * sizeof *car);
  const uint8_t  *cl   = dp_r_reserve (&_r, n * w * sizeof *cl);
  if (!lens || !car || !cl)
    return DP_ERR_INVALID;
  uint64_t len[DP_ASYNC_DSSS_POOL_MAX_RECEIVERS];
  memcpy (len, lens, n * sizeof *len); /* the blob need not be aligned */
  for (size_t i = 0; i < n; i++)
    {
      if (len[i] > (uint64_t)w)
        return DP_ERR_INVALID;
      for (size_t b = 0; b < w; b++)
        {
          double f;
          memcpy (&f, car + i * w + b, sizeof f);
          const uint8_t c = cl[i * w + b];
          if (in_span (b, (size_t)extra.hist_pos, (size_t)len[i], w)
                  ? !isfinite (f) || c > 1
                  : f != 0.0 || c != 0)
            return DP_ERR_INVALID;
        }
    }
  for (size_t i = 0; i < s->n_receivers; i++)
    DP_R_CHILD (&_r, dp_async_dsss_receiver, s->rx[i]);
  DP_R_CHILD (&_r, dp_async_dsss_receiver, s->search);
  /* The pool's own: every receiver pooled, the search search-only and
     never holding. */
  for (size_t i = 0; i < n; i++)
    if (!s->rx[i]->pooled || s->rx[i]->pick_want)
      return DP_ERR_INVALID;
  if (s->search->pooled || !s->search->pick_want
      || s->search->state != DP_ASYNC_DSSS_RX_SEARCHING)
    return DP_ERR_INVALID;
  /* A ring is one unbroken track, so it is held only by a tracking
     receiver: checked on the receivers just restored. */
  for (size_t i = 0; i < n; i++)
    if (len[i] && s->rx[i]->state != DP_ASYNC_DSSS_RX_TRACKING)
      return DP_ERR_INVALID;
  /* Always, not only when the count moved: the search's child blob carries
     the count its writer RESOLVED (its cores, its tiles), and the rule has
     to be applied on this machine (#2776). */
  if (s->tlm && !lanes_ready (s, s->tlm, s->tlm_prefix, (int)extra.threads))
    return DP_ERR_MEMORY;
  build_workers (s, (int)extra.threads);
  lanes_map (s);
  memcpy (s->carry, carry, s->group * sizeof *s->carry);
  s->carry_len          = (size_t)extra.carry_len;
  s->samples            = extra.samples;
  s->released_lost      = extra.released_lost;
  s->released_duplicate = extra.released_duplicate;
  s->released_ghost     = extra.released_ghost;
  s->hist_pos           = (size_t)extra.hist_pos;
  s->searching          = extra.searching != 0;
  s->search_periods     = extra.search_periods;
  memcpy (s->car_hist, car, n * w * sizeof *s->car_hist);
  memcpy (s->cl_hist, cl, n * w * sizeof *s->cl_hist);
  for (size_t i = 0; i < s->n_receivers; i++)
    {
      s->hist_len[i] = (size_t)len[i];
      s->n_sym[i]    = 0; /* the last push's symbols do not travel */
    }
  return DP_OK;
}

/* Whole or not at all: a snapshot of the state as it is, put back if the
   blob is refused anywhere -- the receivers decode in place, so a refusal
   at receiver k would otherwise leave 0..k-1 restored from the blob. */
int
dp_async_dsss_pool_set_state (dp_async_dsss_pool_state_t *s, const void *blob)
{
  const size_t bytes = dp_async_dsss_pool_state_bytes (s);
  void        *snap  = dp_xmalloc (bytes);
  dp_async_dsss_pool_get_state (s, snap);
  const int rc = decode_state (s, blob);
  if (rc != DP_OK)
    (void)decode_state (s, snap); /* its own state: cannot be refused */
  free (snap);
  return rc;
}
