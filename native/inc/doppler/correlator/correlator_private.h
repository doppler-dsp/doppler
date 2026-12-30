/**
 * @file correlator_private.h
 * @brief The correlator's detection layer: the ring, the noise estimate,
 *        the one peak picker and the framed push.
 *
 * Not part of the public API.  The correlator's detector flavors and the
 * acquisition engine include it (docs/design/correlator.md section 2: the
 * stream and detection layers, once).
 */
#ifndef DP_CORRELATOR_PRIVATE_H
#define DP_CORRELATOR_PRIVATE_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* dp_det_noise_mode_t and dp_det_peak_t are the correlator's public types. */
#include "doppler/correlator/correlator_core.h"
#include "doppler/f32_buffer/f32_buffer_core.h"
#include "doppler/util/util_core.h"

/* Create a dp_f32_t ring of at least cap_min complex samples.
 * dp_f32_create requires the byte count to be page-aligned, which varies
 * by OS (4 KiB on Linux/Windows, 16 KiB on macOS).  We start at the
 * smallest power-of-2 >= cap_min and double until create succeeds. */
static inline dp_f32_t *
dp_det_ring_create (size_t cap_min)
{
  size_t cap = dp_next_pow_two (cap_min > 1 ? cap_min : 1);
  dp_f32_t *ring = NULL;
  while (!ring)
    {
      ring = dp_f32_create (cap);
      if (!ring)
        {
          cap <<= 1;
          if (cap > ((size_t)1 << 28))
            return NULL; /* refuse > 256 M samples */
        }
    }
  return ring;
}

/**
 * @brief A value dp_correlator_sidelobe_ratio() of the same two hits never
 *        exceeds, for the cost of a table read.
 *
 * The ratio builds a row of transforms for a hit it has not read against
 * before, and a pick mostly needs only to know that a sidelobe is too small,
 * or the peak too strong, for it to matter. The first call builds the table,
 * lag_bins columns of 65 floats and two a tile; make it where a stall does no
 * harm.
 *
 * It is a bound by derivation (correlator_core.c), so it holds at every
 * Doppler and wherever the emitter's code wraps inside the epoch. The wrap
 * matters: off a whole epoch rate the mix does not close over a period, and
 * the part of the code past the wrap turns by the rest. dp_correlator_dsl_db()
 * reads one wrap, at the period's start, so it is no such bound: on Gold-1023
 * the largest sidelobe is 0.120 of the peak there and 0.135 over every wrap,
 * 0.477 of an epoch rate off the tile. The ratio places the wrap where the
 * hit's lag has it.
 *
 * @param st   A search flavor (non-NULL).
 * @param from The hit whose emitter's sidelobes are bounded.
 * @param to   The hit whose cell they are bounded at.
 * @return The ceiling, from 0 to 1; 1 where the engine has none (a code too
 *         short, or a replica whose samples differ in magnitude).
 */
double dp__search_sidelobe_ceiling (dp_correlator_state_t     *st,
                                    const dp_correlator_hit_t *from,
                                    const dp_correlator_hit_t *to);

static int
dp_det_cmp_f32_asc (const void *a, const void *b)
{
  float fa = *(const float *)a;
  float fb = *(const float *)b;
  return (fa > fb) - (fa < fb);
}

/**
 * @brief The per-chunk noise aggregates -- MEAN, MIN, MAX -- over bins
 *        &#91;lo, hi&#93;, needing no scratch buffer.
 *
 * MEDIAN has no per-chunk form (it must sort the whole range), so it is not
 * computed here and returns 0; use dp_det_noise_estimate() for it. A caller
 * that works a chunk at a time (acq's parallel tiles) calls THIS, so it cannot
 * even ask for a median without a scratch buffer: the invariant is in the
 * signature, not in a NULL passed to something that would dereference it.
 *
 * @param mag   Magnitude vector (length >= hi+1).
 * @param lo    First bin, inclusive.
 * @param hi    Last bin, inclusive.
 * @param mode  DP_DET_NOISE_MEAN, DP_DET_NOISE_MIN or DP_DET_NOISE_MAX.
 * @return      The aggregate; 0 if lo > hi or mode is DP_DET_NOISE_MEDIAN.
 */
static inline float
dp_det_noise_chunk (const float *mag, size_t lo, size_t hi,
                    dp_det_noise_mode_t mode)
{
  if (lo > hi)
    return 0.0f;
  switch (mode)
    {
    case DP_DET_NOISE_MEAN:
      {
        float s = 0.0f;
        for (size_t i = lo; i <= hi; i++)
          s += mag[i];
        return s / (float)(hi - lo + 1);
      }
    case DP_DET_NOISE_MIN:
      {
        float m = mag[lo];
        for (size_t i = lo + 1; i <= hi; i++)
          if (mag[i] < m)
            m = mag[i];
        return m;
      }
    case DP_DET_NOISE_MAX:
      {
        float m = mag[lo];
        for (size_t i = lo + 1; i <= hi; i++)
          if (mag[i] > m)
            m = mag[i];
        return m;
      }
    case DP_DET_NOISE_MEDIAN:
      break; /* no per-chunk form: see above */
    }
  return 0.0f;
}

