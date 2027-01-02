/**
 * @file dp_tlm_core.h
 * @brief Lightweight scalar telemetry taps for running DSP objects.
 *
 * A `dp_tlm_t` context lets a hot loop publish named scalar time series
 * (tracking-loop stress, AGC gain, lock metrics, ...) without perturbing the
 * signal path:
 *
 *   - **Detached (the default)**: an instrumented object holds a NULL
 *     `dp_tlm_t *`; every probe site is a single pointer load and a
 *     predicted-not-taken branch, and only at *event* rate (per recovered
 *     symbol, per gain update) — never per input sample.  Consumers who want
 *     literal zero can compile with `-DDP_TLM_DISABLE`, which turns the
 *     probe-site macros, DP_TLM() and DP_TLM_LATCH(), and the calls on a
 *     ::dp_tlm_event_t into nothing.
 *   - **Attached**: each emit is a per-probe decimation check plus one
 *     16-byte record written into a lock-free VM-mirrored SPSC ring
 *     (buffer/buffer.h).  The write never blocks and never allocates; on
 *     overrun the record is dropped and counted, so a slow (or absent)
 *     reader can never stall the DSP thread.
 *
 * @section tlm_lossless Drops are preventable, not merely countable
 * Dropping is the ring's *fallback*, not the intended steady state.  Because
 * no probe can emit more than once per input sample, a block of @c N inputs
 * emits at most `dp_tlm_probe_count() * N` records, and an object that holds
 * samples from one block to the next adds those — see dp_tlm_block_bound().
 * A ring sized to that bound and drained to empty at every block boundary
 * therefore *cannot* overflow, which is what dp_tlm_capture_open()
 * (dp_tlm_capture/dp_tlm_capture_core.h) sets up for you.  Prefer a capture
 * to a hand-rolled drain loop: guessing a ring size and hoping the reader keeps up
 * is the failure mode this bound exists to retire.
 *
 * @section tlm_threading Threading contract
 * The ring is single-producer / single-consumer:
 *
 *   - All objects attached to one context must step on ONE producer thread
 *     (true of any doppler pipeline).  Use one context per pipeline/thread.
 *   - `dp_tlm_read()` may run concurrently on one consumer thread — that
 *     hand-off is the ring's whole design.
 *   - Probe registration (`dp_tlm_probe`, i.e. `obj_set_telemetry`) must
 *     complete before the producer starts stepping: the probe table is
 *     written unlocked at setup time.
 *
 * @section tlm_time Times: a sample counter with probe enables
 * An event is an ENABLE: when it fires, dp_tlm_latch() notes the input sample
 * that was being taken and counts the event, and every probe registered on it
 * (dp_tlm_probe_on()) reports at that sample, under that number.  Probes on one
 * enable therefore cannot disagree about when it was, and thinned alike they
 * keep the same events.
 *
 * Where nothing finer is known there is the BLOCK enable, which
 * dp_tlm_set_now() latches with the index of the block's first sample.  It is
 * what dp_tlm_probe() registers on.  If never stamped it stays at 0 and
 * consumers index by record order.
 *
 * @code
 *   dp_tlm_t *tlm = dp_tlm_create (1 << 14);
 *   int id = dp_tlm_probe (tlm, "agc.gain_db", 1);
 *   ...
 *   DP_TLM (tlm, id, gain_db);            // in the hot loop, per event
 *   ...
 *   dp_tlm_rec_t recs[512];
 *   size_t n = dp_tlm_read (tlm, 512, recs, 512);   // on the consumer side
 *   dp_tlm_destroy (tlm);
 * @endcode
 */

#ifndef DP_TELEMETRY_H
#define DP_TELEMETRY_H

#include "doppler/buffer/buffer.h"
#include "doppler/clib_common.h" /* DP_OK, DP_ERR_INVALID */
#include "doppler/jm_perf.h"      /* JM_FORCEINLINE */

#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* 16-byte ring slots: sizeof(uint64_t)*2 per "complex sample" — exactly one
 * telemetry record each, buying the VM-mirrored contiguity, acquire/release
 * correctness and the dropped counter for free. */
DP_DECLARE_BUFFER (tlmr, uint64_t)

/**
 * @brief One telemetry sample: a probe's scalar value at an input sample.
 *
 * 16 bytes, 8-aligned — one ring slot.  @c value is float: ~7 significant
 * digits is ample for diagnostics (timing error, dB gains, lock metrics).
 * The time is a whole input sample: the one being taken at the event.
 */
typedef struct
{
  uint64_t n;     /**< The event's input sample.                      */
  float    value; /**< The scalar, narrowed to float.                 */
  uint16_t probe; /**< Probe id (index into the context's table).     */
  uint16_t flags; /**< Reserved; always 0.                           */
} dp_tlm_rec_t;

/** Compile-time check that one ::dp_tlm_rec_t fills exactly one 16-byte
 *  ring slot (a C99-portable static assert: a negative array size fails
 *  the build). Never used as a type. */
typedef char dp_tlm_rec_fits_slot[sizeof (dp_tlm_rec_t)
                                          == 2 * sizeof (uint64_t)
                                      ? 1
                                      : -1];

/**
 * @brief ::dp_tlm_rec_t as a numpy-style dtype, in JSON, for a sidecar.
 *
 * A record file is just these 16 bytes repeated, so the dtype is what makes
 * it self-describing — `np.fromfile` needs nothing else and no doppler code
 * at all.  It is a macro rather than a string in each writer because there
 * are two of them (dp_tlm_capture's `<path>-meta`, and the
 * `doppler:telemetry` global dp_event_log puts in a SigMF sidecar), and two
 * spellings of one struct's layout is a drift waiting for the day a field
 * moves.
 */
#define DP_TLM_REC_DTYPE_JSON                                                 \
  "[[\"n\", \"<u8\"], [\"value\", \"<f4\"], [\"probe\", \"<u2\"], "         \
  "[\"flags\", \"<u2\"]]"

/**
 * Maximum probes per context.  Registration fails once full.
 *
 * Sized for the largest composition on one context: an AsyncDsssPool of 16
 * receivers, each with 73 probes on 13 enables, so 1,168 probes and, with the
 * pool's and the block's, 210 enables, and room beside them. The table is a flat array in the
 * context and nothing on the emit path scales with it; the lossless
 * capture's ring is sized from the probes actually registered
 * (dp_tlm_block_bound()), not from this.
 */
#define DP_TLM_MAX_PROBES 2048
/** Maximum columns of one dp_tlm_events() call. */
#define DP_TLM_MAX_COLUMNS 512
/** Maximum probe-name length including the NUL terminator. */
#define DP_TLM_NAME_MAX 32
/** Maximum enables per context, the block's included. */
#define DP_TLM_MAX_ENABLES 512

/** Where a probe's records go while its object runs beside others; internal,
 *  dp_tlm_private.h. */
typedef struct dp_tlm_lane dp_tlm_lane_t;

/**
 * @brief One enable: its latest event, and the count of its object's input.
 *
 * All but the name is producer-owned (hot path).
 */
typedef struct
{
  uint64_t n;      /**< The latest event's sample.                          */
  uint64_t number; /**< The latest event's number; the first is 0.          */
  uint64_t events; /**< Events latched since the last restart; 0 until the
                        first, and its probes then report at the block's
                        index.                                              */
  uint64_t first;  /**< Input sample the object's latest block began at.    */
  uint64_t next;   /**< The one after those the object has taken.           */
  uint64_t seen;   /**< dp_tlm_t.stamps as of that block.                   */
  char     name[DP_TLM_NAME_MAX]; /**< e.g. "rx.epoch".                     */
  const uint64_t *place; /**< dp_tlm_event_block()'s, for the next block. */
  const uint64_t *map;   /**< The block's: each input's sample, in order;
                              NULL: at first + i.                         */
  uint64_t due;  /**< dp_tlm_event_due()'s: no probe wants an event
                      before this sample.                                 */
  uint64_t step; /**< Input samples a multiple of which makes one due: 1,
                      every event; UINT64_MAX, none; 0, to be worked out. */
  int states;    /**< A probe on change reports on it: known with @c step. */
} dp_tlm_enable_t;

/** dp_tlm_probe_t.kind: a sampler's own probe, not an object's. */
#define DP_TLM_KIND_SAMPLER 1
/** dp_tlm_probe_t.kind: a state or a flag, dp_tlm_probe_state(). */
#define DP_TLM_KIND_STATE 2

/** What a probe keeps between records on a cadence, or on a change; owned by
 *  the context. */
typedef struct dp_tlm_window dp_tlm_window_t;

/**
 * @brief Per-probe registry entry: name, enable, thinning and accounting.
 *
 * @c phase is producer-owned (hot path);
 * @c emitted counts records actually written (post-decimation, post-drop),
 * so a consumer can reconcile losses against the ring's dropped counter.
 */
