/**
 * @file async_dsss_pool_core.h
 * @brief AsyncDsssPool -- N AsyncDsssReceivers on one stream under a
 *        controller (docs/design/async-dsss-receiver.md §5-§8).
 *
 * The pool owns one search and N receivers that each hold one signal
 * (docs/design/async-dsss-receiver.md §5). A pooled receiver has no search
 * of its own: holding nothing, it is idle (DP_ASYNC_DSSS_RX_IDLE) and costs
 * nothing until the controller seeds it. The search is a receiver in
 * search-only mode (dp_async_dsss_receiver_set_search_only()): it runs the
 * receivers' own pick on each dwell and reports the survivors instead of
 * seeding itself. N idle receivers therefore cost one search, not N.
 *
 * 1. **One search, while any receiver is idle.** push() feeds each whole
 *    code period to the search first, its tiles across the workers, and
 *    only while some receiver is idle: with every receiver holding there
 *    is nobody to hand a detection to, so it stops, and a fresh search
 *    starts on the period one is free.
 * 2. **Then the receivers, in parallel.** The same periods go to every
 *    receiver, one per task on the `dp_parallel` workers when at least two
 *    hold a signal (idle ones cost nothing, so they run inline). A receiver
 *    touches only its own state, so the result does not depend on the
 *    thread count: one thread and N give the same bytes.
 * 3. **Then the controller, serially, once a group of
 *    DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN code periods.** A receiver is fed
 *    exactly one code period (`code_len * sample_rate / chip_rate` samples,
 *    its floor when that is not whole) per call, the search and the
 *    receivers a group of those periods at a time, the workers joined once
 *    a group, on the grid of the pool's sample count from create or reset;
 *    push() keeps what is left past the last whole group and feeds it with
 *    the next push. Every call and every controller step is then a
 *    position in the stream, not a call boundary, so any blocking of one
 *    stream gives the same receivers, the same releases and the same
 *    symbols. The cost is latency: up to one group of a push waits for the
 *    next, and a release or a seed comes up to a group's periods less one
 *    after the period that called for it. It reads every receiver's
 *    status() and:
 *    - **releases the lost.** A receiver whose release rule fired (the
 *      emitter left, or the seed never locked) goes back to idle, and
 *      `released_lost` counts it. With `reacquire` the receiver lets go by
 *      itself, on its symbol lock alone; without it, it is lost once both
 *      lock flags are down, and the controller resets it.
 *    - **resolves duplicates.** Two receivers that hold a signal
 *      (refining or tracking) within one chip of each other's code phase,
 *      circularly, hold the same signal. The one that keeps it is the one
 *      tracking over the one refining, then the one in its state longer
 *      (status().state_samples: the first to lock), then the higher
 *      status().cn0_dbhz_est -- the C/N0 the search estimated at its seed,
 *      not a live one: the receiver keeps none while tracking -- then the
 *      lower index. The other is reset to idle.
 *    - **releases ghosts.** A receiver can take a strong emitter's
 *      Doppler-offset sidelobe, hundreds of chips from the emitter's own
 *      phase, where the duplicate key cannot see it: it despreads the
 *      emitter's own data. Two of its traits give it away together
 *      (doppler#2529), each over the same trailing window of
 *      @ref DP_ASYNC_DSSS_POOL_GHOST_WINDOW_S of whole code periods, both
 *      receivers tracking throughout:
 *      - its carrier moves in lockstep with a stronger holder's (a higher
 *        status().cn0_dbhz_est: stronger at its seed, as the search
 *        estimated it, since no receiver keeps a running estimate), a
 *        whole nonzero number k of lattice
 *        steps away: the carrier delta's mean is within
 *        @ref DP_ASYNC_DSSS_POOL_GHOST_EPS_HZ of k times chip_rate /
 *        (2 code_len), and its standard deviation below
 *        @ref DP_ASYNC_DSSS_POOL_GHOST_STILL_HZ. A sidelobe sits on its
 *        parent's carrier a tile away, and the carrier loop, updating
 *        once a code period from a squaring combine, reads that modulo
 *        half the epoch rate. Two emitters' carriers move apart.
 *      - its Dll holds code lock in fewer than
 *        @ref DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC of the window's periods: a
 *        sidelobe is not the code's triangle.
 *      Neither alone will do: a distinct emitter can co-move with another
 *      on the lattice (but holds code lock), and a true track near the
 *      floor loses code lock (but its carrier is its own). A ghost on its
 *      parent's own carrier (k = 0) is not this rule's: a true emitter
 *      sharing a stronger one's carrier looks the same
 *      (docs/design/async-dsss-receiver.md §8). It leaves by the loss
 *      release, and is held while it decodes its parent's data (its symbol
 *      lock up).
 *      dp_async_dsss_pool_ghost_of() is the test. The ghost is reset to
 *      idle, its ring emptied. Whether the search seeds that cell again is
 *      the search's sidelobe rule
 *      (dp_async_dsss_receiver_set_rank()): it models one clean code
 *      period, and a data transition in the parent's epoch can read its
 *      sidelobes far above that, where only the gate stands, so a
 *      re-seed is a rate, not excluded (doppler#3263 measures it).
 *    - **seeds the idle receivers.** The search's picks of the period just
 *      fed, strongest first, go to the idle receivers in index order
 *      (dp_async_dsss_receiver_seed()), each with its code phase at the
 *      receivers' next sample. A receiver whose refine declines its seed
 *      is idle again by itself. That seed's phase was excluded from the
 *      search until then, so it comes back only if a later dwell finds
 *      it.
 *    - **sets the search's levers.** Every holder's code phase, the ones
 *      just seeded included, becomes the search's exclusions
 *      (dp_async_dsss_receiver_set_exclusions()), so it never names a
 *      signal already held, and its pick count is the receivers still
 *      idle (one while none is, when the search is not fed). Both take
 *      effect at its next dwell.
 * 4. **Reports.** status() is a receiver's status now, symbols() the
 *    symbols it emitted during the last push(); both are as of the last
 *    whole period fed, since the controller runs right after it, so a
 *    released receiver never reads lost.
 *
 * Each restart of the search aligns its dwells to the block grid of the
 * pool's stream (a fresh search is reset at its first period).
 *
 * Lifecycle: create, then push() any number of times, reset() at any point,
 * destroy.
 *
 * @code
 * >>> import numpy as np
 * >>> from doppler.dsss import AsyncDsssPool
 * >>> from doppler.wfm import Gold
 * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
 * >>> pool = AsyncDsssPool(code, n_receivers=3, chip_rate=3.069e6,
 * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
 * ...                      doppler_uncertainty=500.0, threads=1)
 * >>> pool.n_receivers
 * 3
 * >>> pool.push(np.zeros(4096, dtype=np.complex64))   # holders: none
 * 0
 * >>> [pool.status(i).state for i in range(3)]         # all idle
 * [3, 3, 3]
 *
 * @endcode
 */