/**
 * @brief Aggregate |corr| over bins &#91;lo, hi&#93; using the selected mode.
 *
 * Returns 0 if lo > hi (empty range) — the caller maps that to test_stat=0.
 *
 * @param mag     Magnitude vector (length >= hi+1).
 * @param lo      First bin, inclusive.
 * @param hi      Last bin, inclusive.
 * @param scratch Caller-allocated buffer of length >= (hi-lo+1) floats;
 *                used only for DP_DET_NOISE_MEDIAN (avoids a heap alloc per
 *                push).
 * @param mode    Aggregation mode.
 * @return        Aggregated noise estimate, or 0 if lo > hi.
 */
static inline float
dp_det_noise_estimate (const float *mag, size_t lo, size_t hi, float *scratch,
                    dp_det_noise_mode_t mode)
{
  if (mode != DP_DET_NOISE_MEDIAN)
    return dp_det_noise_chunk (mag, lo, hi, mode);
  if (lo > hi)
    return 0.0f;
  const size_t count = hi - lo + 1;
  memcpy (scratch, mag + lo, count * sizeof (float));
  qsort (scratch, count, sizeof (float), dp_det_cmp_f32_asc);
  return scratch[count / 2];
}

/**
 * @brief The maximum of a surface, iterated with exclusion zones: every
 *        peak above a gate, strongest first, at most `max_peaks` of them.
 *
 * The one argmax under both detectors (docs/design/async-dsss-receiver.md
 * §7.1). Each pick is the largest unmasked cell; if it is not above
 * `gate` the list ends there (the gate is `eta` in the surface's own units,
 * so a second peak is another draw from the same cells against the same
 * union bound -- the threshold does not change with the list). A pick's
 * zone -- `excl_rows` either side along the rows and `excl_cols` along the
 * columns, CIRCULAR on both axes, since every surface this serves is an FFT
 * bin axis by a circular correlation lag axis -- is masked so the emitter
 * just reported cannot be reported again from its own shoulders; outside
 * the zone a second emitter has its own maximum. The zone is therefore the
 * detector's resolution, and it is the caller's to size from the code and
 * the dwell (one Doppler bin by one chip: the main lobe's first nulls).
 *
 * `mask` is the caller's, `ny * nx` bytes, initialised by the caller: 0 for
 * a candidate cell, non-zero for one that is never a candidate (a Doppler
 * band the engine does not search). On return every listed peak's zone is
 * marked as well. Nothing here allocates, and the cost is `max_peaks`
 * scans of the surface plus the zones -- the duration rule of §5.1.
 *
 * **`mask` may be NULL when `max_peaks` is 1.** The mask exists to carry a
 * pick's zone to the next pick; with one pick there is no next, and every
 * cell is a candidate. The call is then the classic detector's own loop --
 * one pass, one compare per cell, nothing written -- rather than a mask
 * cleared over the surface and read back once per cell for a zone that is
 * never applied. Measured (doppler#1208): the masked form at one peak cost
 * `detector2d::push` 22-43%. A NULL mask with `max_peaks > 1` is a caller
 * error and lists one peak.
 *
 * @param surf      The surface, row-major `ny x nx`.
 * @param ny, nx    Its geometry.
 * @param gate      A peak must exceed this (strictly) to be listed.
 * @param excl_rows Zone half-width along rows (0 = the row alone).
 * @param excl_cols Zone half-width along columns (0 = the column alone).
 * @param mask      `ny * nx` bytes, 0 = candidate; updated in place.
 * @param out       Receives up to `max_peaks` peaks, strongest first.
 * @param max_peaks Capacity of `out`.
 * @return          Peaks listed (0 when nothing exceeds the gate).
 */
static inline size_t
dp_det_peak_list (const float *surf, size_t ny, size_t nx, float gate,
               size_t excl_rows, size_t excl_cols, uint8_t *mask,
               dp_det_peak_t *out, size_t max_peaks);

/** Cells in one block of a masked scan: the unit dp_det_peak_tops() keeps a
 *  value for and dp_det_peak_next() reads again. */
#define DP_DET_PEAK_BLOCK 256u

/** Blocks a range of @p len cells is cut into, the last one partial. */
static inline size_t
dp_det_peak_blocks (size_t len)
{
  return len / DP_DET_PEAK_BLOCK + (len % DP_DET_PEAK_BLOCK != 0);
}

/**
 * @brief The largest candidate of the cells from @p b0 up to, and not
 *        including, @p b1, or -INFINITY when every one is masked or NaN.
 *
 * Lane-wise, so the compiler vectorizes it. A NaN enters as -INFINITY, like
 * a masked cell: a NaN is never a candidate (U2 of
 * docs/design/archive/correlator-step3.md), and mapping it out here means
 * no max instruction the compiler picks under -ffast-math (FMAX propagates
 * a NaN, FMAXNM drops it) ever sees one. `x != x` needs NaNs honoured:
 * every doppler build passes -fno-finite-math-only (CMakeLists.txt, with
 * its canary); a consumer of this installed header under a bare -ffast-math
 * (or clang-cl /fp:fast) folds the test away and loses the rule.
 */