typedef struct
{
  char     name[DP_TLM_NAME_MAX]; /**< e.g. "agc.gain_db".              */
  uint32_t decim;                 /**< Emit every decim-th event, >= 1. */
  uint32_t phase;                 /**< Producer-owned report counter.   */
  uint32_t every;                 /**< What @c phase counts to: @c decim,
                                   *   or 1 if @c routed.               */
  uint16_t enable;                /**< Enable it reports on.            */
  uint8_t  kind;                  /**< 0: a value; or one of the two
                                   *   below.                           */
  uint8_t  routed;                /**< Not a plain probe of the block: on
                                   *   an enable of its own, or on a
                                   *   cadence.                         */
  uint64_t emitted;               /**< Records written into the ring.   */
  dp_tlm_window_t *window;        /**< Its sampler's; NULL: by
                                   *   @c decim.                        */
  uint64_t at;   /**< On next: the sample of the latest event.          */
  uint64_t want; /**< And the first sample that it wants a value at; 0: at
                  *   any.                                              */
  dp_tlm_lane_t *lane; /**< NULL: its records go into the ring.         */
} dp_tlm_probe_t;

/** Opaque lossless capture (dp_tlm_capture_core.h); see dp_tlm_set_now. */
typedef struct dp_tlm_capture dp_tlm_capture_t;

/**
 * @brief Telemetry context: probe registry + SPSC record ring.
 *
 * Public (not opaque) because the emit path is inline; treat the fields as
 * read-only outside dp_tlm_core.c and dp_tlm_emit.
 *
 * @c capture is deliberately LAST: the emit hot path touches @c ring,
 * @c probes and @c enables, and appending here leaves their cache layout
 * untouched.
 */
typedef struct dp_tlm
{
  dp_tlmr_t     *ring;    /**< Lock-free SPSC record ring.              */
  uint64_t       stamps;  /**< dp_tlm_set_now() calls so far.           */
  size_t         held;    /**< Most samples an attached object holds.   */
  uint32_t       n_probes; /**< Registered probes; ids 0..n_probes-1. */
  uint32_t       n_enables; /**< Enables; id 0 is always the block's. */
  dp_tlm_probe_t probes[DP_TLM_MAX_PROBES]; /**< Probe registry, indexed
                                                 by probe id. */
  dp_tlm_enable_t enables[DP_TLM_MAX_ENABLES]; /**< Enables, by id. */
  /** Open capture that dp_tlm_set_now() drains through; NULL when none. */
  dp_tlm_capture_t *capture;
  /**
   * Boundary drain, registered by dp_tlm_capture_open().
   *
   * A function POINTER rather than a direct call, so this translation unit
   * never references a capture symbol: the inline dp_tlm_set_now() below is
   * pulled into every TU that includes this header, and calling
   * dp_tlm_capture_block() by name would make the capture a link-time
   * dependency of everything -- an inversion, since the capture depends on
   * the ring and not the other way round. NULL when no capture is open.
   */
  int (*capture_drain) (dp_tlm_capture_t *);
} dp_tlm_t;

/**
 * @brief jm's spelling of ::dp_tlm_t.
 *
 * jm derives an object's state struct as `<component>_state_t` with no
 * override (just-makeit#797), and this type predates jm by years — it is in
 * the signature of every instrumented object's `*_set_telemetry`, so renaming
 * it is not on the table. An alias costs one line and nothing at runtime.
 *
 * Not a second type: `dp_tlm_t` remains the name to write. This exists so the
 * generated binding compiles, and it goes away when jm#797 lands `state_type`.
 */
typedef dp_tlm_t dp_tlm_state_t;

/**
 * @brief Creates a telemetry context with a ring of @p ring_records slots.
 *
 * @param ring_records Ring capacity in records: any size from 1 up, and
 *                     dp_tlm_capacity() is exactly this number (buffer.h
 *                     rounds the MAPPING behind it, not the capacity).
 * @return New context, or NULL on a size of 0 / allocation failure.
 */
dp_tlm_t *dp_tlm_create (size_t ring_records);

/**
 * @brief Destroys a context and its ring.  NULL-safe.
 *
 * Detach every object (and close any capture) first: attached objects
 * keep a borrowed pointer to @p t.
 *
 * @param t  Context from dp_tlm_create(), or NULL.
 */
void dp_tlm_destroy (dp_tlm_t *t);

/**
 * @brief Registers (or re-registers) a named probe.  Setup path, not hot.
 *
 * Idempotent by name: registering an existing name returns its id and
 * updates @p decim (re-attach after a reset keeps ids stable).  The
 * decimation phase is primed so the FIRST event after registration emits.
 *
 * The probe reports on the block enable, for a value nothing places finer
 * than its block; dp_tlm_probe_on() registers one on an event.  Such a probe
 * can report many times in one block, so it is thinned by its own reports.
 * It is the only one that is.
 *
 * A cadence the name was given (dp_tlm_set_cadence()) stays and goes before
 * @p decim, so an object that attaches its parts again in mid-run does not
 * undo what the caller asked for.
 *
 * @param t     Context.
 * @param name  Probe name, e.g. "agc.gain_db".  Must be shorter than
 *              DP_TLM_NAME_MAX.
 * @param decim Emit every decim-th event; >= 1.
 * @return Probe id (>= 0), or DP_ERR_INVALID on NULL/overlong name,
 *         decim == 0, a full table, or a name a cadence's sampler reports
 *         under (dp_tlm_set_cadence()).
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> tlm.probe("sync.e", decim=4)
 * 0
 * >>> tlm.probe("sync.e")     # same name: same id, decim retuned
 * 0
 * >>> tlm.probe_count
 * 1
 *
 * @endcode
 */
int dp_tlm_probe (dp_tlm_t *t, const char *name, uint32_t decim);

/**
 * @brief Registers an enable: an event that probes can report on.  Setup.
 *
 * The name is the object's to choose, under its prefix as its probes' are
 * ("rx.epoch", "agc.update"): the library holds no list of events.
 * Idempotent by name, because an object that rebuilds its parts attaches them
 * again in mid-run: the id and the event count stay.
 *
 * Until its first dp_tlm_latch() its probes report at the block's index, as
 * those of dp_tlm_probe() do.
 *
 * @param t      Context.
 * @param name   Enable name; shorter than ::DP_TLM_NAME_MAX.  "block" is
 *               taken: every context has that one, as id 0.
 * @return Enable id (> 0), or ::DP_ERR_INVALID on a NULL argument, an
 *         overlong name, "block", or a full table.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t *tlm = dp_tlm_create (1 << 10);
 * int       en  = dp_tlm_enable (tlm, "rx.epoch");
 * int       e   = dp_tlm_probe_on (tlm, "rx.code.e", 1, en);
 * int       f   = dp_tlm_probe_on (tlm, "rx.car.freq", 1, en);
 *
 * // A period closed on input sample 2750.
 * dp_tlm_latch (tlm, en, 2750);
 * dp_tlm_emit (tlm, e, 0.01);
 * dp_tlm_emit (tlm, f, 1e-6);
 *
 * dp_tlm_rec_t r[2];
 * assert (dp_tlm_read (tlm, 0, r, 2) == 2);
 * assert (r[0].n == 2750 && r[1].n == 2750);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
int dp_tlm_enable (dp_tlm_t *t, const char *name);

/**
 * @brief Registers a probe on an enable.  dp_tlm_probe() in all else.
 *
 * Thinned by the EVENT's number: `decim = N` keeps an event whose number
 * divides by N.  Probes thinned alike on one enable therefore keep the same
 * events, also when one of them is silent for a while.
 *
 * @param t      Context.
 * @param name   Probe name; shorter than ::DP_TLM_NAME_MAX.
 * @param decim  Keep every decim-th event; >= 1.
 * @param enable Enable from dp_tlm_enable(), or 0 for the block's.
 * @return Probe id (>= 0), or ::DP_ERR_INVALID as for dp_tlm_probe(), or on
 *         an @p enable this context never issued.
 */
int dp_tlm_probe_on (dp_tlm_t *t, const char *name, uint32_t decim,
                     int enable);

/**
 * @brief Registers a probe for a state or a flag: written when it changes.
 *
 * A lock flag reported once a code period is the same value for hours.  Such a
 * probe is on the sampler `change` from the start: its first value is
 * written, then each value that differs from the one before, on the sample of
 * the event that changed it, and by dp_tlm_flush() the value it ends with.  No
 * record therefore means "as before".
 *
 * It stays so at every rate: dp_tlm_set_cadence() for a prefix passes over it.
 * Asked for by its full name it takes another sampler, or with
 * dp_tlm_set_decim() every event; a cadence of 0 samples brings `change`
 * back.
 *
 * @param t      Context.
 * @param name   Probe name; shorter than ::DP_TLM_NAME_MAX.
 * @param enable Enable from dp_tlm_enable(), or 0 for the block's.
 * @return As dp_tlm_probe_on().
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t *tlm = dp_tlm_create (1 << 10);
 * int       id  = dp_tlm_probe_state (tlm, "rx.locked", 0);
 * const int locked[] = { 0, 0, 1, 1, 1 };
 * for (int k = 0; k < 5; k++)
 *   {
 *     dp_tlm_set_now (tlm, 100u * (uint64_t) k);
 *     dp_tlm_emit (tlm, id, locked[k]);
 *   }
 * dp_tlm_flush (tlm);
 *
 * dp_tlm_rec_t r[5];
 * assert (dp_tlm_read (tlm, 0, r, 5) == 3);
 * assert (r[0].n == 0 && r[0].value == 0.0f);   // the first
 * assert (r[1].n == 200 && r[1].value == 1.0f); // the change
 * assert (r[2].n == 400 && r[2].value == 1.0f); // where it ended
 * dp_tlm_destroy (tlm);
 * @endcode
 */
int dp_tlm_probe_state (dp_tlm_t *t, const char *name, int enable);

