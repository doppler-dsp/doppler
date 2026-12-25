/**
 * @file async_dsss_receiver_private.h
 * @brief A receiver's roles inside an AsyncDsssPool: pooled (idle until
 *        seeded) and search-only (the controller's one search).
 *
 * The pool's plumbing (docs/design/async-dsss-receiver.md §5, §6), kept
 * out of async_dsss_receiver_core.h so the receiver's documented API does
 * not carry them. They are still exported: this header sits under
 * native/inc, so it is installed and its symbols are in
 * cmake/public-symbols.txt, which is what lets the pool, a separate
 * component, link to them. No caller is promised them; the pool is the one
 * user, and it sets both at create. Both values still
 * travel in the receiver's blob (v15) -- a pooled receiver restores pooled
 * and idle, a search restores its pick count -- pinned by
 * test_async_dsss_receiver_core's round trip.
 */
#ifndef DP_ASYNC_DSSS_RECEIVER_PRIVATE_H
#define DP_ASYNC_DSSS_RECEIVER_PRIVATE_H

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/correlator/correlator_core.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* The measured numbers of dp_async_dsss_receiver_settle_rule(), each the worst
   over 4 to 10 dB and timing bandwidths of 0.0025 to 0.01 (doppler#4040).
   `validate_mpsk_receiver_dttl --settle N` prints them and its --check holds
   them. `bn` is the timing loop's bandwidth, the errors are in symbols. */
/** The strobe's error squared is this times bn, where it decides a slip. */
#define DP_ADR_SETTLE_JITTER 0.29
/** Rate over bn times this is how much nearer the slip point a rate brings. */
#define DP_ADR_SETTLE_SHIFT 0.32
/** Rate over bn times this is how far off the loop's rate already put it. */
#define DP_ADR_SETTLE_OPEN 0.73
/** The rms scatter about that. */
#define DP_ADR_SETTLE_SCATTER 0.036

/**
 * @brief dp_async_dsss_receiver_create() without its last step, the one
 *        use of the search's memory: for a receiver that will not search.
 *
 * A pool's receivers idle until the controller seeds them, so their search's
 * memory stays unused, and costs neither time at create nor resident memory
 * (doppler#4048). The receiver is otherwise the same one, bit for bit; if
 * it does search, its first dwell pays for the memory's first use.
 *
 * Every parameter is dp_async_dsss_receiver_create()'s of the same name.
 *
 * @param code,code_len           The code and its length, chips.
 * @param chip_rate,symbol_rate,sample_rate  The rates, Hz.
 * @param m                       PSK order.
 * @param cn0_dbhz,pfa,pd         The design point.
 * @param doppler_uncertainty     Half the searched span, Hz.
 * @param segments,sps            The tracking chain's grid.
 * @param differential            Differential demap.
 * @param refine_max_error_db,refine_samples_per_symbol  The refine's.
 * @param refine_design_margin_db,refine_n_fft,refine_zero_pad  The refine's.
 * @param refine_sequential,refine_max_n_blocks  The refine's.
 * @param carrier_freq_hz         The carrier, Hz; 0 for none.
 * @param lost_confirm_s,reacquire  The release rule.
 * @param code_only_s             The code-only window, s.
 * @param doppler_rate            The Doppler rate bound, Hz/s.
 * @param refine                  Refine before tracking.
 * @return The receiver, or NULL where dp_async_dsss_receiver_create()
 *         refuses.
 */
dp_async_dsss_receiver_state_t *dp__async_dsss_receiver_create_cold (
    const uint8_t *code, size_t code_len, double chip_rate, double symbol_rate,
    double sample_rate, int m, double cn0_dbhz, double pfa, double pd,
    double doppler_uncertainty, size_t segments, size_t sps, int differential,
    double refine_max_error_db, size_t refine_samples_per_symbol,
    double refine_design_margin_db, size_t refine_n_fft,
    size_t refine_zero_pad, bool refine_sequential, size_t refine_max_n_blocks,
    double carrier_freq_hz, double lost_confirm_s, bool reacquire,
    double code_only_s, double doppler_rate, bool refine);

/**
 * @brief Make a receiver a pooled one: while it holds nothing it is idle
 *        (DP_ASYNC_DSSS_RX_IDLE), consuming samples without searching, until
 *        a controller seeds it (docs/design/async-dsss-receiver.md §6).
 *
 * A pool's receivers do not search for themselves: the controller's one
 * search finds the signals and seed() hands each to an idle receiver
 * (§5). Pooled, reset() and a release with `reacquire` return the
 * receiver to idle instead of to its own search, and seed() is taken
 * while idle as while searching. Turning it on while searching goes
 * idle at once; turning it off while idle restarts the search. A
 * receiver that holds a signal keeps it either way.
 *
 * @param state  Must be non-NULL.
 * @param on     Pooled or not.
 * @return `DP_OK`.
 */
int dp_async_dsss_receiver_set_pooled (dp_async_dsss_receiver_state_t *state,
                                       bool on);

/**
 * @brief Make a receiver a controller's search: each dwell's pick runs
 *        for ranks 0 … @p n_picks - 1 and the survivors are kept for
 *        take_picks(), and the receiver never seeds itself.
 *
 * The pool's one search (docs/design/async-dsss-receiver.md §5) is a
 * receiver in this mode, fed the same samples as the pool's receivers.
 * A dwell that decides inside a call runs the pick of §7.2 once per rank
 * against the exclusions (set_exclusions(), read at the call's first
 * sample and carried forward with it), and each surviving peak is kept
 * with its code phase carried to the sample after the call: the phase
 * seed() wants on a receiver fed the same call. A peak outside the seed
 * domain is counted in `refused_hits`, as a normal receiver counts it.
 * Picks accumulate, up to DP_ASYNC_DSSS_RX_MAX_PEAKS, until taken. 0 is a
 * normal receiver again, its waiting picks dropped.
 *
 * @param state    Must be non-NULL.
 * @param n_picks  Ranks a dwell reports, at most DP_ASYNC_DSSS_RX_MAX_PEAKS;
 *                 0 = off.
 * @return `DP_OK`, or `DP_ERR_INVALID` (nothing changes) past the cap.
 */
int dp_async_dsss_receiver_set_search_only (
    dp_async_dsss_receiver_state_t *state, size_t n_picks);

/**
 * @brief Take a search-only receiver's waiting picks, in the order their
 *        dwells found them (each dwell's strongest first), and clear them.
 *
 * A pick waits until taken. Taken calls after the one that found it, its
 * phase is carried to the sample after the last one fed, dilated with a
 * carrier, as a hit is carried to its hand-off; and a signal a later dwell
 * picks again (within the exclusions' one chip) replaces its waiting pick
 * with the fresher estimate, so the list holds each signal once.
 *
 * @param state         Must be non-NULL.
 * @param chip_phase    Out: each pick's code phase at the sample after
 *                      the last one fed, chips; at least @p max.
 * @param doppler_hz    Out: its Doppler estimate, Hz.
 * @param cn0_dbhz      Out: its C/N0 estimate, dB-Hz.
 * @param max           Capacity of each array.
 * @return The picks written, at most @p max; any past it are dropped.
 */
size_t dp_async_dsss_receiver_take_picks (
    dp_async_dsss_receiver_state_t *state, double *chip_phase,
    double *doppler_hz, double *cn0_dbhz, size_t max);

/**
 * @brief Whether the refine has decided: its carrier estimator is ready
 *        (and, with the fine hand-over on, the fine dwell is in), or it has
 *        given up at its block cap. The one predicate the receiver's own
 *        steps() and its period loop ask, exported for a test that stops a
 *        stream at that point (a checkpoint taken there) rather than keep a
 *        copy that drifts. No caller is promised it.
 *
 * @param state  Must be non-NULL, refining or not.
 * @return 1 when decided, else 0.
 */
int dp__async_dsss_receiver_refine_decided (
    const dp_async_dsss_receiver_state_t *state);

/**
 * @brief Silence the strobe-time probe ("<prefix>.sym.t") and stop its
 *        per-symbol work, keeping it registered: a test's control.
 *
 * With @p off set, the receiver runs the chain exactly as with no
 * attachment of this probe -- dp_mpsk_receiver_steps(), not the at form --
 * and emits no ".sym.t" record, while every other probe keeps its id. So a
 * test compares the other records with the probe live and silent, record
 * for record (test_async_dsss_receiver_core.c). Never set by a caller.
 *
 * @param s    Must be non-NULL.
 * @param off  1 to silence, 0 to restore.
 */
static inline void
dp__async_dsss_receiver_sym_t_off (dp_async_dsss_receiver_state_t *s, int off)
{
  s->sym_t_off = off != 0;
}

#ifdef __cplusplus
}
#endif

#endif /* DP_ASYNC_DSSS_RECEIVER_PRIVATE_H */