static inline float
dp_det_peak_block_top (const float *surf, const uint8_t *mask, size_t b0,
                    size_t b1)
{
  enum
  {
    LANES = 8
  };
  float top[LANES];
  for (size_t l = 0; l < LANES; l++)
    top[l] = -INFINITY;
  size_t k = b0;
  for (; k + LANES <= b1; k += LANES)
    for (size_t l = 0; l < LANES; l++)
      {
        const float x = surf[k + l];
        const float v = mask[k + l] || x != x ? -INFINITY : x;
        top[l]        = v > top[l] ? v : top[l];
      }
  for (size_t l = 0; k < b1; k++, l++)
    {
      const float x = surf[k];
      const float v = mask[k] || x != x ? -INFINITY : x;
      top[l]        = v > top[l] ? v : top[l];
    }
  float m = top[0];
  for (size_t l = 1; l < LANES; l++)
    m = top[l] > m ? top[l] : m;
  return m;
}

/** A pick in progress over a surface's blocks. Start it at (the index that
 *  says "none", -INFINITY). */
typedef struct
{
  size_t cell;  /**< The first largest candidate seen so far. */
  float  value; /**< Its value; -INFINITY before the first.   */
} dp_det_peak_pick_t;

/** Offer a pick the block starting at @p b0, whose largest candidate is
 *  @p top. Strict `>`: of equal maxima the first one offered stays. */
static inline void
dp_det_peak_offer (const float *surf, const uint8_t *mask, size_t b0,
                   float top, dp_det_peak_pick_t *pick)
{
  if (!(top > pick->value))
    return;
  size_t k = b0;
  while (mask[k] || surf[k] != top)
    k++; /* ends: a candidate of this block holds `top` */
  *pick = (dp_det_peak_pick_t){ k, top };
}

/**
 * @brief The first pass of a list: each block's largest candidate in
 *        `[k0, k1)`, into `tops[0 .. dp_det_peak_blocks (k1 - k0))`.
 *
 * What a kept value means afterwards: an UPPER BOUND on its block. A listed
 * pick's zone only masks cells, and masking can only lower a block's
 * largest candidate, never raise it. So while the surface is not rewritten
 * and no cell is unmasked, dp_det_peak_next() may skip a block on its kept
 * value alone.
 */
static inline void
dp_det_peak_tops (const float *surf, const uint8_t *mask, size_t k0, size_t k1,
               float *tops)
{
  for (size_t b0 = k0; b0 < k1; b0 += DP_DET_PEAK_BLOCK)
    *tops++ = dp_det_peak_block_top (
        surf, mask, b0,
        k1 - b0 < DP_DET_PEAK_BLOCK ? k1 : b0 + DP_DET_PEAK_BLOCK);
}

/**
 * @brief One pick from the values dp_det_peak_tops() kept: raises @p pick to
 *        the first maximum of `[k0, k1)` if that beats it.
 *
 * A block is read again only when its bound beats the pick so far, and its
 * bound then becomes its true value under @p mask. Chained over consecutive
 * ranges with one @p pick, the result is the cell dp_det_peak_scan() finds in
 * one scan over them all, whatever the ranges. Rescanning every cell once a
 * pick was over half the caller's own time in a slow AsyncDsssPool push
 * (doppler#3795).
 *
 * The one difference from dp_det_peak_scan(): a candidate whose value is
 * -INFINITY is not picked, because that is how a block with no candidate
 * reads. A decided surface holds magnitudes or powers, never one.
 *
 * @param surf The surface, unchanged since dp_det_peak_tops().
 * @param mask Its mask, cells added to it at most.
 * @param k0   First cell of the range, as dp_det_peak_tops() was given it.
 * @param k1   One past its last.
 * @param tops The range's kept values; tightened in place.
 * @param pick The pick so far; raised in place.
 */
static inline void
dp_det_peak_next (const float *surf, const uint8_t *mask, size_t k0, size_t k1,
               float *tops, dp_det_peak_pick_t *pick)
{
  for (size_t b0 = k0; b0 < k1; b0 += DP_DET_PEAK_BLOCK, tops++)
    {
      if (!(*tops > pick->value))
        continue;
      const size_t b1
          = k1 - b0 < DP_DET_PEAK_BLOCK ? k1 : b0 + DP_DET_PEAK_BLOCK;
      *tops           = dp_det_peak_block_top (surf, mask, b0, b1);
      dp_det_peak_offer (surf, mask, b0, *tops, pick);
    }
}

/**
 * @brief One scan of dp_det_peak_list(): the first maximum of `surf` over the
 *        cells `[k0, k1)` that `mask` leaves as candidates.
 *
 * Returns the cell, or `k1` when no cell in the range is a candidate. A
 * NaN cell is never a candidate (U2 of
 * docs/design/archive/correlator-step3.md), on either path: a range of NaNs
 * returns `k1`, as a fully masked one does. The pick is the FIRST maximum
 * (strict `>`). `mask` may be NULL: every cell is then a candidate, and
 * the loop is the plain argmax on purpose -- a four-lane unrolled form runs
 * 4x faster in isolation but moves detector2d::push by nothing measurable
 * (doppler#1208), so the simple one stays.
 *
 * Masked, it takes each block's largest candidate (dp_det_peak_block_top())
 * and looks for the cell only in a block that beats the pick so far;
 * test_correlator_detector_2d.c holds it to the plain loop over multi-block
 * surfaces. A list that picks more than once from one surface keeps the
 * blocks' values instead, over the same helper: dp_det_peak_tops() and
 * dp_det_peak_next().
 */