/**
 * @brief Builds a probe name `"<prefix>.<suffix>"` into a fixed buffer, or
 *        refuses if it would not fit.
 *
 * Every instrumented object names its probes the same way: the caller's
 * prefix, a dot, and a short per-probe suffix (`"agc" + "." + "gain_db"`).
 * The buffer those names live in is only ::DP_TLM_NAME_MAX bytes, and a
 * prefix chosen by a caller can be arbitrarily long. A bare `snprintf` into
 * that buffer truncates silently: the probe is then registered under a
 * name that is a prefix of the one asked for, and two probes whose names
 * differed only past the cut collapse onto one registry entry while the
 * attach still reports success. This helper is the one place that join
 * happens, and it turns that truncation into a refusal the caller can see.
 *
 * Callers should build every name an attach needs with this helper
 * *before* the first dp_tlm_probe() call, so a refusal leaves the registry
 * exactly as it was.
 *
 * @param name   Output buffer of ::DP_TLM_NAME_MAX bytes.  Holds the joined
 *               name, NUL-terminated, on success.  On refusal its contents
 *               are unspecified and must not be registered.
 * @param prefix Caller's prefix (the object's name for its probes).
 * @param suffix Per-probe suffix; may itself contain dots, e.g. `"car.lock"`.
 * @return ::DP_OK when the joined name fits with its NUL, or ::DP_ERR_INVALID
 *         on a NULL argument or when the result would be truncated.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t *tlm = dp_tlm_create (1 << 10);
 * assert (tlm != NULL);
 *
 * char name[DP_TLM_NAME_MAX];
 * assert (dp_tlm_name_join (name, "agc", "gain_db") == DP_OK);
 * assert (strcmp (name, "agc.gain_db") == 0);
 * assert (dp_tlm_probe (tlm, name, 1) >= 0);   // registers "agc.gain_db"
 *
 * // A 31-character prefix leaves no room for ".gain_db": refused, and
 * // `too_long` is not to be registered.
 * char too_long[DP_TLM_NAME_MAX];
 * assert (dp_tlm_name_join (too_long, "abcdefghijklmnopqrstuvwxyz12345",
 *                           "gain_db") == DP_ERR_INVALID);
 *
 * dp_tlm_destroy (tlm);
 * @endcode
 */
int dp_tlm_name_join (char name[DP_TLM_NAME_MAX], const char *prefix,
                      const char *suffix);

/**
 * @brief Looks up a probe id by name; ::DP_ERR_INVALID if unknown.
 *
 * @param t    Context.
 * @param name Probe name as passed to dp_tlm_probe().
 * @return Probe id (>= 0), or ::DP_ERR_INVALID if no such probe.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> _ = tlm.probe("agc.gain_db")
 * >>> tlm.probe_id("agc.gain_db")
 * 0
 * >>> tlm.probe_id("never.registered")
 * Traceback (most recent call last):
 * KeyError: 'no probe by that name (rc=-4)'
 *
 * @endcode
 */
int dp_tlm_probe_id (const dp_tlm_t *t, const char *name);

/**
 * @brief Validating dp_tlm_emit(): refuses an id the registry never issued.
 *
 * The out-of-line twin of the inline hot-path emit, for callers whose id did
 * not come from dp_tlm_probe() on this context — in practice, a language
 * binding, where the id is whatever the caller passed.  dp_tlm_emit() checks
 * only the ARRAY bound (see its docs: checking @c n_probes there costs ~16% of
 * the decimated path), so an in-range but unregistered id reaches it and emits
 * a record against a probe nobody registered.  Here that is an error.
 *
 * C hot loops keep calling dp_tlm_emit() directly and pay nothing for this.
 *
 * @param t  Context.  NULL is rejected.
 * @param id Probe id from dp_tlm_probe() on THIS context.
 * @param v  The scalar, narrowed to float by the ring record.
 * @return ::DP_OK, or ::DP_ERR_INVALID on a NULL context or an id outside
 *         the registry.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("rx.snr_db")
 * >>> tlm.emit(pid, 12.5)
 * >>> float(tlm.read()[0]["value"])
 * 12.5
 *
 * An id the registry never issued is refused, not written:
 *
 * >>> tlm.emit(pid + 1, 1.0)
 * Traceback (most recent call last):
 * ValueError: emit failed (rc=-4)
 *
 * @endcode
 */
int dp_tlm_emit_checked (dp_tlm_t *t, int32_t id, double v);

/**
 * @brief Retunes an EXISTING probe's decimation, by name.
 *
 * Distinct from dp_tlm_probe(), which registers on a miss: this refuses an
 * unknown name rather than quietly creating a probe nothing emits to, which
 * is what a typo in a retune call deserves.  A cadence on the probe
 * (dp_tlm_set_cadence()) ends: a probe is thinned one way or the other.
 *
 * @param t     Context.
 * @param name  Name of an ALREADY registered probe.
 * @param decim Emit every decim-th event; >= 1.
 * @return ::DP_OK, or ::DP_ERR_INVALID on NULL, an unknown name or a
 *         sampler's own, or @p decim == 0.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> _ = tlm.probe("sync.e", decim=1)
 * >>> tlm.set_decim("sync.e", 8)      # retune the existing probe
 * >>> tlm.set_decim("typo.e", 8)      # refused, not silently created
 * Traceback (most recent call last):
 * ValueError: set_decim failed (rc=-4)
 *
 * @endcode
 */
int dp_tlm_set_decim (dp_tlm_t *t, const char *name, uint32_t decim);

/** Samplers of a cadence, one bit each; see dp_tlm_set_cadence(). */
enum
{
  DP_TLM_LAST   = 1,  /**< The latest value: the probe is a register.  */
  DP_TLM_MIN    = 2,  /**< The least value of the window.              */
  DP_TLM_MAX    = 4,  /**< The greatest value of the window.           */
  DP_TLM_MEAN   = 8,  /**< The mean of the window's events.            */
  DP_TLM_NEXT   = 16, /**< The first value at or after the multiple.   */
  DP_TLM_CHANGE = 32 /**< Each value that differs from the one before, bit
                         for bit. */
};

/**
 * @brief Puts probes on a cadence in input samples, by name or prefix.
 *
 * On a cadence of @c N every record has a multiple of @c N as its @c n, on
 * the caller's own index, whatever event the probe is on.  So probes of
 * different events, one a code period and one a symbol, share their rows.
 *
 * What is recorded is the sampler's choice, over the window of the events
 * after the multiple before, up to and on this one:
 *
 *   - **last** (the default): the latest value, as if a register were read
 *     right after sample @c n.  No record at a multiple means that there was
 *     no event since, and the register still holds the value before.
 *   - **min**, **max**, **mean**: over the values of the window's events.  A
 *     window without an event has no record.  The mean is over events, not
 *     over samples; it says nothing of a state, or of a phase that wraps.  A
 *     NaN makes the mean NaN; min and max pass over it.
 *
 * Two more stand alone, and are not combined with any other:
 *
 *   - **next**: the first value at or after the multiple, recorded at the
 *     multiple.  This is the cheap one: an object knows before an event that
 *     nobody wants it (dp_tlm_event_due()) and works nothing out, where the
 *     others need every event.  Rows are shared as with last.  Of several
 *     multiples with no event between them, the latest has the record.
 *   - **change**: each value that differs from the one before, on its own
 *     event's sample; @p samples is then not used, and need only be >= 1.  The
 *     first value is written, and dp_tlm_flush() writes the last.  A state or a
 *     flag is on it from the start (dp_tlm_probe_state()), and a cadence set
 *     by prefix leaves it there.  An object looks at its states for next to
 *     nothing; any other probe on change needs every event, as last does.  A
 *     change that finds the ring full is counted as dropped, and the probe
 *     writes what it is at the next event that finds room, or at a flush.
 *
 * A row is exact for a probe on an event its object places
 * (dp_tlm_probe_on()).  A probe on the block (dp_tlm_probe()) reports all it
 * has at the block's first sample, so its row holds the last value of a whole
 * block, up to a block later than @c n, and there are no more rows than
 * blocks.  Shorter blocks give finer rows.
 *
 * last keeps the probe's name.  Each other sampler asked for gets a probe of
 * its own, on the same enable: "rx.code.e.min", ".max", ".mean".  If last is
 * not asked for, the probe itself writes nothing until its cadence ends.
 *
 * A window is written at the first event past it, one record for each
 * sampler however many multiples went by, and by dp_tlm_flush().  An event
 * without a place is left out and moves nothing.  An index that goes back, as
 * when a recording is played again, drops the window that was open.
 *
 * Call it after the attach that registers the probes, from the thread that
 * steps them: any object's probes take one, and the object does not know.  It
 * lasts until dp_tlm_set_decim() or a @p samples of 0, which puts a state back
 * on change, also if the object is attached again.  Setting one again replaces
 * it and drops an open window.
 *
 * @param t       Context.
 * @param name    A probe ("rx.code.e"), or a prefix ("rx.code", "rx") for
 *                every probe registered under it so far.
 * @param samples Input samples, >= 1; or 0 to go back to the decimation.
 * @param sampler One or more of "last", "min", "max" and "mean", with commas
 *                between: "min,max"; or "next"; or "change".  NULL is "last".
 * @return ::DP_OK, or ::DP_ERR_INVALID with nothing changed on NULL, a
 *         @p name no probe has or a sampler's own, an unknown @p sampler, or
 *         a sampler's name that does not fit or that an object's probe has.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("agc.gain_db")
 * >>> tlm.set_cadence("agc", 1000)
 * >>> for n in range(0, 3000, 300):
 * ...     tlm.set_now(n)
 * ...     tlm.emit(pid, float(n))
 * >>> [(int(r["n"]), float(r["value"])) for r in tlm.read()]
 * [(0, 0.0), (1000, 900.0), (2000, 1800.0)]
 * >>> tlm.set_cadence("agc.gain_db", 1000, "min,max")
 * >>> list(tlm.probe_names)
 * ['agc.gain_db', 'agc.gain_db.min', 'agc.gain_db.max']
 * >>> tlm.set_cadence("agc.gain_db", 1000, "next")
 * >>> for n in range(3000, 6000, 300):
 * ...     tlm.set_now(n)
 * ...     tlm.emit(pid, float(n))
 * >>> [(int(r["n"]), float(r["value"])) for r in tlm.read()]
 * [(3000, 3000.0), (4000, 4200.0), (5000, 5100.0)]
 * >>> tlm.set_cadence("typo", 1000)
 * Traceback (most recent call last):
 * ValueError: set_cadence failed (rc=-4)
 *
 * @endcode
 */