#ifndef DP_ASYNC_DSSS_POOL_CORE_H
#define DP_ASYNC_DSSS_POOL_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/dp_parallel.h"
#include "doppler/dp_state.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/lo/lo_core.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/cic/cic_core.h"
#include "doppler/resample/resample_core.h"
#include "doppler/psd/psd_core.h"
#include "doppler/detection/detection_core.h"
#include "doppler/spectral/spectral_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/fft/fft_core.h"
#include "doppler/acc_trace/acc_trace_core.h"
#include "doppler/carrier_acq/carrier_acq_core.h"
#include "doppler/resamp/resamp_core.h"
#include "doppler/hbdecim/hbdecim_core.h"
#include "doppler/carrier_nda/carrier_nda_core.h"
#include "doppler/ppe/ppe_core.h"
#include "doppler/correlation/correlation_core.h"
#ifdef __cplusplus
extern "C"
{
#endif

  /** Most receivers a pool runs: one pick per peak a dwell reports
   *  (@ref DP_ASYNC_DSSS_RX_MAX_PEAKS), so every idle receiver can be seeded
   *  from one dwell. */
#define DP_ASYNC_DSSS_POOL_MAX_RECEIVERS DP_ASYNC_DSSS_RX_MAX_PEAKS

  /** `status().state` for a receiver index past the pool: no such
   *  receiver. */
#define DP_ASYNC_DSSS_POOL_NO_RECEIVER (-1)

  /** FourCC type tag ("ADPL") stamped in a pool state blob's header. */
#define DP_ASYNC_DSSS_POOL_STATE_MAGIC   DP_FOURCC ('A', 'D', 'P', 'L')
/** Layout version of the pool state blob; a mismatch is rejected.
 * v4, not 3: 'ADPL' v3 was the cell-receiver pool this one replaced
 * (v0.48.0 - v0.73.0), and v0.74.0 shipped this pool as v2. Each version
 * of a magic names one layout, so this pool steps past every number the
 * magic has carried (#2569; scripts/check_state_versions.py). */
#define DP_ASYNC_DSSS_POOL_STATE_VERSION 9u /* v9: LockDet's stated rates (#4046); v8: the carry is a group of
                                              periods, and its receivers'
                                              blobs carry the exclusions'
                                              and picks' samples (ADRX
                                              v18); v7: its receivers' blobs carry
                                              the refine hand-over ring
                                              (ADRX v17, #2974); v6: the
                                              receivers' search child is
                                              the correlator's ('CORL',
                                              #2752 3.4b); v5: the
                                              controller's search */

  /** The ghost rule's window, s: the trailing span both its tests read
   *  (doppler#2529). */
#define DP_ASYNC_DSSS_POOL_GHOST_WINDOW_S 0.2
  /** Code periods the receivers step between joins: push() feeds the search
   *  and every receiver M periods at a time, on a grid of M periods counted
   *  from create or reset, each receiver call still one period, and the
   *  controller runs once at the end of each M (async-dsss-receiver.md §5).
   *  Joining once a period cost about 18 of the pool's 60 ns a sample at the
   *  415.1-B-1 point (nine receivers tracking, the search running), so
   *  fewer joins is the pool's main cost lever. At 16: `make bench-ab
   *  A=967275d78` (its commit, 3b41f5dd1), the push row at 415.1 with
   *  K = 9 and 16 threads: 54 to 43.5 ns a sample at 2.2 GHz and 66 to 43.2 at 2.8 GHz, on
   *  one host (the dev box), with a CONFIRM run and no row slower in both.
   *  The size is that measurement's, not derived (doppler#2778). */
#ifndef DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN
#define DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN 16u
#endif
  /** How near the lattice the mean carrier delta must sit, Hz. */
#define DP_ASYNC_DSSS_POOL_GHOST_EPS_HZ 10.0
  /** The stillness limit: the carrier delta's standard deviation over the
   *  window must be below this, Hz. */
#define DP_ASYNC_DSSS_POOL_GHOST_STILL_HZ 10.0
  /** The code-lock fraction a ghost holds below: of the window's steps,
   *  the share with status().code_locked set. */
#define DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC 0.2

  /**
   * @brief AsyncDsssPool state.
   *
   * Allocate with dp_async_dsss_pool_create().
   */
  typedef struct
  {
    dp_async_dsss_receiver_state_t **rx; /**< The receivers, n_receivers:
                                              pooled, so idle until seeded
                                              (set_pooled()).            */
    dp_async_dsss_receiver_state_t *search; /**< The controller's one search:
                                                 a search-only receiver
                                                 (set_search_only()) fed
                                                 the same periods while any
                                                 receiver is idle.        */
    bool     searching;    /**< Whether the search was fed the last period:
                                it restarts when it resumes.            */
    uint64_t search_periods; /**< Periods the search was fed since create
                                  or reset: what one search cost. It
                                  advances only while a receiver is idle
                                  (the search is fed then); with none
                                  idle it holds, so a pool of N receivers
                                  all holding a signal advances it by 0
                                  each push.                              */
    dp_pool_t *workers; /**< NULL when one thread: push() runs serially. */
    int        threads; /**< Workers asked for; 0 = the online cores. */
    float _Complex *sym_buf; /**< n_receivers rows of sym_cap symbols. */
    size_t          sym_cap; /**< Symbols one row holds.                */
    size_t         *n_sym;   /**< Symbols each receiver emitted, last push. */
    const float _Complex *feed_x; /**< The block push() is stepping.    */
    size_t                feed_n; /**< Samples in feed_x: one group
                                         while push() steps.        */
    size_t   period;             /**< Samples a code period: one receiver
                                      call.                             */
    size_t   group;              /**< Samples a join: period times
                                      DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN. */
    float _Complex *carry;       /**< The pushed samples past the last whole
                                      group, not yet fed: group long.   */
    size_t          carry_len;   /**< How many; < group.                */
    size_t   n_receivers;        /**< Receivers, fixed at create.         */
    uint64_t samples;            /**< Input samples pushed since create or
                                      reset: the pool's shared clock.   */
    uint64_t released_lost;      /**< Tracks that ended by the release rule. */
    uint64_t released_duplicate; /**< Duplicate holders it reset.          */
    uint64_t released_ghost;     /**< Sidelobe ghosts it reset.            */
    double   lattice_hz;   /**< The ghost lattice spacing: chip_rate /
                                (2 code_len), half the code-epoch rate. */
    size_t   ghost_window; /**< Controller steps (code periods) in the
                                ghost rule's window.                    */
    double  *car_hist;     /**< n_receivers rings of ghost_window carrier
                                estimates (status().doppler_hz), Hz.    */
    uint8_t *cl_hist;      /**< The same rings of status().code_locked. */
    size_t  *hist_len;     /**< Entries each ring holds: the controller
                                steps the receiver has been tracking in
                                a row, at most ghost_window. Every other
                                entry is 0.                             */
    size_t   hist_pos;     /**< The ring slot the next step writes; one
                                clock for every ring.                   */
    dp_tlm_t *tlm;               /**< Attached context; NULL = detached.  */
    char      tlm_prefix[DP_TLM_NAME_MAX]; /**< Its prefix.               */
    uint32_t  tlm_decim;                   /**< Its decimation.           */
    dp_tlm_event_t tlm_push; /**< "<prefix>.push": numbers push()'s input. */
    uint64_t feed_place;     /**< Where feed_x lies on the context's index;
                                  read only while attached.                */
  } dp_async_dsss_pool_state_t;

  /**
   * @brief Create a pool of @p n_receivers receivers built alike.
   *
   * Every parameter after @p n_receivers and before @p threads is
   * dp_async_dsss_receiver_create()'s, passed through to each receiver
   * unchanged; see it for each one's meaning, range and default. Each
   * receiver's search engine is then set to one thread.
   *
   * @param code         Spreading code, 0/1 chips.
   * @param code_len     Chips in @p code.
   * @param n_receivers  Receivers, 1 to @ref DP_ASYNC_DSSS_POOL_MAX_RECEIVERS;
   *                     the most signals the pool holds at once (default 3).
   * @param chip_rate    Chip rate, Hz.
   * @param symbol_rate  Symbol rate, Hz.
   * @param sample_rate  The rate of the samples pushed, Hz: any ratio to
   *                     chip_rate of at least one, or 0 for two samples a
   *                     chip (AsyncDsssReceiver's).
   * @param m            PSK order: 2 (BPSK). Any other is refused, and @p why
   *                     names it: QPSK and 8PSK are not supported yet
   *                     (doppler#4159).
   * @param cn0_dbhz     Design C/N0, dB-Hz.
   * @param pfa          Search false-alarm probability.
   * @param pd           Search detection probability.
   * @param doppler_uncertainty  Doppler search half-range, Hz.
   * @param segments     Dll segments per code period.
   * @param sps          Demodulator samples per symbol.
   * @param differential Differential detection (nonzero) or coherent.
   * @param refine_max_error_db  Refine stage's allowed loss, dB.
   * @param refine_samples_per_symbol  With @p refine_n_fft, the refine
   *                     stage's block (AsyncDsssReceiver's).
   * @param refine_design_margin_db  Refine stage's design margin, dB; acts
   *                     only with the fine estimate off (no design at this
   *                     configuration).
   * @param refine_n_fft  With @p refine_samples_per_symbol, the refine
   *                     stage's block.
   * @param refine_zero_pad  Refine stage's zero-pad factor; acts only with
   *                     the fine estimate off.
   * @param refine_sequential  Refine stage's sequential mode; acts only
   *                     with the fine estimate off.
   * @param refine_max_n_blocks  Refine stage's block cap.
   * @param carrier_freq_hz  RF carrier for code aiding, Hz; 0 = none.
   * @param fade_hold_s  The release rule's hold time, s (default 2.0
   *                        here: a pool whose receivers never release
   *                        never frees one). 0 = never lost.
   * @param reacquire    The receiver's own release-to-search.
   * @param code_only_s  Code-only window, s: sets the slow-time depth D.
   * @param doppler_rate Doppler rate bound, Hz/s. The receivers' carrier loops
   *                     are second order. A rate steeper than
   *                     dp_async_dsss_receiver_max_doppler_rate() is refused,
   *                     and @p why gives the most they hold: 67 Hz/s at the
   *                     415.1-B-1 floor and 2.2 GHz, 62 at 2.8 GHz, and half
   *                     that with @p refine off. For more,
   *                     pre-compensate the signals or run an
   *                     AsyncDsssReceiver with @p refine on for each.
   * @param threads      Workers push() steps the receivers on, the calling
   *                     thread included: 1 = serial, 0 = the online cores
   *                     (default). Beside the receivers at most
   *                     @p n_receivers + 1 run (one for one receiver):
   *                     the controller's search is one more task there.
   *                     Where a dwell of the search ends it runs before
   *                     them instead, on the requested count. A search one
   *                     epoch deep takes at most one worker a Doppler
   *                     tile; a deeper one fans its once-a-block stages
   *                     (async-dsss-receiver.md §5).
   * @param refine       The receivers' own refine: false hands a seed
   *                     straight to tracking, and is refused, as the
   *                     receiver refuses it, when the search's depth is
   *                     under 25 (dp_async_dsss_receiver_create()). Default
   *                     true.
   * @param why    Where a refusal's sentence goes when it is @p m or
   *               @p doppler_rate that is refused; NULL for every other
   *               refusal and when the object is built. Good until this
   *               thread's next refusal. May be NULL.
   * @return A new pool, every receiver idle; NULL on an invalid
   *         argument, or one any receiver refuses.
   * @note Caller must call dp_async_dsss_pool_destroy() when done.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=3, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0, threads=1)
   * >>> (pool.n_receivers, pool.threads, pool.coherent_bins)
   * (3, 1, 1)
   * >>> AsyncDsssPool(code, n_receivers=17)    # one rank per peak: 16 at most
   * Traceback (most recent call last):
   *     ...
   * ValueError: AsyncDsssPool: refused: ...
   *
   * @endcode
   */
  dp_async_dsss_pool_state_t *dp_async_dsss_pool_create_why (
      const uint8_t *code, size_t code_len, size_t n_receivers,
      double chip_rate, double symbol_rate, double sample_rate, int m,
      double cn0_dbhz, double pfa, double pd, double doppler_uncertainty,
      size_t segments, size_t sps, int differential,
      double refine_max_error_db, size_t refine_samples_per_symbol,
      double refine_design_margin_db, size_t refine_n_fft,
      size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, double code_only_s,
      double doppler_rate, int threads, bool refine, const char **why);

  /**
   * @brief dp_async_dsss_pool_create_why() without the sentence: the same pool,
   *        and NULL in the same cases.
   *
   * @param code,code_len           The code and its length, chips.
   * @param n_receivers             Receivers, the most signals held.
   * @param chip_rate,symbol_rate,sample_rate  The rates, Hz.
   * @param m                       PSK order: 2 (BPSK).
   * @param cn0_dbhz,pfa,pd         The design point.
   * @param doppler_uncertainty     Half the searched span, Hz.
   * @param segments,sps            The tracking chain's grid.
   * @param differential            Differential demap.
   * @param refine_max_error_db,refine_samples_per_symbol  The refine's.
   * @param refine_design_margin_db,refine_n_fft,refine_zero_pad  The refine's.
   * @param refine_sequential,refine_max_n_blocks  The refine's.
   * @param carrier_freq_hz         The carrier, Hz; 0 for none.
   * @param fade_hold_s,reacquire  The release rule.
   * @param code_only_s             The code-only window, s.
   * @param doppler_rate            The Doppler rate bound, Hz/s.
   * @param threads                 Worker threads; 0 for the default.
   * @param refine                  Refine before tracking.
   * @return The pool, or NULL where dp_async_dsss_pool_create_why()
   *         refuses.
   */
  dp_async_dsss_pool_state_t *dp_async_dsss_pool_create (
      const uint8_t *code, size_t code_len, size_t n_receivers,
      double chip_rate, double symbol_rate, double sample_rate, int m,
      double cn0_dbhz, double pfa, double pd, double doppler_uncertainty,
      size_t segments, size_t sps, int differential,
      double refine_max_error_db, size_t refine_samples_per_symbol,
      double refine_design_margin_db, size_t refine_n_fft,
      size_t refine_zero_pad, bool refine_sequential,
      size_t refine_max_n_blocks, double carrier_freq_hz,
      double fade_hold_s, bool reacquire, double code_only_s,
      double doppler_rate, int threads, bool refine);

  /**
   * @brief A pool of receivers at the CCSDS 415.1-B-1 specification point
   *        (doppler/ccsds/ccsds_415.h): the `Ccsds415Pool` view.
   *
   * dp_async_dsss_pool_create() with the arguments dp_ccsds_415_rx() fills,
   * as dp_async_dsss_receiver_create_ccsds415() reads them for one
   * receiver, and like that receiver each of these finds its bits' sign in
   * the frame's code-only window
   * (dp_async_dsss_receiver_configure_reference()). status().polarity_known
   * says when; until then its symbols may be inverted. A released receiver
   * forgets the sign, so the next signal it takes starts without one.
   *
   * @param code             The mission's spreading code, one chip a byte
   *                         (0/1): 1,023 chips. Any other length is refused.
   * @param code_len         Its length; must be #DP_CCSDS_415_SF.
   * @param n_receivers      Receivers in the pool, 1 to
   *                         #DP_ASYNC_DSSS_POOL_MAX_RECEIVERS.
   * @param carrier_freq_hz  The carrier, F_fwd: 2.2 to 2.8 GHz at the point;
   *                         built from #DP_CCSDS_415_RX_FC_MIN to
   *                         #DP_CCSDS_415_RX_FC_MAX at @p sample_rate.
   * @param fade_hold_s      A receiver whose symbol lock is down longer than
   *                         this is released, whatever its code lock says; 0
   *                         never releases one.
   * @param threads          Worker threads; 0 is the pool's own choice.
   * @param refine           The refine stage on (true) or off.
   * @param sample_rate      The rate of the samples push() is fed, complex
   *                         samples a second: 11 MSa/s (#DP_CCSDS_415_FS)
   *                         by default. The receivers' error rate is
   *                         measured at 11 MSa/s only.
   * @param why              Set to the refusal's sentence; may be NULL.
   * @return The pool, or NULL with @p why set: dp_ccsds_415_rx()'s
   *         refusals, @p n_receivers out of range, or @p threads < 0.
   *
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import Ccsds415Pool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023), np.uint8)
   * >>> pool = Ccsds415Pool(code, n_receivers=2, carrier_freq_hz=2.8e9)
   * >>> pool.n_receivers
   * 2
   * @endcode
   */
  dp_async_dsss_pool_state_t *dp_async_dsss_pool_create_ccsds415 (
      const uint8_t *code, size_t code_len, size_t n_receivers,
      double carrier_freq_hz, double fade_hold_s, int threads,
      bool refine, double sample_rate, const char **why);

  /**
   * @brief Destroy a pool and every receiver.
   * @param state  May be NULL.
   */
  void dp_async_dsss_pool_destroy (dp_async_dsss_pool_state_t *state);

  /**
   * @brief Every receiver back to idle and the search to no exclusions;
   *        the clock, the release counts, the search's period count and
   *        the ghost history back to 0.
   * @param state  Must be non-NULL.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, chip_rate=3.069e6, symbol_rate=2700.0,
   * ...                      sample_rate=6.138e6, doppler_uncertainty=500.0, threads=1)
   * >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
   * >>> pool.samples
   * 2046
   * >>> pool.reset()
   * >>> pool.samples
   * 0
   *
   * @endcode
   */
  void dp_async_dsss_pool_reset (dp_async_dsss_pool_state_t *state);

  /** @brief Bytes in the blob dp_async_dsss_pool_get_state() writes: the
   *  envelope, the pool's own fields, and every receiver's own blob.
   *  @param state  Must be non-NULL.
   *  @return The blob size in bytes; it depends on the receiver count,
   *          the code period and each receiver's own state size. */
  size_t
  dp_async_dsss_pool_state_bytes (const dp_async_dsss_pool_state_t *state);

  /** @brief Write the state into @p blob: the clock, the release counts,
   *  the thread count (a mutator's value, #2022), the samples carried to
   *  the next whole period, the ghost rule's history (each receiver's
   *  carriers and code-lock flags over its window), and each receiver's
   *  state, and the search's, which carries the exclusions the controller
   *  gave it. The last push's symbols
   *  do not travel.
   *  @param state  Must be non-NULL.
   *  @param blob   Destination; at least
   *                dp_async_dsss_pool_state_bytes() bytes. */
  void dp_async_dsss_pool_get_state (const dp_async_dsss_pool_state_t *state,
                                     void                             *blob);

  /** @brief Restore the state, whole or not at all. `DP_ERR_INVALID` on
   *  a blob of another object or version, another receiver count, a carry
   *  of a group (DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN periods) or more, a ghost history control() cannot leave (a length
   *  past the window, a flag other than 0 or 1, a nonzero entry outside a
   *  ring's span, or a history on a receiver not tracking), or a receiver
   *  blob its receiver refuses; a
   *  refusal leaves the pool and every receiver as they were.
   *  @param state  Must be non-NULL; built with the same code, receiver
   *                count and geometry as the writer.
   *  @param blob   A blob from dp_async_dsss_pool_get_state().
   *  @return DP_OK, or DP_ERR_INVALID as above. */
  int dp_async_dsss_pool_set_state (dp_async_dsss_pool_state_t *state,
                                    const void                 *blob);

  /** @brief Workers push() steps the receivers on, the calling thread
   *  included: what set_threads() asked for, at most n_receivers + 1
   *  (1 for one receiver), and the online cores for 0. Where a dwell of
   *  the search ends, the search uses the requested count instead.
   *  @param state  Must be non-NULL.
   *  @return The effective worker count, >= 1. */
  int dp_async_dsss_pool_get_threads (const dp_async_dsss_pool_state_t *state);

  /** @brief The receivers' slow-time depth D, epochs per coherent block
   *  (dp_async_dsss_receiver_get_coherent_bins()); alike for all.
   *  @param state  Must be non-NULL.
   *  @return D, read from receiver 0. */
  size_t
  dp_async_dsss_pool_get_coherent_bins (const dp_async_dsss_pool_state_t *state);

  /**
   * @brief Step every receiver on one block, running the controller at
   *        every group of code periods it completes.
   *
   * Hands every whole group of DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN code
   * periods it completes to the search and every receiver, one period a
   * call (header steps 1 and 2), keeps each one's symbols for symbols(),
   * and after each group releases the lost, resolves duplicates, releases
   * ghosts, seeds the idle receivers and sets the search's levers (step
   * 3). The samples past the last whole group are kept for
   * the next push. Accepts any block size, and state carries across calls:
   * the result is a function of the stream, not of its blocking.
   *
   * @param state  Must be non-NULL.
   * @param x      Input cf32 samples.
   * @param x_len  Number of input samples.
   * @return The receivers holding a signal (refining or tracking) at the
   *         end of the block.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0, threads=1)
   * >>> pool.push(np.zeros(2046, dtype=np.complex64))
   * 0
   *
   * @endcode
   */
  size_t dp_async_dsss_pool_push (dp_async_dsss_pool_state_t *state,
                                  const float _Complex *x, size_t x_len);

  /**
   * @brief Receiver @p receiver's status, now.
   *
   * dp_async_dsss_receiver_status() of that receiver, as of the last whole
   * code period fed, after the controller's step on it: a receiver the
   * controller released reads idle. A
   * @p receiver past the pool returns a zeroed record with
   * `state` @ref DP_ASYNC_DSSS_POOL_NO_RECEIVER.
   *
   * @param state     Must be non-NULL.
   * @param receiver  0 to n_receivers - 1.
   * @return The status record.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0, threads=1)
   * >>> (pool.status(0).state, pool.status(2).state)  # 3 idle; 2 is past
   * (3, -1)
   *
   * @endcode
   */
  dp_async_dsss_receiver_status_t
  dp_async_dsss_pool_status (const dp_async_dsss_pool_state_t *state,
                             size_t                            receiver);

  /** @brief The most symbols symbols() can return: the largest count any
   *  receiver emitted during the last push().
   *  @param state  Must be non-NULL.
   *  @return The largest per-receiver symbol count from the last push();
   *          0 before the first push and after reset() or set_state(). */
  size_t
  dp_async_dsss_pool_symbols_max_out (const dp_async_dsss_pool_state_t *state);

  /**
   * @brief The symbols receiver @p receiver emitted during the last push().
   *
   * Empty for a receiver that was idle, refining or lost throughout
   * the push, and for a @p receiver past the pool. Tracking emits symbols
   * whether or not they are a signal's (dp_async_dsss_receiver_steps()):
   * read status().locked for that. A push replaces them, and set_state()
   * and reset() clear them.
   *
   * @param state     Must be non-NULL.
   * @param receiver  0 to n_receivers - 1.
   * @param out       Output symbols.
   * @param max_out   Capacity of @p out; the symbols past it are not
   *                  written.
   * @return Symbols written.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0, threads=1)
   * >>> _ = pool.push(np.zeros(2046, dtype=np.complex64))
   * >>> pool.symbols(0).size                    # idle: nothing yet
   * 0
   *
   * @endcode
   */
  size_t dp_async_dsss_pool_symbols (const dp_async_dsss_pool_state_t *state,
                                     size_t receiver, float _Complex *out,
                                     size_t max_out);

  /**
   * @brief Set the workers push() steps the receivers on.
   *
   * The receivers' results do not change with it (header step 2); only
   * the time a push takes does. A mutator's value, so it travels in the
   * state blob (#2022).
   *
   * @param state  Must be non-NULL.
   * @param n      1 = serial, 0 = the online cores. Beside the receivers at
   *               most n_receivers + 1 run (1 for one receiver); where a
   *               dwell of the search ends, the search uses the requested
   *               count.
   * @return `DP_OK`; `DP_ERR_INVALID` (unchanged) on a negative @p n, or
   *         on one that would run more than one worker while a telemetry
   *         context is attached (dp_async_dsss_pool_set_telemetry()).
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0)
   * >>> pool.set_threads(1)
   * >>> pool.threads
   * 1
   *
   * @endcode
   */
  int dp_async_dsss_pool_set_threads (dp_async_dsss_pool_state_t *state,
                                      int                         n);

  /**
   * @brief Attach (or detach) a telemetry context across every receiver.
   *
   * Receiver i reports under "<prefix>.r<i>" exactly as
   * dp_async_dsss_receiver_set_telemetry() describes, on the one context.
   * A context is single-producer, so this needs one producer: it is
   * refused unless push() runs on one worker (get_threads() 1), and while
   * a context is attached set_threads() refuses more. Parallel telemetry,
   * one context per receiver, is doppler#2547.
   *
   * A record is on the pushed sample its event closed on, however the input
   * is cut into pushes; dp_tlm_set_now() before a push names its first
   * sample. What a push leaves over, less than a group of code periods, runs
   * with the next push and keeps its samples: where a caller's numbers jump
   * between the two, it counts as lying directly before the new push.
   *
   * Whole or nothing: every receiver's names must fit before any
   * registers on @p tlm (they are first attached to a scratch context),
   * and a refusal leaves the pool on its previous context, or detached.
   * The attachment is a request kept on the pool, so a receiver the
   * controller resets keeps reporting under the same names.
   *
   * @param state   Must be non-NULL.
   * @param tlm     Context to attach, or NULL to detach every receiver.
   * @param prefix  Probe-name prefix; NULL means "pool".
   * @param decim   Emit every decim-th event on each probe; >= 1.
   * @return `DP_OK`; `DP_ERR_INVALID` on more than one worker, decim 0, a
   *         prefix too long for a receiver's names, or no room for them.
   * @code
   * >>> import numpy as np
   * >>> from doppler.dsss import AsyncDsssPool
   * >>> from doppler.telemetry import Telemetry
   * >>> from doppler.wfm import Gold
   * >>> code = np.asarray(Gold().generate(1023)).astype(np.uint8)
   * >>> pool = AsyncDsssPool(code, n_receivers=2, chip_rate=3.069e6,
   * ...                      symbol_rate=2700.0, sample_rate=6.138e6,
   * ...                      doppler_uncertainty=500.0, threads=1)
   * >>> tlm = Telemetry(1 << 16)
   * >>> pool.set_telemetry(tlm, "pool")
   * >>> sorted(p for p in tlm.probe_names if p.endswith(".state"))
   * ['pool.r0.state', 'pool.r1.state']
   *
   * @endcode
   */
  int dp_async_dsss_pool_set_telemetry (dp_async_dsss_pool_state_t *state,
                                        dp_tlm_t *tlm, const char *prefix,
                                        uint32_t decim);

  /**
   * @brief Whether receiver @p j tracks a Doppler-offset sidelobe of
   *        receiver @p i's signal, by the controller's ghost rule (header
   *        step 3) over the history it holds now.
   *
   * Both tests over the last @ref DP_ASYNC_DSSS_POOL_GHOST_WINDOW_S of
   * controller steps: @p j's carrier minus @p i's has a mean within
   * @ref DP_ASYNC_DSSS_POOL_GHOST_EPS_HZ of a nonzero multiple of
   * `lattice_hz` and a standard deviation below
   * @ref DP_ASYNC_DSSS_POOL_GHOST_STILL_HZ, and @p j held code lock in fewer
   * than @ref DP_ASYNC_DSSS_POOL_GHOST_LOCK_FRAC of those steps. Both must
   * have tracked the whole window. Which of the two is stronger is the
   * controller's question, not this one's.
   *
   * @param state  Must be non-NULL.
   * @param i      The stronger holder.
   * @param j      The candidate ghost.
   * @return 1 if @p j is @p i's ghost; 0 otherwise, and for an index past
   *         the pool or @p i equal to @p j.
   */
  int dp_async_dsss_pool_ghost_of (const dp_async_dsss_pool_state_t *state,
                                   size_t i, size_t j);

  /**
   * @brief Borrow receiver @p receiver, for C-only configuration: its chain
   *        settings (dp_async_dsss_receiver_configure_chain_raw()), which
   *        every chain it builds keeps.
   *
   * dp_async_dsss_receiver_configure_lock_raw() retunes only the Dll the
   * receiver holds at the call: every seed and hand-over builds a fresh
   * track chain with the derived lock sizing, so a lock set through the
   * borrow on an idle receiver never reaches a tracking chain, and one set
   * while tracking lasts until the next release. Call it on a tracking
   * receiver, as its own header says, and again after each hand-over.
   *
   * Not for telemetry: dp_async_dsss_pool_set_telemetry() is the one
   * route that keeps a context to one producer. A borrowed receiver is
   * pooled: it does not search, and the controller seeds it only from the
   * search's picks.
   *
   * @param state     Must be non-NULL.
   * @param receiver  0 to n_receivers - 1.
   * @return The receiver, owned by the pool; NULL past the pool.
   */
  dp_async_dsss_receiver_state_t *
  dp_async_dsss_pool_receiver (const dp_async_dsss_pool_state_t *state,
                               size_t                            receiver);

#ifdef __cplusplus
}
#endif

#endif /* DP_ASYNC_DSSS_POOL_CORE_H */