static size_t
dp_det_peak_scan (const float *surf, const uint8_t *mask, size_t k0, size_t k1)
{
  if (!mask)
    {
      /* The seed is the first cell that is not NaN: nothing compares
         larger than a NaN, so a NaN seed would hold the pick against every
         later cell (U2: a NaN is never a peak). On finite data the seed
         is k0 and the loop is the plain argmax. */
      size_t best = k0;
      while (best < k1 && isnan (surf[best]))
        best++;
      if (best >= k1)
        return k1;
      for (size_t k = best + 1; k < k1; k++)
        if (surf[k] > surf[best])
          best = k;
      return best;
    }
  dp_det_peak_pick_t pick = { k1, -INFINITY };
  for (size_t b0 = k0; b0 < k1; b0 += DP_DET_PEAK_BLOCK)
    {
      const size_t b1
          = k1 - b0 < DP_DET_PEAK_BLOCK ? k1 : b0 + DP_DET_PEAK_BLOCK;
      dp_det_peak_offer (surf, mask, b0,
                         dp_det_peak_block_top (surf, mask, b0, b1), &pick);
    }
  /* No block beat -INFINITY: any candidate left holds exactly that. */
  if (pick.cell == k1)
    for (size_t k = k0; k < k1; k++)
      if (!mask[k] && !isnan (surf[k]))
        return k;
  return pick.cell;
}

/**
 * @brief The exclusion zone of a pick at `(r, c)`, marked into `mask`:
 *        `excl_rows` either side along the rows and `excl_cols` along the
 *        columns, CIRCULAR on both axes (an FFT bin axis by a circular
 *        correlation lag axis), each half-width clamped to half the axis.
 */
static void
dp_det_peak_zone (uint8_t *mask, size_t ny, size_t nx, size_t r, size_t c,
               size_t excl_rows, size_t excl_cols)
{
  const size_t rh = excl_rows < ny / 2 ? excl_rows : ny / 2;
  const size_t ch = excl_cols < nx / 2 ? excl_cols : nx / 2;
  for (size_t dr = 0; dr <= 2 * rh; dr++)
    {
      size_t rr = (r + ny + dr - rh) % ny;
      for (size_t dc = 0; dc <= 2 * ch; dc++)
        mask[rr * nx + (c + nx + dc - ch) % nx] = 1;
    }
}

static inline size_t
dp_det_peak_list (const float *surf, size_t ny, size_t nx, float gate,
               size_t excl_rows, size_t excl_cols, uint8_t *mask,
               dp_det_peak_t *out, size_t max_peaks)
{
  const size_t n     = ny * nx;
  size_t       count = 0;
  if (!mask)
    {
      /* One peak, no zone to carry: the argmax, and the same pick the
         masked loop below makes (strict `>`, so the first maximum wins). */
      if (n == 0)
        return 0;
      const size_t best = dp_det_peak_scan (surf, NULL, 0, n);
      if (best == n || !(surf[best] > gate))
        return 0;
      out[0].row   = best / nx;
      out[0].col   = best % nx;
      out[0].value = surf[best];
      return 1;
    }
  while (count < max_peaks)
    {
      const size_t best = dp_det_peak_scan (surf, mask, 0, n);
      if (best == n || !(surf[best] > gate))
        break;
      const size_t r = best / nx, c = best % nx;
      out[count].row   = r;
      out[count].col   = c;
      out[count].value = surf[best];
      count++;
      dp_det_peak_zone (mask, ny, nx, r, c, excl_rows, excl_cols);
    }
  return count;
}

/* ── The framed drain, once ────────────────────────────────────────────── */

/**
 * @brief One frame's work for dp_det_framed_push(): correlate @p frame and, on
 *        a dump that passes the gate, write ONE result at index @p slot of
 *        @p result. Returns 1 if it wrote one, 0 if not -- never more.
 */
typedef int (*dp_det_frame_step_fn) (void *obj, const float _Complex *frame,
                                  void *result, size_t slot);

/**
 * @brief The detectors' push: any chunk in through the ring's framer, frames
 *        of @p n at hop @p n out through @p step, never a lost input.
 *
 * dp_correlator_push() is this, with the detector flavors' step.
 * Each frame yields at most one result, so the framer is fed only what
 * completes as many WHOLE frames as @p result has room for, and no partial
 * frame past them -- dp_f32_framer_feed_frames(), the rule acq shares -- and
 * every frame fed is drained before the next feed. That makes a batch exact
 * rather than an estimate: a batch can never write past the room (each frame
 * takes at most one slot) or strand a whole frame in the framer (all are
 * drained). Break either and the push overfills @p result or strands frames;
 * acq breaks the first (a dump reports several peaks),
 * which is why it has its own drain.
 *
 * Once @p result is full -- and with no room it is full from the start --
 * the push takes the rest of its input only if the rest completes no
 * frame (dp_f32_framer_feed_carry()): that rest is then the carry, taken
 * without loss. Otherwise it
 * takes nothing more, so a push that stops short of its input stops on a
 * frame boundary, never part-way into a frame it cannot report. A caller
 * that cannot resume (Python: one call per push) loses only what a push
 * leaves, and stays frame-aligned when that is a whole number of frames.
 * A resume loop needs room for at least one: with none, a push takes
 * nothing that completes a frame. Input that runs out mid-frame is the
 * carry, held for the next call.
 *
 * @param fr           The object's framer.
 * @param in           Input samples.
 * @param n_in         Samples in @p in.
 * @param result       The caller's results, handed to @p step.
 * @param max_results  Room in @p result.
 * @param step         The object's per-frame work.
 * @param obj          Handed to @p step.
 * @param consumed     Set to the samples of @p in this push took.
 * @return Results written.
 */