int dp_tlm_set_cadence (dp_tlm_t *t, const char *name, uint64_t samples,
                        const char *sampler);

/**
 * @brief The cadence whose records a probe carries, and which sampler.
 *
 * @param t       Context; NULL returns 0.
 * @param id      Probe id.
 * @param sampler Receives one of ::DP_TLM_LAST, ::DP_TLM_NEXT, ::DP_TLM_MIN,
 *                ::DP_TLM_MAX and ::DP_TLM_MEAN, or ::DP_TLM_CHANGE, or 0;
 *                NULL to ignore.
 * @return Input samples; 0 for a probe that is not on a cadence, as one on
 *         change is not, or that is on one without last and so writes nothing
 *         itself.
 */
uint64_t dp_tlm_cadence (const dp_tlm_t *t, int id, uint32_t *sampler);

/**
 * @brief Whether @p name is @p prefix, or stands under it.
 *
 * "rx.code.e" is under "rx" and "rx.code", and not under "rx.co".
 *
 * @param name    A probe's name.
 * @param prefix  A name or prefix.
 * @return Non-zero if so.
 */
int dp_tlm_name_under (const char *name, const char *prefix);

/**
 * @brief Writes the windows that are complete but still open, and the value
 *        each state ends with.
 *
 * A probe on a cadence writes a window at the first event past it, so the
 * last one of a run is still open when the run ends.  This writes each whose
 * multiple the input has reached: a sample dp_tlm_set_now() has named, or one
 * taken since by the object that places the probe's event, or for a probe that
 * none does, by any.  A multiple still ahead stays open.
 *
 * A probe on change gets its present value once more, at the last sample any
 * object is known to have taken, so that the records say how long it lasted.
 * Nothing is written if its last record is there already.
 *
 * Closing a capture does it for you.  Call it yourself, between blocks and
 * from the thread that steps, before the last read of a bare ring.
 *
 * @param t  Context; NULL is a no-op.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("agc.gain_db")
 * >>> tlm.set_cadence("agc", 1000)
 * >>> tlm.set_now(700)
 * >>> tlm.emit(pid, 1.5)
 * >>> tlm.set_now(1100)
 * >>> len(tlm.read())                # no event past 1000 yet
 * 0
 * >>> tlm.flush()
 * >>> tlm.read()["n"].tolist()
 * [1000]
 *
 * @endcode
 */
void dp_tlm_flush (dp_tlm_t *t);

/**
 * @brief Probe name for @p id, or NULL if out of range.
 * @param t   Context; NULL returns NULL.
 * @param id  Probe id, 0 .. dp_tlm_probe_count() - 1.
 * @return The registered name, owned by the context and valid while it
 *         lives; NULL for a NULL context or an unregistered id.
 */
const char *dp_tlm_probe_name (const dp_tlm_t *t, int id);

/**
 * @brief Number of registered probes.
 * @param t  Context; NULL returns 0.
 * @return Probes registered so far (at most DP_TLM_MAX_PROBES).
 */
size_t dp_tlm_probe_count (const dp_tlm_t *t);

/**
 * @brief Ring capacity in records.
 * @param t  Context; NULL returns 0.
 * @return Exactly the size the ring was created (or last resized) with;
 *         the page rounding applies to the mapping, not this number.
 */
size_t dp_tlm_capacity (const dp_tlm_t *t);

/**
 * @brief Probe id at registry slot @p i.  Always @p i — ids ARE slots.
 *
 * Exists so a `{name: id}` mapping can be built from the plain-C triple
 * (dp_tlm_probe_count, dp_tlm_probe_name, this) without the caller needing
 * to know that the identity holds.
 *
 * @param t  Context.
 * @param i  Registry slot, 0 .. dp_tlm_probe_count() - 1.
 * @return @p i, or ::DP_ERR_INVALID for a NULL context or an unused slot.
 */
int dp_tlm_probe_id_at (const dp_tlm_t *t, size_t i);

/**
 * @brief Whether a probe is a cadence's sampler's own.  Internal.
 * @param t   Context.
 * @param id  A registered probe.
 * @return 1 while a cadence reports under the probe's name, else 0.
 */
int dp_tlm_is_sampler_ (const dp_tlm_t *t, int id);

/**
 * @brief Whether every probe and enable registered on @p want would also
 *        register on @p t: the names @p t lacks fit in its free slots.
 *
 * The capacity half of a composite's dry run. A composite attaches its
 * children to a scratch context first, so a prefix too long for some
 * child's name is refused before anything registers on the caller's; the
 * scratch starts empty, though, so it cannot see a caller's table that is
 * nearly full. Asked of the scratch before the real attach, this refuses
 * that case too, and a refused attach then leaves no names behind (#1897).
 * Names @p t already holds take no slot (dp_tlm_probe() is idempotent by
 * name), so a re-attach under the same prefix always fits.
 *
 * @code
 *   dp_tlm_t *have = dp_tlm_create (1);
 *   dp_tlm_t *want = dp_tlm_create (1);
 *   dp_tlm_probe (have, "a", 1);
 *   dp_tlm_probe (want, "a", 1);
 *   dp_tlm_probe (want, "b", 1);
 *   int ok = dp_tlm_has_room_for (have, want);   // 1: one new name, room
 *   dp_tlm_destroy (want);
 *   dp_tlm_destroy (have);
 *   return !ok;
 * @endcode
 */
static inline int
dp_tlm_has_room_for (const dp_tlm_t *t, const dp_tlm_t *want)
{
  size_t       missing = 0;
  const size_t n       = dp_tlm_probe_count (want);
  for (size_t i = 0; i < n; i++)
    {
      const int id = dp_tlm_probe_id (t, dp_tlm_probe_name (want, (int)i));
      if (id < 0)
        missing++;
      else if (dp_tlm_is_sampler_ (t, id))
        return 0; /* the name is a cadence's sampler's: refused there too */
    }
  if (dp_tlm_probe_count (t) + missing > DP_TLM_MAX_PROBES)
    return 0;
  missing = 0;
  for (uint32_t i = 0; i < want->n_enables; i++)
    {
      uint32_t j = 0;
      while (j < t->n_enables
             && strcmp (t->enables[j].name, want->enables[i].name) != 0)
        j++;
      missing += j == t->n_enables;
    }
  return t->n_enables + missing <= DP_TLM_MAX_ENABLES;
}

/**
 * @brief Records this context can emit while processing @p block_samples
 *        inputs — the number that makes drops preventable.
 *
 * `probe_count * (block_samples + held)`, and that is a genuine upper bound
 * rather than an estimate: **no probe can emit more than once per input
 * sample it processes**, and an object can process in one block what it held
 * from earlier ones, as many as dp_tlm_hold() was told.
 * Verified across every object with a `*_set_telemetry` — the interpolating
 * ones are not counterexamples, because a cascade that produces several
 * outputs from one input collapses them into a single `emitted |=` strobe
 * (ratesync_core.h, mpsk_receiver_core.h), so one input yields at most one
 * flush.  Each probe belongs to exactly one object, so summing over objects
 * is just the context-wide probe count.
 *
 * Size a ring to this and drain it to empty every block and the ring cannot
 * overflow — no scheduling assumption, no safety factor.  Registering more
 * probes raises the bound, which is why a capture re-checks it at each
 * boundary.
 *
 * @param t              Context.
 * @param block_samples  Input samples processed between two drains.
 * @return The bound, or 0 for a NULL context / zero block / no probes.
 *         Saturates at SIZE_MAX rather than wrapping.
 */
size_t dp_tlm_block_bound (const dp_tlm_t *t, size_t block_samples);

/**
 * @brief An object states the most input samples it holds, as it attaches.
 *
 * A receiver works in whole code periods, so a block of one sample can
 * complete a period held from earlier blocks, and one that runs samples again
 * reports them again.  dp_tlm_block_bound() counts these with the block, so a
 * capture's ring has room for what they report.
 *
 * The largest value stated holds, and a smaller one changes nothing: the
 * bound is already counted over every probe of the context.
 *
 * @param t       Context; NULL is a no-op.
 * @param samples Most samples processed in a block beyond the block's own.
 */
