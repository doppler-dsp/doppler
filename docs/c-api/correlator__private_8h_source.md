

# File correlator\_private.h

[**File List**](files.md) **>** [**correlator**](dir_296d11a08af6c23b555f7cd87cd10cbd.md) **>** [**correlator\_private.h**](correlator__private_8h.md)

[Go to the documentation of this file](correlator__private_8h.md)


```C++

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

static inline size_t
dp_det_peak_list (const float *surf, size_t ny, size_t nx, float gate,
               size_t excl_rows, size_t excl_cols, uint8_t *mask,
               dp_det_peak_t *out, size_t max_peaks);

#define DP_DET_PEAK_BLOCK 256u

static inline size_t
dp_det_peak_blocks (size_t len)
{
  return len / DP_DET_PEAK_BLOCK + (len % DP_DET_PEAK_BLOCK != 0);
}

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

typedef struct
{
  size_t cell;  
  float  value; 
} dp_det_peak_pick_t;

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

static inline void
dp_det_peak_tops (const float *surf, const uint8_t *mask, size_t k0, size_t k1,
               float *tops)
{
  for (size_t b0 = k0; b0 < k1; b0 += DP_DET_PEAK_BLOCK)
    *tops++ = dp_det_peak_block_top (
        surf, mask, b0,
        k1 - b0 < DP_DET_PEAK_BLOCK ? k1 : b0 + DP_DET_PEAK_BLOCK);
}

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

typedef int (*dp_det_frame_step_fn) (void *obj, const float _Complex *frame,
                                  void *result, size_t slot);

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
size_t dp__search_push (dp_correlator_state_t *st, const float _Complex *x,
                        size_t n_in, dp_correlator_hit_t *out,
                        size_t max_out);
void dp__search_plan_threads (dp_correlator_state_t *st, int n);
dp_correlator_state_t *dp__search_create_continuous (
    const uint8_t *code, size_t code_len, double sample_rate, double chip_rate,
    double symbol_rate, double cn0_dbhz, double doppler_uncertainty,
    double pfa, double pd, int noise_mode, size_t code_only_epochs,
    double doppler_rate, const char **why);
void dp__search_warm (dp_correlator_state_t *st);
int dp__search_dwell_ends_in (const dp_correlator_state_t *st, size_t n);
dp_pool_t *dp__search_take_workers (dp_correlator_state_t *st, int *planned);
void dp__search_give_workers (dp_correlator_state_t *st, dp_pool_t *workers,
                              int planned);
void dp__search_reset (dp_correlator_state_t *st);
void dp__search_destroy (dp_correlator_state_t *st);
size_t dp__search_consumed (const dp_correlator_state_t *st);
size_t dp__search_state_bytes (const dp_correlator_state_t *st);
void dp__search_get_state (const dp_correlator_state_t *st, void *blob);
int dp__search_state_check (const dp_correlator_state_t *st,
                            const void *blob);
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

typedef struct
{
  uint16_t has_nc; 
  uint16_t keep_surface;     
  uint32_t n_noncoh;         
  uint64_t n;                
  uint64_t samples_consumed; 
  uint32_t nc_count;     
  uint32_t max_peaks;    
  uint32_t n_twins;      
  uint32_t blk_epoch; 
  uint32_t rate_hyps; 
  uint32_t zone_all_doppler; 
  double carrier_freq_hz; 
  double zone_half_chips; 
  int32_t threads_req; 
  uint32_t _pad;       
} dp_search_extra_t;

#define DP_CORRELATOR_SEARCH_EXTRA_OFF                                       \
  (sizeof (dp_state_hdr_t) + sizeof (uint64_t))

double dp__correlator_dwell_fill_at (const dp_correlator_state_t *state,
                                     double back);

#endif /* DP_CORRELATOR_PRIVATE_H */
```