static inline size_t
dp_det_framed_push (dp_f32_framer_t *fr, const float _Complex *in, size_t n_in,
                 void *result, size_t max_results, dp_det_frame_step_fn step,
                 void *obj, size_t *consumed)
{
  size_t ndet = 0, off = 0;
  while (ndet < max_results)
    {
      off += dp_f32_framer_feed_frames_view (fr, in + off, n_in - off,
                                             max_results - ndet);
      size_t                drained = 0;
      const float _Complex *frame; /* into the ring, contiguous across wrap */
      while ((frame = dp_f32_framer_next_view (fr)) != NULL)
        {
          drained++;
          ndet += (size_t)step (obj, frame, result, ndet);
        }
      if (!drained)
        break; /* the input is used up: the rest of a frame is the carry */
    }
  /* Full: the rest is the carry if it completes no frame, else the push
     stops on the boundary. */
  if (ndet == max_results)
    off += dp_f32_framer_feed_carry_view (fr, in + off, n_in - off);
  *consumed = off;
  return ndet;
}

/* ── The search flavors' halves of the shared functions (#2752 3.4b) ───────
 * correlator_core.c's search section defines them; dp_correlator_push, _reset, _destroy and
 * the state triplet dispatch to them on the flavor (correlator_core.c), so
 * a caller names only the one function. */
/**
 * @brief dp_correlator_push() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @param x Input, @p n_in complex samples.
 * @param n_in Samples in @p x.
 * @param out Hits, room for @p max_out.
 * @param max_out Capacity of @p out.
 * @return Hits written.
 */
size_t dp__search_push (dp_correlator_state_t *st, const float _Complex *x,
                        size_t n_in, dp_correlator_hit_t *out,
                        size_t max_out);
/**
 * @brief dp_correlator_set_threads() without the start: the count is
 *        planned, and the workers start at the first push. For an object
 *        that sets its search's default at create, where a pool may set
 *        another count before anything is pushed.
 * @param st A search flavor (non-NULL).
 * @param n Thread count, as dp_correlator_set_threads() takes it.
 */
void dp__search_plan_threads (dp_correlator_state_t *st, int n);
/**
 * @brief dp_correlator_create_continuous() saying why it refuses, for an
 *        object that passes the reason on. Every argument but the last is
 *        that function's.
 * @param code Its code chips, 0 or 1.
 * @param code_len Its chips in @p code.
 * @param sample_rate Its input sample rate, Hz.
 * @param chip_rate Its chip rate, Hz.
 * @param symbol_rate Its symbol rate, Hz.
 * @param cn0_dbhz Its design C/N0, dB-Hz.
 * @param doppler_uncertainty Its Doppler search half-width, Hz.
 * @param pfa Its false-alarm probability.
 * @param pd Its detection probability.
 * @param noise_mode Its noise reference.
 * @param code_only_epochs Its unmodulated code periods.
 * @param doppler_rate Its Doppler rate, Hz/s.
 * @param why On refusal, a sentence that opens with "Correlator: " and names
 *        the argument, good until this thread's next refusal; untouched
 *        otherwise, and when memory runs out. May be NULL.
 * @return The search, or NULL when refused or out of memory.
 */
dp_correlator_state_t *dp__search_create_continuous (
    const uint8_t *code, size_t code_len, double sample_rate, double chip_rate,
    double symbol_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, int noise_mode, size_t code_only_epochs,
    double doppler_rate, const char **why);
/**
 * @brief Use a new search's memory once, so that its first dwell costs what
 *        the later ones do.
 *
 * Runs one block of zeros through the search on the calling thread, builds
 * the planned workers' scratch (dp__search_plan_threads()), and resets. It
 * starts no worker, and the search is left as a new one: its state blob and
 * its results are those of a search never warmed (doppler#4048).
 *
 * @param st A search flavor (non-NULL) that has been fed nothing and has no
 *           telemetry or surface sink attached.
 */
void dp__search_warm (dp_correlator_state_t *st);
/**
 * @brief Would a push of @p n more samples end a dwell?
 *
 * For a caller that plans its work: the dwell's end is where a search does
 * most of it at once. A push with room for every hit ends a dwell exactly
 * when this says so.
 *
 * @param st A search flavor (non-NULL).
 * @param n  Samples the push would be given.
 * @return 1 or 0.
 */