void dp_tlm_hold (dp_tlm_t *t, size_t samples);

/**
 * @brief Records currently readable, without consuming them.
 *
 * The consumer-side head/tail snapshot.  Safe to call from the consumer
 * thread while the producer runs: the true count can only GROW after the
 * snapshot, so the value is a lower bound and never over-reports.
 *
 * @param t  Context; NULL returns 0.
 * @return Records waiting to be read.
 */
size_t dp_tlm_avail (const dp_tlm_t *t);

/**
 * @brief Replaces the ring with one holding at least @p records.
 *
 * The new ring holds exactly @p records.  A no-op returning ::DP_OK when the
 * ring is already big enough, so it is cheap to call speculatively at every
 * boundary.
 *
 * @warning **Destroys whatever the ring holds** and is unsynchronised with
 * the producer.  Legal only where the producer is quiescent AND the ring has
 * been drained — i.e. a block boundary.  dp_tlm_capture_block() is the only
 * caller that needs it; call it yourself only if you own the same guarantee.
 *
 * The overrun counter is carried into the new ring, so dp_tlm_dropped()
 * stays monotonic for the life of the context across a resize.
 *
 * @param t        Context.
 * @param records  Minimum capacity wanted, in records.
 * @return ::DP_OK, or ::DP_ERR_INVALID on NULL / allocation failure (in
 *         which case the existing ring is left intact).
 */
int dp_tlm_resize (dp_tlm_t *t, size_t records);

/**
 * @brief Context-wide counters, snapshotted together.
 *
 * A by-value record rather than a dict so the whole thing crosses a language
 * boundary as one value.  Per-probe detail is not in here on purpose: it is
 * dp_tlm_probe_name() + dp_tlm_emitted(), which stay the SSOT for it.
 */
typedef struct
{
  uint64_t dropped;  /**< Records lost to ring overrun (monotonic).      */
  uint64_t emitted;  /**< Records written, summed over every probe.      */
  size_t   capacity; /**< Ring capacity in records.                      */
  size_t   probes;   /**< Registered probes.                             */
} dp_tlm_stats_t;

/**
 * @brief Snapshots the context's counters.  Zeroed for a NULL context.
 *
 * @param t Context, or NULL for an all-zero record.
 * @return The four counters as one ::dp_tlm_stats_t value.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("agc.gain_db")
 * >>> tlm.emit(pid, -3.5)
 * >>> tlm.stats()
 * doppler.telemetry.TelemetryStats(dropped=0, emitted=1, capacity=4096, probes=1)
 * >>> tlm.stats().emitted
 * 1
 *
 * @endcode
 */
dp_tlm_stats_t dp_tlm_stats (const dp_tlm_t *t);

/**
 * @brief Upper bound on what dp_tlm_read() can return right now.
 *
 * Simply the available count: a caller sizing a destination cannot know the
 * request will be smaller, and jm's generated binding allocates this much,
 * reads, then resizes to what actually came back.
 *
 * @param t  Context; NULL returns 0.
 * @return dp_tlm_avail(): records readable now.
 */
size_t dp_tlm_read_max_out (dp_tlm_t *t);

/**
 * @brief Drains records into @p out.  Non-blocking.
 *
 * Consumer side of the SPSC ring: safe to call from a different thread than
 * the producer.  Returns immediately with whatever is available (possibly 0)
 * — never spins.
 *
 * @param t        Context.
 * @param n        Records wanted; 0 means "everything available".
 * @param out      Destination.
 * @param max_out  Capacity of @p out, in records.
 *
 * @c n and @c max_out are separate because the binding allocates @p out from
 * dp_tlm_read_max_out() and then resizes to what came back — so the request
 * and the buffer are genuinely two numbers, and the read is clamped to the
 * smaller.
 *
 * @return Number of records copied out.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> eid = tlm.probe("sync.e")
 * >>> for i in range(5):
 * ...     tlm.emit(eid, i / 10)
 * >>> recs = tlm.read(2)          # take two
 * >>> recs.shape, recs.dtype.names
 * ((2,), ('n', 'value', 'probe', 'flags'))
 * >>> tlm.read().shape            # 0 means "everything left"
 * (3,)
 * >>> tlm.read().shape            # drained
 * (0,)
 *
 * @endcode
 */
size_t dp_tlm_read (dp_tlm_t *t, size_t n, dp_tlm_rec_t *out,
                    size_t max_out);

/**
 * @brief Counts each probe's records in @p recs, in ONE pass.
 *
 * Sizing half of the demux.  Probe ids are registry slots
 * (dp_tlm_probe_id_at()), so @p counts is indexed directly by id and needs
 * no map: `counts[id]` is that probe's record count.  Ids at or beyond
 * @p ncounts are skipped rather than treated as an error — a caller sizing
 * from dp_tlm_probe_count() is asking about the probes it knows, and a blob
 * from another context may legitimately carry more.
 *
 * Takes a plain array, not a context, so it serves dp_tlm_read()'s output,
 * dp_tlm_capture_records(), and a `.tlm16` file read straight off disk.
 *
 * @param recs    Records to scan; may be NULL when @p n is 0.
 * @param n       Records in @p recs.
 * @param counts  Destination, zeroed by this call, indexed by probe id.
 * @param ncounts Entries in @p counts.
 *
 * @code
 * dp_tlm_rec_t recs[3] = { { 0, 1.0f, 0, 0 },
 *                          { 1, 2.0f, 1, 0 },
 *                          { 2, 3.0f, 0, 0 } };
 * size_t counts[2];
 * dp_tlm_demux_counts (recs, 3, counts, 2);
 * // counts[0] == 2, counts[1] == 1
 * @endcode
 */
void dp_tlm_demux_counts (const dp_tlm_rec_t *recs, size_t n, size_t *counts,
                          size_t ncounts);

/**
 * @brief Splits @p recs into per-probe value (and sample-index) buffers.
 *
 * Fill half of the demux, also ONE pass: every record is placed on the visit
 * that reads it, so the whole split is O(n) rather than O(n * probes) — the
 * reason this is not just a filter called once per probe.
 *
 * @p values and @p index are arrays of @p nbuf destination pointers indexed
 * by probe id, exactly as dp_tlm_demux_counts() indexes @p counts, so the
 * counting pass sizes the buffers this pass fills.  A NULL entry in either
 * table skips that probe's component; @p index may itself be NULL when only
 * the values are wanted.  Writes stop at each probe's capacity, so a buffer
 * sized from a stale count truncates rather than overruns.
 *
 * @param recs   Records to split; borrowed, only read.
 * @param n      Records in @p recs.
 * @param values Per-probe `float` destinations, indexed by id; may be NULL.
 * @param index  Per-probe `uint64_t` sample-index destinations; may be NULL.
 * @param caps   Per-probe capacities in records, indexed by id.
 * @param nbuf   Entries in @p values, @p index and @p caps.
 *
 * @code
 * float v0[2], v1[1];
 * uint64_t n0[2], n1[1];
 * float *values[2]    = { v0, v1 };
 * uint64_t *index[2]  = { n0, n1 };
 * size_t caps[2]      = { 2, 1 };
 * dp_tlm_demux (recs, 3, values, index, caps, 2);
 * // v0 == { 1.0f, 3.0f }, n0 == { 0, 2 }, v1 == { 2.0f }, n1 == { 1 }
 * @endcode
 */
void dp_tlm_demux (const dp_tlm_rec_t *recs, size_t n, float *const *values,
                   uint64_t *const *index, const size_t *caps, size_t nbuf);

/** No timestamp: what dp_tlm_stamps() takes and gives; numpy's NaT. */
#define DP_TLM_NO_STAMP INT64_MIN

/**
 * @brief Each record's timestamp, on the clock that stamped the blocks.
 *
 * An event converts through the block that holds it, so a sample clock off
 * its nominal rate is off by that much of one block and not of the run.  It is
 * done in whole nanoseconds: a double holding a Unix time is good to 256 ns.
 *
 * @param recs     Records.
 * @param n        Records in @p recs.
 * @param index    Each block's first input sample, as given to
 *                 dp_tlm_set_now().  Every block needs its row, or its events
 *                 convert from the one before.  They rise: where an index
 *                 goes back, two blocks can hold one sample.
 * @param ns       When that sample was taken, or ::DP_TLM_NO_STAMP.
 * @param n_blocks Rows in @p index and @p ns, >= 1.
 * @param fs       Nominal sample rate, used only inside a block; > 0.
 * @param out      Receives @p n timestamps: ::DP_TLM_NO_STAMP for an event
 *                 that lies before the first row, or is in a block without a
 *                 time.
 * @return ::DP_OK, or ::DP_ERR_INVALID on a NULL, no rows, rows that do not
 *         rise, or a bad @p fs.
 *
 * @code
 * dp_tlm_rec_t recs[2] = { { 10, 0.0f, 0, 0 }, { 1010, 0.0f, 0, 0 } };
 * uint64_t index[2] = { 0, 1000 };
 * int64_t ns[2] = { 5000, 1005007 }, out[2];
 * dp_tlm_stamps (recs, 2, index, ns, 2, 1e6, out);
 * // out == { 15000, 1015007 }
 * @endcode
 */
int dp_tlm_stamps (const dp_tlm_rec_t *recs, size_t n, const uint64_t *index,
                   const int64_t *ns, size_t n_blocks, double fs,
                   int64_t *out);