int dp__search_dwell_ends_in (const dp_correlator_state_t *st, size_t n);
/**
 * @brief Take a search's workers away, so that it runs on the calling thread.
 *
 * For a search that is itself a task of a caller's worker pool: it must wake
 * no workers of its own. The count asked for (dp_correlator_set_threads())
 * stands, and the state blob with it. Every stage gives the same bytes on any
 * count, so taking them between two pushes changes no result.
 *
 * @param st   A search flavor (non-NULL).
 * @param[out] planned The planned count, for dp__search_give_workers().
 * @return Its workers, or NULL when it has none yet.
 */
dp_pool_t *dp__search_take_workers (dp_correlator_state_t *st, int *planned);
/**
 * @brief Give back what dp__search_take_workers() took.
 * @param st      The same search.
 * @param workers What the call returned.
 * @param planned What it wrote.
 */
void dp__search_give_workers (dp_correlator_state_t *st, dp_pool_t *workers,
                              int planned);
/**
 * @brief dp_correlator_reset() on a search flavor.
 * @param st A search flavor (non-NULL).
 */
void dp__search_reset (dp_correlator_state_t *st);
/**
 * @brief dp_correlator_destroy() on a search flavor.
 * @param st A search flavor; may be NULL.
 */
void dp__search_destroy (dp_correlator_state_t *st);
/**
 * @brief dp_correlator_consumed() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @return Samples the last push took.
 */
size_t dp__search_consumed (const dp_correlator_state_t *st);
/**
 * @brief dp_correlator_state_bytes() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @return The blob size, bytes.
 */
size_t dp__search_state_bytes (const dp_correlator_state_t *st);
/**
 * @brief dp_correlator_get_state() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @param blob Destination, dp__search_state_bytes() bytes.
 */
void dp__search_get_state (const dp_correlator_state_t *st, void *blob);
/**
 * @brief dp_correlator_state_check() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @param blob Candidate blob.
 * @return DP_OK or DP_ERR_INVALID; @p st is never written.
 */
int dp__search_state_check (const dp_correlator_state_t *st,
                            const void *blob);
/**
 * @brief dp_correlator_set_state() on a search flavor.
 * @param st A search flavor (non-NULL).
 * @param blob Source blob.
 * @return DP_OK, or DP_ERR_INVALID with @p st unchanged.
 */
int dp__search_set_state (dp_correlator_state_t *st, const void *blob);

/* ── The search flavors' rules, unit-tested as rules (#2752 3.4b) ───────── */

/* The rate hypotheses an engine at coherent depth `D` really searches.
 *
 * The de-chirp is exp(-j pi a t^2) over the block's epochs, t = (i - (D-1)/2)
 * T. At D = 1 that is t = 0, and at D = 2 it is t = +-T/2: equal t^2, so every
 * hypothesis multiplies the block by ONE constant phase and the surfaces are
 * identical. N looks that are one look must not be priced as N (the gate
 * rose 3.868 -> 4.214 for nothing), run N times (N times the cost), or pick
 * among (a strict > keeps hypothesis 0, which reports -R whatever the
 * carrier does: 1240 of 1240 hits at a true rate of 0, doppler#2221
 * review). A rate is invisible to a block of one or two epochs; the count
 * there is 1 and the reported rate is 0. Here rather than in search_core.c so
 * the bench, reporting the schedule the engine runs, passes the same
 * count. */
static inline size_t
dp_search_rate_count_at (size_t rate_hyps, size_t D)
{
  return D > 2 ? rate_hyps : 1;
}

/**
 * @brief Does hypothesis @p h's statistic @p stat replace the best so far,
 *        @p best? The rule the rate search picks its winner by.
 *
 * Hypothesis 0 always wins the first place, whatever it reads: a dwell
 * whose every statistic is NaN (a power that overflows float is inf/inf)
 * would otherwise fail `stat > best` at every hypothesis, pick none, and
 * leave the search restoring the PREVIOUS dwell's winning surface. After
 * it, a hypothesis must beat the best strictly, so a NaN never displaces
 * one and ties keep the earlier.
 *
 * Unit-tested as a rule on NaN / inf / finite values, because the
 * end-to-end route to a NaN statistic (a float power overflowing) depends
 * on the compiler's code generation and differs between Release and Debug.
 */
static inline int
dp_search_rate_better (size_t h, float stat, float best)
{
  return h == 0 || stat > best;
}

/* The tile-edge alias (doppler#1270). A tile de-rotates by its own
 * centre, so an emitter near the edge between two tiles leaves half a
 * span of residual inside the epoch in both, and the slow-time transform
 * folds modulo the epoch rate: the two neighbours read the emitter at the
 * same row index and, measured on the pool's grid at 45 dB-Hz, within
 * 0.03 dB of each other -- the pick is the noise's, one tile low or high,
 * half the time on the edge and one time in six 68 Hz inside it. The
 * block can tell when it is asked at the ROW's frequency: the raw epochs
 * mixed by the row's own frequency correlate with the replica at the
 * pick's code phase with under half a row of residual, and mixed by that
 * frequency one span off the residual is exactly one cycle per epoch, a
 * correlation of zero. Three hypotheses -- the row, one span down, one
 * span up -- summed over the block's epochs non-coherently (a data
 * transition inside an epoch costs every hypothesis the same), each
 * epoch's column walked by the hypothesis's own code rate as
 * the map's ramp walks the tile's. dp_search_resolve_tile_alias(), below,
 * returns the native row that wins, and the pick's own row when the engine
 * is not block-coherent and tiled -- what dp_search_tile_alias_applies()
 * tells apart. */
static inline int
dp_search_tile_alias_applies (const dp_correlator_state_t *st)
{
  return st->search->blk_raw && st->search->window_bins > 1
         && st->search->coherent_bins > 1;
}

/* One hypothesis of dp_search_resolve_tile_alias(): the pick's power summed
 * over the block's epochs with the raw epochs mixed by the row's own
 * frequency `h` spans off (h = -1, 0, +1), in epoch order. Split out so the
 * search can fan a dwell's (pick, hypothesis) pairs across its pool
 * (search_report_peaks()); every caller sums in this one order, so a row
 * resolved fanned is bit-identical to one resolved serially. Only for an
 * engine dp_search_tile_alias_applies() says is tiled and block-coherent. */
static inline double
dp_search_tile_alias_power (const dp_correlator_state_t *st, size_t row,
                         size_t col, long h)
{
  const size_t D = st->search->coherent_bins, nx = st->search->code_bins;
  const size_t rows = st->search->window_bins * D;
  const double f0 = (double)dp_fftfreq_index (row, rows) * st->search->doppler_res_hz;
  const double span = st->search->fs / (double)nx;
  /* The pick's column on a padded lag axis (lag_bins) is a lag in samples
     of col * code_bins / lag_bins; the raw epochs are correlated at the
     nearest whole sample. */
  if (st->search->lag_bins != nx)
    col = (size_t)lround ((double)col * (double)nx / (double)st->search->lag_bins)
          % nx;
  const double f = f0 + (double)h * span;
  /* The code-rate walk of this hypothesis, samples per epoch: a
     positive Doppler runs the chip clock fast and the peak sits
     EARLIER each epoch (the map's ramp convention). */
  const double d  = st->search->carrier_freq_hz > 0.0
                        ? f / st->search->carrier_freq_hz * (double)nx
                        : 0.0;
  double       pw = 0.0;
  for (size_t e = 0; e < D; e++)
    {
      const long sh = lround (((double)e - 0.5 * (double)(D - 1)) * d);
      const long c0 = (((long)col - sh) % (long)nx + (long)nx) % (long)nx;
      const double _Complex acc = dp_correlator_cell_corr (
          st, st->search->blk_raw + e * nx, (size_t)c0, f, (double)(e * nx));
      pw += creal (acc) * creal (acc) + cimag (acc) * cimag (acc);
    }
  return pw;
}

/* The winner of the three hypotheses' powers `pw[0..2]` (h = -1, 0, +1):
 * the first strict maximum, as the row it names. */
static inline size_t
dp_search_tile_alias_pick (const dp_correlator_state_t *st, size_t row,
                        const double pw[3])
{
  const size_t D = st->search->coherent_bins;
  const size_t rows = st->search->window_bins * D;
  double       best = -1.0;
  long         win  = 0;
  for (long h = -1; h <= 1; h++)
    if (pw[h + 1] > best)
      {
        best = pw[h + 1];
        win  = h;
      }
  return (size_t)(((long)row + win * (long)D + (long)rows) % (long)rows);
}

/* The correlation mainlobe's half-width in surface columns: shape.zone is
 * counted in samples of the code period, and a padded lag axis has
 * lag_bins / code_bins columns a sample (rounded up, so a padded zone never
 * covers less of the mainlobe than the native one). */
static inline size_t
dp_search_zone_cols (const dp_correlator_state_t *st)
{
  dp_correlator_search_t *const srch = st->search;
  return (srch->shape.zone * srch->lag_bins + srch->code_bins - 1)
         / srch->code_bins;
}

/* The half-width across the lags of the zone a listed peak marks:
 * dp_correlator_set_peak_zone()'s, in lag columns (a chip is lag_bins / sf
 * of them), else the mainlobe's. The twin rule keeps the mainlobe's
 * (dp_search_zone_cols) whatever this is. */
static inline size_t
dp_search_list_zone_cols (const dp_correlator_state_t *st)
{
  const dp_correlator_search_t *srch = st->search;
  if (!(st->zone_half_chips > 0.0))
    return dp_search_zone_cols (st);
  /* The most whole columns whose width stays within half_chips: never
     wider than asked, so a zone of the pick's key masks only what the key
     would drop (2,048 lags on 1,023 chips is 2.002 a chip; a ceiling made
     that 3 columns, 1.5 chips). Clamped before the cast: a finite
     half_chips can still be huge, and the zone clamps to half the axis
     anyway. */
  const double c = floor (st->zone_half_chips * (double)srch->lag_bins
                          / (double)srch->sf);
  return c < (double)srch->lag_bins ? (size_t)c : srch->lag_bins;
}