/**
 * @brief Total records dropped on ring overrun.
 *
 * Monotonic for the life of the context: dp_tlm_resize() carries the count
 * into the ring it swaps in. A change that finds no room is one drop, though
 * it is tried again at each event until there is some.
 *
 * @param t  Context; NULL returns 0.
 * @return Records refused by a full ring since the context was created.
 */
uint64_t dp_tlm_dropped (const dp_tlm_t *t);

/**
 * @brief Records written for probe @p id (post-decimation, post-drop).
 *
 * Reconcile against dp_tlm_dropped() to account for losses: what a probe
 * emitted is what reached the ring, not what the call sites offered it.
 *
 * @param t  Context.
 * @param id Probe id from dp_tlm_probe().
 * @return Records written for that probe, 0 for an unknown id.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> eid = tlm.probe("sync.e", decim=2)
 * >>> for i in range(4):
 * ...     tlm.emit(eid, i / 10)
 * >>> tlm.emitted(eid)            # decim=2: half the events
 * 2
 * >>> tlm.dropped
 * 0
 *
 * @endcode
 */
uint64_t dp_tlm_emitted (const dp_tlm_t *t, int id);

/**
 * @brief Gives the input index of the next block's first sample, and — when a
 *        capture is open — closes out the block just finished.
 *
 * It latches the block enable, so probes registered with dp_tlm_probe()
 * report at it, and it is what an object's dp_tlm_event_take() numbers the
 * block's samples from.
 *
 * Call once per block from whoever owns the pipeline's sample clock
 * (`dp_tlm_set_now (tlm, clk->n)`).  NULL-safe so pipeline glue can call it
 * unconditionally.
 *
 * Callers already place this at the top of the block loop, *before* stepping,
 * which makes it exactly the boundary a lossless capture needs: delegating
 * here drains the PREVIOUS block, leaving the ring empty as the next one
 * starts.  That is the invariant dp_tlm_block_bound() is sized against, so an
 * existing `set_now / steps / read` loop becomes lossless by opening a
 * capture and changing nothing else.
 *
 * With no capture open it is two stores.
 * The delegation is a cold branch on a per-block call, never a per-sample
 * one, so it is nowhere near the hot loops dp_tlm_emit() cares about.
 *
 * @param t Context; NULL is a no-op.
 * @param n Input index of the block's first sample.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("agc.gain_db")
 * >>> tlm.set_now(1000)           # top of the block, before stepping
 * >>> tlm.emit(pid, -3.5)
 * >>> rec = tlm.read()[0]
 * >>> int(rec["n"]), float(rec["value"])
 * (1000, -3.5)
 *
 * @endcode
 */
static inline void
dp_tlm_set_now (dp_tlm_t *t, uint64_t n)
{
  if (!t)
    return;
  if (t->capture_drain)
    t->capture_drain (t->capture);
  t->enables[0].n = n;
  t->stamps++;
}

/**
 * @brief An enable fired: counts the event and notes its input sample.
 *
 * Call it where the event happens and before the emits that report it.  An
 * enable holds ONE event, so of several found in one block each one's probes
 * have to emit before the next is latched.
 *
 * Detached (@p t NULL) this is one branch, as dp_tlm_emit() is.
 *
 * @param t      Context; NULL is a no-op.
 * @param enable Enable from dp_tlm_enable() on THIS context.  Out of range,
 *               and the block's, are no-ops.
 * @param n      The input sample being taken when the event was observed.
 */
JM_FORCEINLINE void
dp_tlm_latch (dp_tlm_t *t, int32_t enable, uint64_t n)
{
  if (!t || enable <= 0 || enable >= DP_TLM_MAX_ENABLES)
    return;
  dp_tlm_enable_t *e = &t->enables[enable];
  e->number          = e->events++;
  e->n               = n;
}

/**
 * @brief One report of a probe on a cadence; internal to dp_tlm_emit().
 *
 * A call, so that a probe without a cadence, inlined at every probe site,
 * stays small.
 *
 * @param t Context.
 * @param p The probe.
 * @param n Input sample of its event.
 * @param v Its value.
 */
void dp_tlm_sample_ (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v);

/**
 * @brief One record of probe @p id where its records go; internal to
 *        dp_tlm_emit(), for a probe with a lane.
 *
 * @param t  Context.
 * @param id Probe id.
 * @param n  Input sample of its event.
 * @param v  Its value.
 * @return Non-zero if there was room.
 */
int dp_tlm_put_ (dp_tlm_t *t, int32_t id, uint64_t n, float v);

/**
 * @brief One report of probe @p id: the record it makes, if any; internal to
 *        dp_tlm_emit().
 *
 * @param t  Context, not NULL.
 * @param id Probe id.
 * @param v  Its value.
 * @param r  Receives the record.
 * @return Non-zero if @p r is to be written; 0 where the probe passes over
 *         this event, or keeps it in its cadence.
 */
JM_FORCEINLINE int
dp_tlm_due_ (dp_tlm_t *t, int32_t id, float v, dp_tlm_rec_t *r)
{
  if ((uint32_t) id >= DP_TLM_MAX_PROBES)
    return 0;
  dp_tlm_probe_t *p = &t->probes[id];
  if (++p->phase < p->every)
    return 0;
  p->phase   = 0;
  uint64_t n = t->enables[0].n;
  if (JM_UNLIKELY (p->routed))
    {
      const dp_tlm_enable_t *e = &t->enables[p->enable];
      if (e->events)
        n = e->n;
      if (p->window)
        {
          /* Most reports of a probe on next end here. */
          if (n < p->want && n >= p->at)
            p->at = n;
          else
            dp_tlm_sample_ (t, p, n, v);
          return 0;
        }
      if (p->decim > 1 && e->number % p->decim != 0)
        return 0;
    }
  if (JM_UNLIKELY (p->lane != NULL))
    {
      (void) dp_tlm_put_ (t, id, n, v);
      return 0;
    }
  *r = (dp_tlm_rec_t){ n, v, (uint16_t) id, 0 };
  return 1;
}

/**
 * @brief Records one scalar for probe @p id.  The hot-path primitive.
 *
 * Detached (@p t NULL) this is one branch — the entire disabled cost.
 * Attached: write one 16-byte record (value narrowed to float) at the place
 * its enable was last latched, if that event is one the probe keeps.  Never
 * blocks, never allocates; on ring overrun the record is dropped and counted.
 *
 * @p id must come from a successful dp_tlm_probe() on this context —
 * an object's set_telemetry fails the whole attach otherwise.
 *
 * The bound checked here is the ARRAY's, not the registry's.  @c probes is a
 * fixed DP_TLM_MAX_PROBES array, so the unguarded indexing this used to do
 * turned any out-of-range id into an out-of-bounds write — reachable from a
 * language binding, where the id is whatever the caller passed, and
 * `Telemetry.emit(1000000, 1.0)` segfaulted the interpreter.  Comparing
 * against the compile-time constant (unsigned, so a negative id fails it too)
 * needs no memory and measures free.  Comparing against @c n_probes instead
 * would also reject an in-range-but-unregistered id, but it loads a field on
 * the early-return path and cost ~16% of the decimated case
 * (bench_telemetry_core, ABBA-interleaved) — so *that* check belongs at the
 * binding boundary, where the id is untrusted, not in the hot loop, where the
 * caller holds an id dp_tlm_probe() gave it.
 *
 * @param t  Context; NULL is a no-op (the detached case).
 * @param id Probe id from dp_tlm_probe() on THIS context.
 * @param v  The scalar, narrowed to float by the ring record.
 *
 * The Python face binds dp_tlm_emit_checked() instead, which additionally
 * refuses an id the registry never issued — see its docs for why the hot
 * path does not.
 *
 * @code
 * >>> from doppler.telemetry import Telemetry
 * >>> tlm = Telemetry(1 << 12)
 * >>> pid = tlm.probe("rx.snr_db")
 * >>> tlm.emit(pid, 12.5)
 * >>> float(tlm.read()[0]["value"])
 * 12.5
 *
 * An id the registry never issued is refused, not written:
 *
 * >>> tlm.emit(pid + 1, 1.0)
 * Traceback (most recent call last):
 * ValueError: emit failed (rc=-4)
 *
 * @endcode
 */
JM_FORCEINLINE void
dp_tlm_emit (dp_tlm_t *t, int32_t id, double v)
{
  dp_tlm_rec_t r;
  if (t && dp_tlm_due_ (t, id, (float) v, &r)
      && dp_tlmr_write (t->ring, (const uint64_t *) &r, 1))
    t->probes[id].emitted++;
}

/**
 * @def DP_TLM(ctx, id, v)
 * @brief Probe-site wrapper around dp_tlm_emit().
 *
 * Instrumented hot loops use these two forms, so that a consumer building
 * with `-DDP_TLM_DISABLE` compiles every probe site out entirely: none of
 * the arguments is evaluated and nothing of this library is called.
 */
/**
 * @def DP_TLM_LATCH(ctx, enable, n)
 * @brief Probe-site wrapper around dp_tlm_latch(); see DP_TLM().
 */
#ifndef DP_TLM_DISABLE
#define DP_TLM(ctx, id, v) dp_tlm_emit ((ctx), (id), (v))
#define DP_TLM_LATCH(ctx, enable, n) dp_tlm_latch ((ctx), (enable), (n))
#else
#define DP_TLM(ctx, id, v) ((void) 0)
#define DP_TLM_LATCH(ctx, enable, n) ((void) 0)
#endif