/* The native row a surface pick reports: the surface is the Doppler axis
 * interpolated `interp`-fold, and every consumer scales `doppler_bin` by
 * `doppler_res_hz`, so a pick on an interpolated row is reported at the
 * native row of the strongest native cell within its own zone (the two
 * native neighbours), at its column -- the same rule as before the list,
 * applied per peak instead of once to the global maximum. `interp == 1`
 * (wideband mode, and D == 1) is the identity. */
static inline size_t
dp_search_native_row (const dp_correlator_state_t *st, const float *surf,
                   size_t row, size_t col)
{
  dp_correlator_search_t *const srch = st->search;
  if (srch->interp <= 1)
    return row;
  const size_t rows = srch->n_surf / srch->lag_bins;
  size_t       best = rows;
  for (size_t d = 0; d <= 2 * srch->interp; d++)
    {
      size_t r = (row + rows + d - srch->interp) % rows;
      if (r % srch->interp)
        continue;
      size_t k = r * srch->lag_bins + col;
      if (best == rows || surf[k] > surf[best * srch->lag_bins + col])
        best = r;
    }
  return best / srch->interp;
}

/* The three hypotheses in order, then the winner (see above). */
static inline size_t
dp_search_resolve_tile_alias (const dp_correlator_state_t *st, size_t row, size_t col)
{
  if (!dp_search_tile_alias_applies (st))
    return row;
  double pw[3];
  for (long h = -1; h <= 1; h++)
    pw[h + 1] = dp_search_tile_alias_power (st, row, col, h);
  return dp_search_tile_alias_pick (st, row, pw);
}

/**
 * @brief Per-object extra header for an engine's cross-call state.
 *
 * The state blob is the *only* thing a fresh engine needs to continue a
 * stream from `(descriptor, state, input)` — it makes the engine a pure
 * transducer for the elastic fan-out (thread / process / pod).  Standard
 * bytes interface (see dp_state.h); layout, contiguous and flat:
 *
 *   `[ dp_state_hdr_t ] [ uint64_t flavor ] [ dp_search_extra_t ]`
 *   `[ the framer's snapshot ]`   (the carry, fewer than frame_n samples;
 *                                  its own self-validating child blob)
 *   `[ float          nc_surface[n] ]`             (only when n_noncoh > 1)
 *   `[ uint32_t       twins[2 * max_peaks] ]`      (held row, col pairs)
 *
 * Build the byte buffer with dp_correlator_state_bytes(); set_state validates the
 * envelope (magic/version/size) plus n / n_noncoh below, rejecting a
 * mismatch rather than reinterpreting it.
 */
typedef struct
{
  uint16_t has_nc; /**< 1 if `nc_surface[n]` follows the samples.     */
  uint16_t keep_surface;     /**< The keep_surface mutator, 0 or 1
                                  (#2022; version 2).                    */
  uint32_t n_noncoh;         /**< Non-coherent looks (consistency).     */
  uint64_t n;                /**< Frame size; must equal engine's n.    */
  uint64_t samples_consumed; /**< Stream offset framed so far.          */
  uint32_t nc_count;     /**< Looks accumulated in the current dump.    */
  uint32_t max_peaks;    /**< List capacity; must equal the engine's.   */
  uint32_t n_twins;      /**< Last dwell's picks that follow.           */
  uint32_t blk_epoch; /**< v3: epochs gathered in the block being built */
  uint32_t rate_hyps; /**< v6: rate hypotheses searched; must equal the
                           engine's -- it sizes the search and changes
                           what a surface means.                       */
  uint32_t zone_all_doppler; /**< DP_CORRELATOR_STATE_VERSION 3:
                                  dp_correlator_set_peak_zone()'s
                                  all_doppler (a mutator, #2022).     */
  double carrier_freq_hz; /**< v8: the carrier (a mutator's value,
                               #2022): the block's raw epochs are
                               ramped at its end by the map, so a
                               restore takes the carrier through
                               dp_correlator_set_carrier_freq_hz()'s
                               rebuild.                            */
  double zone_half_chips; /**< DP_CORRELATOR_STATE_VERSION 3:
                               dp_correlator_set_peak_zone()'s
                               half_chips (a mutator, #2022).      */
  int32_t threads_req; /**< DP_CORRELATOR_STATE_VERSION 4:
                            dp_correlator_set_threads()'s n, the REQUEST
                            (a mutator, #2022), restored through the
                            setter, so the target's grid and cores cap
                            it as they would at the call.          */
  uint32_t _pad;       /**< Zero: the struct's tail, written.       */
} dp_search_extra_t;

/** @brief Where a search flavor's @ref dp_search_extra_t sits in its blob:
 *  after the envelope and the flavor word every correlator blob opens with.
 *  The one offset get_state, the check and the tests read it at. */
#define DP_CORRELATOR_SEARCH_EXTRA_OFF                                       \
  (sizeof (dp_state_hdr_t) + sizeof (uint64_t))

/**
 * @brief dp_correlator_dwell_fill() as it was @p back samples ago; 0 before
 *        the engine's first sample.
 *
 * @param state  The engine.
 * @param back   Samples to look back from the newest one taken, >= 0.
 * @return The fill, as dp_correlator_dwell_fill() gives it.
 */
double dp__correlator_dwell_fill_at (const dp_correlator_state_t *state,
                                     double back);

#endif /* DP_CORRELATOR_PRIVATE_H */