/** For dp_tlm_event_attach(): the object is the caller's, not a part. */
#define DP_TLM_OWN (-1)

/**
 * @brief One of an object's events: the enable its probes are on.
 *
 * A member of the object's attachment, so it is zeroed in state blobs with
 * it; all zeros is detached.
 *
 * There is one clock, the input of the OUTERMOST object, the one the caller
 * attached.  That object counts the samples it takes and writes the events.  A
 * part of another object on its enable counts nothing: what it reports is at
 * the sample its owner's event was on.
 *
 * A context has one index, so it serves objects on one input.  One that is
 * fed another's output, at another rate, needs a context of its own.
 */
typedef struct
{
  int32_t enable; /**< Enable the event's probes are on.                  */
  int32_t own;    /**< Non-zero: the caller's object, which counts.       */
} dp_tlm_event_t;

/**
 * @brief Makes the enable an object's probes go on.  Setup.
 *
 * With ::DP_TLM_OWN the object is the one the caller attached: this registers
 * `"<prefix>.<event>"` and starts its events and its count over.  Any other
 * @p enable is a composer's; one that has none for it gives 0, the block's.
 *
 * @param ev     Filled in; left alone when refused.
 * @param t      Context.
 * @param enable ::DP_TLM_OWN, or an enable of @p t.
 * @param prefix The object's prefix, as for its probes.
 * @param event  The event's name under it.
 * @return The enable to register the probes on, or ::DP_ERR_INVALID on an
 *         overlong name, a full table, or an enable @p t never issued.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t      *tlm = dp_tlm_create (1 << 10);
 * dp_tlm_event_t up  = { 0 };
 * int en = dp_tlm_event_attach (&up, tlm, DP_TLM_OWN, "agc", "update");
 * const int32_t g = dp_tlm_probe_on (tlm, "agc.gain_db", 1, en);
 *
 * // A block of 1000 samples from input sample 5000, and an update on the
 * // 40th of them.
 * const size_t at   = 39;
 * const double gain = -3.0;
 * dp_tlm_set_now (tlm, 5000);
 * dp_tlm_event_take (tlm, &up, 1000);
 * dp_tlm_events (tlm, &up, &g, 1, &at, &gain, 1);
 *
 * dp_tlm_rec_t r;
 * assert (dp_tlm_read (tlm, 1, &r, 1) == 1 && r.n == 5039);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
int dp_tlm_event_attach (dp_tlm_event_t *ev, dp_tlm_t *t, int enable,
                         const char *prefix, const char *event);

/**
 * @brief Starts an object's event over: for its reset and a restored state.
 *
 * The next event is number 0 and the next sample input sample 0, or the one
 * dp_tlm_set_now() names; an index given for a block already taken is not used
 * again.  A part's is its composer's to start over, so there this does nothing.
 *
 * @param t  Context; NULL, for an object nobody watches, is a no-op.
 * @param ev The event.
 */
void dp_tlm_event_restart (dp_tlm_t *t, const dp_tlm_event_t *ev);

/**
 * @brief Says where a part's next block lies on the context's input.
 *
 * For an owner that runs a part on what it made of its own input: it takes the
 * part attached with ::DP_TLM_OWN, under a prefix of its own, and calls this
 * before each of the part's blocks. The part then writes its events as it does
 * alone, on the owner's samples.
 *
 * @param t     Context; NULL is a no-op.
 * @param ev    The part's event.
 * @param first The input sample its block starts on, where its samples are the
 *              input's; not read with @p place.
 * @param place Where they are not, as the partial sums a demodulator runs on:
 *              the input sample each of the block's was observed on, never
 *              falling. It has to stay until the block is done. NULL for none.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t      *tlm = dp_tlm_create (1 << 10);
 * dp_tlm_event_t sym = { 0 };
 * int en = dp_tlm_event_attach (&sym, tlm, DP_TLM_OWN, "demod", "symbol");
 * const int32_t e = dp_tlm_probe_on (tlm, "demod.e", 1, en);
 *
 * // The demodulator is fed three sums, and its symbol comes with the second.
 * const uint64_t place[] = { 5100, 5350, 5600 };
 * const size_t   at      = 1;
 * const double   v       = 0.25;
 * dp_tlm_event_block (tlm, &sym, 0, place);
 * dp_tlm_event_take (tlm, &sym, 3);
 * dp_tlm_events (tlm, &sym, &e, 1, &at, &v, 1);
 *
 * dp_tlm_rec_t r;
 * assert (dp_tlm_read (tlm, 1, &r, 1) == 1 && r.n == 5350);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
JM_FORCEINLINE void
dp_tlm_event_block (dp_tlm_t *t, const dp_tlm_event_t *ev, uint64_t first,
                    const uint64_t *place)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  e->seen  = t->stamps;
  e->next  = first;
  e->place = place;
#else
  (void) t;
  (void) ev;
  (void) first;
  (void) place;
#endif
}

/**
 * @brief Out-of-line half of dp_tlm_event_take(): a call an object with
 *        nobody watching never makes.
 *
 * @param t   Context, not NULL.
 * @param ev  The event, attached to it.
 * @param n   Samples in the block.
 */
void dp_tlm_event_take_ (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t n);

/**
 * @brief Takes a block: numbers it, and counts its samples.
 *
 * Once a block for each event of an attached object, before its events,
 * with the samples the object WILL take and not those it was offered: samples
 * that are refused come again, under their own index, and are counted then.
 *
 * An index given by dp_tlm_set_now() since the last block numbers this one;
 * without a new one the count runs on, so the blocks' sizes leave no trace.
 *
 * @param t  Context; NULL is a no-op.
 * @param ev The event.
 * @param n  Samples the object takes.
 */
JM_FORCEINLINE void
dp_tlm_event_take (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t n)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_event_take_ (t, ev, n);
#else
  (void) t;
  (void) ev;
  (void) n;
#endif
}

/**
 * @brief Whether an event is wanted: the one question before a stretch of
 *        work.
 *
 * An object asks before it works anything out for its probes.  While the
 * answer is no it may leave the event's values unmade and its dp_tlm_events()
 * uncalled, and while the index runs forward no record changes by it.  With
 * one exception, which is the object's to keep: a state on change
 * (dp_tlm_probe_state()) is never due by itself.  It reports such a value when
 * it has changed, also when nothing is due.
 *
 * The answer is no only where every probe on the event is on `next`, or is a
 * state on `change`, and `next`'s multiple lies past @p last.  So a probe
 * thinned by decim or on any other sampler, and a value on `change`, makes
 * every event due, as it needs each one.
 *
 * @param t    Context, not NULL.
 * @param ev   The event, attached to it.
 * @param last The furthest input sample the event can fall on in the stretch.
 * @return Non-zero if a record could come of it.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t      *tlm = dp_tlm_create (1 << 10);
 * dp_tlm_event_t up  = { 0 };
 * int en = dp_tlm_event_attach (&up, tlm, DP_TLM_OWN, "agc", "update");
 * int32_t g = dp_tlm_probe_on (tlm, "agc.gain_db", 1, en);
 * dp_tlm_set_cadence (tlm, "agc", 1000, "next");
 *
 * int worked_out = 0;
 * for (uint64_t n = 0; n < 3000; n += 100) // an update each 100 samples
 *   {
 *     dp_tlm_set_now (tlm, n);
 *     if (!dp_tlm_event_due (tlm, &up, n + 99))
 *       continue;
 *     const size_t at  = 99;
 *     const double v   = -3.0;
 *     worked_out++;
 *     dp_tlm_event_take (tlm, &up, 100);
 *     dp_tlm_events (tlm, &up, &g, 1, &at, &v, 1);
 *   }
 * assert (worked_out == 3 && dp_tlm_avail (tlm) == 3);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
JM_FORCEINLINE int
dp_tlm_event_due (const dp_tlm_t *t, const dp_tlm_event_t *ev, uint64_t last)
{
  const dp_tlm_enable_t *e = &t->enables[ev->enable];
  /* Before the latest event: the index went back, as in a recording that is
     played again. */
  return last >= e->due || last < e->n;
}

/**
 * @brief dp_tlm_event_due() for the rows a kernel has left: whether anything
 *        but a state can come of them.
 *
 * While the answer is no the rows need no conversion to what the probes
 * report, and dp_tlm_events() reads none of their columns but those on change,
 * so such a column has to be one that needs none.
 *
 * @param t  Context, not NULL.
 * @param ev The event, attached to it; its block is taken.
 * @param at The last row's sample of the block, as for dp_tlm_events().
 * @return Non-zero if so; always, for an enable another object latches.
 */
JM_FORCEINLINE int
dp_tlm_rows_due (const dp_tlm_t *t, const dp_tlm_event_t *ev, size_t at)
{
  const dp_tlm_enable_t *e = &t->enables[ev->enable];
  return !ev->own
         || dp_tlm_event_due (t, ev, e->map ? e->map[at] : e->first + at);
}

/**
 * @brief Makes the next event due, whatever the cadence says.
 *
 * For an object whose event does not always carry the same probes, as one that
 * has some only while it tracks: a probe that reports again has its first
 * value to give, and nobody asked for it while it was silent.
 *
 * @param t  Context; NULL is a no-op.
 * @param ev The event.
 */
JM_FORCEINLINE void
dp_tlm_event_ask (dp_tlm_t *t, const dp_tlm_event_t *ev)
{
  if (t)
    t->enables[ev->enable].due = 0;
}

/**
 * @brief Counts events nobody wants, for an object that made no row of them.
 *
 * They are numbered as if they had been handed over, and the latest of them is
 * where the event now stands, so dp_tlm_event_due() still sees an index that
 * goes back.
 *
 * @param t  Context; NULL is a no-op.
 * @param ev The event; only one of the object's own is counted.
 * @param k  Events, at least 1.
 * @param n  The input sample of the last of them.
 */
JM_FORCEINLINE void
dp_tlm_event_pass (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t k, uint64_t n)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  e->events += k;
  e->number = e->events - 1;
  e->n      = n > e->n ? n : e->n;
  if (e->seen != t->stamps || n >= e->next)
    e->next = n + 1;
  e->seen = t->stamps;
#else
  (void) t;
  (void) ev;
  (void) k;
  (void) n;
#endif
}

/** Events an object's kernel leaves rows for before it hands them over. */
#define DP_TLM_ROWS 64

/**
 * @brief From which input of a block on an event is wanted: what a kernel
 *        asks before a stretch, to leave rows unmade.
 *
 * dp_tlm_want() fills it and dp_tlm_wanted() reads it, once an event; what was
 * left out is counted by dp_tlm_left() after the stretch.
 */
typedef struct
{
  size_t   from;  /**< The first input of the block whose event is wanted. */
  size_t   rows;  /**< Rows to hand over at once. 1 where one settles what is
                       wanted next: then ask again.                        */
  unsigned flags; /**< The flags as last reported, bit i being probe i's.  */
  size_t   left;  /**< Events left out.                                    */
  size_t   last;  /**< The input of the last of them.                      */
} dp_tlm_want_t;

/**
 * @brief Out-of-line body of dp_tlm_want().  Internal.
 *
 * @param t    Context.
 * @param ev   The event, attached to it; its block is taken.
 * @param at   The next input of the block.
 * @param n    Inputs of the block.
 * @param id   The event's flags.
 * @param n_id Of them, at most 32.
 * @param now  Their present values, bit i for the i-th of them.
 * @return Where the next row is wanted.
 */
dp_tlm_want_t dp_tlm_want_ (const dp_tlm_t *t, const dp_tlm_event_t *ev,
                            size_t at, size_t n, const int32_t *id,
                            size_t n_id, unsigned now);

/**
 * @brief dp_tlm_event_due() for the rest of a block, as a place in it.
 *
 * A loop makes a row of an event only where dp_tlm_wanted() says so: from
 * input @c from of the block on, or where one of its flags is not what was
 * last reported.  The rows it makes go to dp_tlm_events() as before, and the
 * records are those of a loop that made every row.
 *
 * @param t    Context; NULL wants nothing.
 * @param ev   The event, attached to it; its block is taken.
 * @param at   The next input of the block.
 * @param n    Inputs of the block.
 * @param id   The event's flags: states on change whose value is 0 or 1.
 * @param n_id Of them, at most 32.
 * @param now  Their present values, bit i for the i-th of them.
 * @return Where the next row is wanted, for dp_tlm_wanted(). Its @c from is
 *         @p n when no value is due in the block.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t      *tlm = dp_tlm_create (1 << 10);
 * dp_tlm_event_t up  = { 0 };
 * int en = dp_tlm_event_attach (&up, tlm, DP_TLM_OWN, "pll", "update");
 * const int32_t id[] = { dp_tlm_probe_on (tlm, "pll.e", 1, en),
 *                        dp_tlm_probe_state (tlm, "pll.locked", en) };
 * dp_tlm_set_cadence (tlm, "pll.e", 1000, "next");
 *
 * size_t made = 0; // an update each 10 inputs; it locks on input 499
 * dp_tlm_set_now (tlm, 0);
 * dp_tlm_event_take (tlm, &up, 3000);
 * dp_tlm_want_t w = dp_tlm_want (tlm, &up, 0, 3000, id + 1, 1, 0);
 * for (size_t at = 9; at < 3000; at += 10)
 *   {
 *     const unsigned locked = at >= 499;
 *     if (!dp_tlm_wanted (&w, at, locked))
 *       continue;
 *     const double row[] = { 0.5, locked };
 *     made++;
 *     dp_tlm_events (tlm, &up, id, 2, &at, row, 1);
 *     dp_tlm_left (tlm, &up, &w);
 *     w = dp_tlm_want (tlm, &up, at + 1, 3000, id + 1, 1, locked);
 *   }
 * dp_tlm_left (tlm, &up, &w);
 * // pll.e on 9, 1009 and 2009; pll.locked on 9 and 499
 * assert (made == 4 && dp_tlm_avail (tlm) == 5);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
JM_FORCEINLINE dp_tlm_want_t
dp_tlm_want (const dp_tlm_t *t, const dp_tlm_event_t *ev, size_t at, size_t n,
             const int32_t *id, size_t n_id, unsigned now)
{
#ifndef DP_TLM_DISABLE
  if (t)
    return dp_tlm_want_ (t, ev, at, n, id, n_id, now);
#endif
  (void) t;
  (void) ev;
  (void) at;
  (void) id;
  (void) n_id;
  {
    dp_tlm_want_t w = { n, DP_TLM_ROWS, now, 0, 0 };
    return w;
  }
}

/**
 * @brief Whether the event on input @p at of the block needs its row; if not
 *        it is counted.
 *
 * @param w     dp_tlm_want()'s, for this stretch.
 * @param at    The event's input.
 * @param flags The object's flags after it, in dp_tlm_want()'s order.
 * @return 1 when the row is wanted, 0 when it was counted as left out.
 */
JM_FORCEINLINE int
dp_tlm_wanted (dp_tlm_want_t *w, size_t at, unsigned flags)
{
  if (at >= w->from || flags != w->flags)
    return 1;
  w->left++;
  w->last = at;
  return 0;
}

/**
 * @brief Counts what a stretch left out (dp_tlm_event_pass()), after its rows
 *        are handed over.
 *
 * @param t  Context; NULL is a no-op.
 * @param ev The event.
 * @param w  dp_tlm_want()'s, for that stretch; nothing is left in it.
 */
JM_FORCEINLINE void
dp_tlm_left (dp_tlm_t *t, const dp_tlm_event_t *ev, dp_tlm_want_t *w)
{
  if (t && w->left)
    {
      const dp_tlm_enable_t *e = &t->enables[ev->enable];
      dp_tlm_event_pass (t, ev, w->left,
                         e->map ? e->map[w->last] : e->first + w->last);
    }
  w->left = 0;
}

/**
 * @brief Has every state written again and every event due.  A capture does it
 *        as it opens, so that it holds each state from its own start.
 *
 * @param t Context; NULL is a no-op.
 */
void dp_tlm_restate (dp_tlm_t *t);

/**
 * @brief A block of events: each one's sample, and a row of its values.
 *
 * What an object calls after its kernel, once a stretch.  The kernel has left
 * a row for each event and called nothing.  Here the rows become records: each
 * probe's decimation or cadence is applied, and the ring sees one write.
 *
 * The records lie event by event.  Of a block the ring has no room for, the
 * first whole events are written and the rest is counted as dropped.
 *
 * Call dp_tlm_event_take() for the block first; @p at counts from there, so a
 * block handed over in stretches needs one take.
 *
 * @param t    Context; NULL is a no-op.
 * @param ev   The event.
 * @param id   Its probes, one a column; a negative one is skipped.
 * @param n_id Columns, at most ::DP_TLM_MAX_COLUMNS; more write nothing.
 * @param at   The sample of the block each event was observed on, from 0 and
 *             never falling.
 * @param row  The values, @p n rows of @p n_id, as the loop holds them; a
 *             record's value is a float, and is made here.
 * @param n    Events.
 *
 * @code
 * #include <assert.h>
 *
 * dp_tlm_t      *tlm = dp_tlm_create (1 << 10);
 * dp_tlm_event_t up  = { 0 };
 * int en = dp_tlm_event_attach (&up, tlm, DP_TLM_OWN, "agc", "update");
 * const int32_t id[] = { dp_tlm_probe_on (tlm, "agc.gain_db", 1, en),
 *                        dp_tlm_probe_on (tlm, "agc.p_avg", 1, en) };
 *
 * // A block of 1000 samples from input sample 5000, with two updates.
 * const size_t at[]     = { 39, 103 };
 * const double row[][2] = { { -3.0, 0.5 }, { -2.9, 0.6 } };
 * dp_tlm_set_now (tlm, 5000);
 * dp_tlm_event_take (tlm, &up, 1000);
 * dp_tlm_events (tlm, &up, id, 2, at, row[0], 2);
 *
 * dp_tlm_rec_t r[4];
 * assert (dp_tlm_read (tlm, 0, r, 4) == 4);
 * assert (r[1].n == 5039 && r[2].n == 5103 && r[2].value == -2.9f);
 * dp_tlm_destroy (tlm);
 * @endcode
 */
void dp_tlm_events (dp_tlm_t *t, const dp_tlm_event_t *ev, const int32_t *id,
                    size_t n_id, const size_t *at, const double *row,
                    size_t n);

#ifdef __cplusplus
}
#endif

#endif /* DP_TELEMETRY_H */
