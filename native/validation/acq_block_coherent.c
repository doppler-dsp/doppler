/**
 * @file acq_block_coherent.c
 * @brief The block-coherent searcher, measured: what one emitter puts on
 *        the D-row surface in an aligned block and in a straddling one,
 *        the false-alarm rate per block, and the sensitivity the depth buys.
 *
 * The continuous engine now allows a coherent depth inside every window
 * tile, to accommodate waveforms with code-only windows
 * (docs/design/async-dsss-receiver.md §2.3): D epochs per block, D
 * slow-time rows per tile, one Doppler grid of tiles*D bins. This harness
 * measures it through the engine, on the shipped synth
 * (docs/design/async-dsss-receiver-measurements.md §12.7):
 *
 *   floor        one clean emitter in an ALIGNED block -- pure code for the
 *                whole block, the window's interior -- at the operating
 *                point: the surface read back through dp_correlator_surface()
 * (§2.4, the gate's own units) and binned by Doppler-row distance from the
 * peak; the worst cell at another code phase is the floor a second emitter
 * competes with. Expected the transition-free number, about -21 dB. straddle
 * the same emitter in three blocks that are NOT aligned: one data transition
 * mid-block; PRBS data at the symbol rate through the whole block (a block
 * inside the data section); and the window's EDGE mid-block -- half pure code,
 * half data, which is what a block sees when the code-only window opens or
 * closes at no particular chip phase (§5.4). What the maintainer asked to be
 * watched: the emitter's energy leaves its row for the others of its column,
 * and the `conc` probe of §2.4 is the number that separates that splatter from
 * a second emitter. pfa          pure noise, blocks of D = 16, the realized
 * fraction of blocks whose gate fires against the configured pfa -- the CFAR
 * counts every row of every tile, or it does not. sensitivity  realized Pd
 * against C/N0 for D of 1, 16 and the operating point's 150, one look each:
 * the C/N0 at which the depth detects what a single epoch cannot. dilated the
 * aligned block at the specification's Doppler, 20 ppm of a 2.5 GHz
 * (docs/design/async-dsss-receiver.md) carrier (50 kHz), two ways: the synth's
 * own carrier offset with the code standing still, and through the shipped
 * doppler_channel with the chips dilated by the same 20 ppm
 *                -- 100 chips/s, 3.1 chips across a D = 150 block (#1256).
 *                Per depth: the peak against the gate, `conc`, the peak's
 *                width along the code axis, the hand-off's Doppler, and
 *                its chip phase raw and with the half-dwell advance
 *                (#1254); then the depth's realized Pd both ways.
 *   edge         one emitter ON the edge between two tiles, and 68 Hz
 *                inside it, through the channel at 45 and 40 dB-Hz, a
 *                run of decided blocks: how many hand-offs land a whole
 *                tile from the truth (#1270). A tile de-rotates by its
 *                own centre, so both neighbours read an edge emitter at
 *                the same row within 0.03 dB and the pick was the noise's,
 *                half the time; the engine now asks the block at the
 *                row's own frequency (dp_search_resolve_tile_alias). Expected
 *                none, every one within a row.
 *
 * Usage:
 *   validate_acq_block_coherent            full tables
 *   validate_acq_block_coherent --check    the spot checks CTest runs: the
 *                                          aligned floor and the straddles'
 *                                          concentration, pfa within its
 *                                          binomial band of the configured
 *                                          rate (#2218), D = 150
 *                                          detecting at a C/N0 where D = 1
 *                                          does not, and the dilated
 *                                          block's cost against the still
 *                                          one
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/clib_common.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"
#include "doppler/gold/gold_core.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_dsss_test.h"
#include "dp_test.h"
#include "dp_tx_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SF 1023u
#define SPC 2u
#define NX (SF * SPC) /* code_bins = 2046 */
#define SYMBOL_RATE 2700.0
#define W_SYM 450u  /* the code-only window, symbols on the data clock */
#define F_SYM 4950u /* the frame, symbols                               */
#define DU 50000.0  /* +/-50 kHz, the design's starting uncertainty      */
#define RATE 500.0  /* Hz/s, the spec's Doppler rate                     */
#define CARRIER_HZ                                                            \
  2.5e9 /* the specification's carrier: ppm -> Hz, and the chip clock  */
#define SPEC_PPM 20.0   /* 50 kHz, 100 chips/s at 5 Mcps                  */
#define SIZING_CN0 60.0 /* high enough that the sizer picks n_noncoh = 1 */
#define PD 0.9
#define TAU0 777u /* injected code phase, samples                         */
#define TILE 5u   /* injected tile (window hypothesis)                    */
#define NBIN 4    /* row-distance bins: 0 (the zone's edge), 1, 2, >= 3   */

static double
db (double lin)
{
  return 20.0 * log10 (lin > 0.0 ? lin : 1e-30);
}

/* The whole code-only epochs a window holds at any chip phase (§2.1). */
static size_t
code_only_epochs_for (double chip_rate)
{
  double cps = chip_rate / SYMBOL_RATE;
  return (size_t)floor ((double)W_SYM * cps / (double)SF) - 1;
}

typedef enum
{
  BLK_ALIGNED,     /* pure code for the whole block             */
  BLK_FLIP_MID,    /* one data transition, mid-block            */
  BLK_PRBS,        /* PRBS data at the symbol rate, all block   */
  BLK_WINDOW_EDGE, /* the window closes mid-block: code | data  */
  BLK_NOISE        /* no emitter at all                         */
} block_kind_t;

typedef struct
{
  size_t D, tiles, rows, peak_row, peak_col, n_noncoh;
  double peak_stat, gate, conc;
  double max_row_db[NBIN]; /* max off-zone cell per row distance, dB */
  double max_other_db;     /* max at another code phase (|dc| > chip) */
  size_t want_col;         /* where the emitter's code phase lands   */
  int    hit;
} block_t;

/* One engine at chip_rate with the depth its window buys (or a chosen
   code_only_epochs when `epochs` > 0), the surface kept. The caller
   requires ONE_LOOK of it: this harness reads one block per decision. */
static dp_correlator_state_t *
engine_open (const uint8_t *code, double chip_rate, size_t epochs, double pfa)
{
  size_t W = epochs ? epochs : code_only_epochs_for (chip_rate);
  dp_correlator_state_t *a = dp_correlator_create_continuous (
      code, SF, chip_rate * (double)SPC, chip_rate, SYMBOL_RATE, SIZING_CN0,
      DU, pfa, PD, 0, W, epochs ? 0.0 : RATE);
  if (a)
    a->search->keep_surface = 1;
  return a;
}
#define ONE_LOOK(a)                                                           \
  DP_REQUIRE_MSG ((a) && (a)->search->n_noncoh == 1,                          \
                  "the engine is sized to one look (n_noncoh == 1)")

/* One block of the emitter (or of noise), at tile TILE plus `frac` of a
   row, code phase TAU0, at cn0_dbhz (0 = clean), rendered by the shipped
   synth; pushed; the surface read back and binned. */
static int
measure (const uint8_t *code, dp_correlator_state_t *a, block_kind_t kind,
         double frac, double cn0_dbhz, uint32_t seed, block_t *out)
{
  const size_t D = a->search->coherent_bins, tiles = a->search->window_bins;
  const size_t nx = a->search->code_bins;
  /* The surface is read on lag_bins columns (the padded lag grid when the
     period is not 7-smooth), a column nx/lb of a sample; one chip, SPC
     samples, is zc whole columns. */
  const size_t lb   = a->search->lag_bins;
  const long   zc   = (long)(SPC * lb / nx);
  const size_t rows = a->search->n_surf / lb;
  const double fs   = a->search->fs;
  const double cps  = a->search->chip_rate / SYMBOL_RATE;
  /* Tile TILE's own frequency plus a fraction of a ROW: the fold the
     engine reports rows on. */
  const long   r      = dp_fftfreq_index (TILE, tiles);
  const double f_norm = ((double)r + frac / (double)D) / (double)nx;
  const double snr_fs
      = cn0_dbhz > 0.0 ? cn0_dbhz - 10.0 * log10 (fs) : DP_WFM_SYNTH_SNR_CLEAN;
  dp_wfm_synth_state_t *syn
      = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, fs, f_norm * fs, snr_fs, 1,
                             seed, (int)SPC, 7, 0, 0, 0.0);
  static const uint8_t two_bits[2] = { 0, 1 };
  int                  rc          = -1;
  size_t               discard     = TAU0; /* samples before the block */
  switch (kind)
    {
    case BLK_ALIGNED:
    case BLK_NOISE:
      rc = dp_wfm_synth_set_dsss_cont (syn, code, SF, (double)SF,
                                       DP_WFM_DSSS_DATA_NONE, NULL, 0);
      break;
    case BLK_FLIP_MID:
      /* a "symbol" of half a block, bits {0,1}: one flip, mid-block. A
         pattern is sent once (doppler#1718), so it is tiled to every symbol
         the TAU0 + block render touches (a symbol is D*nx/2 samples) and the
         render below checks it never ran dry. */
      {
        const size_t sym = D * nx / 2u;
        const size_t nb  = (TAU0 + D * nx + sym - 1u) / sym + 1u;
        uint8_t     *fl  = dp_tx_bits_for_run (two_bits, 2, nb);
        rc = fl ? dp_wfm_synth_set_dsss_cont (syn, code, SF,
                                              (double)(D * SF) / 2.0,
                                              DP_WFM_DSSS_DATA_BITS, fl, nb)
                : -1;
        free (fl);
      }
      break;
    case BLK_PRBS:
      rc = dp_wfm_synth_set_dsss_cont (syn, code, SF, cps,
                                       DP_WFM_DSSS_DATA_PRBS, NULL, 0);
      break;
    case BLK_WINDOW_EDGE:
      /* the real frame: the window closes at symbol W_SYM; start the
         block D/2 epochs before that edge */
      rc = dp_wfm_synth_set_dsss_cont (syn, code, SF, cps,
                                       DP_WFM_DSSS_DATA_PRBS, NULL, 0);
      if (rc == 0)
        rc = dp_wfm_synth_set_dsss_window (syn, W_SYM, F_SYM);
      {
        double edge_chip = (double)W_SYM * cps;
        double start     = edge_chip - (double)(D / 2) * (double)SF;
        discard          = (size_t)floor (start) * SPC + TAU0;
      }
      break;
    }
  DP_REQUIRE_MSG (syn && rc == 0, "the synth takes the block's waveform");
  const size_t   blk = D * nx;
  float complex *raw = dp_xmalloc ((discard + blk) * sizeof *raw);
  if (kind == BLK_NOISE)
    dp_wfm_synth_noise_steps (syn, raw, discard + blk);
  else
    dp_wfm_synth_steps (syn, raw, discard + blk);
  DP_CHECK_MSG (!dp_wfm_synth_data_ended (syn),
                "the block's data covered the render");
  dp_correlator_hit_t hit[4];
  dp_correlator_reset (a);
  size_t nh = dp_correlator_push (a, raw + discard, blk, hit, 4);
  float *s  = dp_xmalloc (a->search->n_surf * sizeof *s);
  DP_REQUIRE_MSG (dp_correlator_surface (a, s, a->search->n_surf)
                      == a->search->n_surf,
                  "the surface tap reads the decided block");
  out->D         = D;
  out->tiles     = tiles;
  out->rows      = rows;
  out->n_noncoh  = a->search->n_noncoh;
  out->peak_row  = a->peak_row; /* native */
  out->peak_col  = a->peak_col;
  out->peak_stat = a->test_stat;
  out->gate      = a->threshold;
  out->conc      = a->search->peak_conc;
  out->hit       = nh > 0;
  /* The code phase the engine reports for a block that starts `discard`
     samples into the code: the hand-off's mapping, inverted. */
  out->want_col = (size_t)lround ((double)((nx - discard % nx) % nx)
                                  * (double)lb / (double)nx)
                  % lb;
  /* Bin every cell outside the exclusion zone by its Doppler-row distance
     from the peak -- native rows, circular on the one folded grid -- and
     keep the worst cell at another code phase. */
  const size_t prow
      = a->peak_row * a->search->interp; /* surface row of the peak */
  double mx[NBIN] = { 0 }, mx_other = 0.0;
  for (size_t k = 0; k < a->search->n_surf; k++)
    {
      size_t row = k / lb, col = k % lb;
      size_t dr = row > prow ? row - prow : prow - row;
      if (dr > rows - dr)
        dr = rows - dr;
      double drn = (double)dr / (double)a->search->interp; /* native rows */
      long   dc  = (long)col - (long)out->peak_col;
      if (dc < 0)
        dc = -dc;
      if ((size_t)dc > lb / 2)
        dc = (long)lb - dc;
      if (drn <= 1.0 && dc <= zc)
        continue; /* the zone: the emitter's own main lobe */
      int b = drn >= 3.0 ? 3 : (int)floor (drn);
      if (s[k] > mx[b])
        mx[b] = s[k];
      if (dc > zc && s[k] > mx_other)
        mx_other = s[k];
    }
  for (int b = 0; b < NBIN; b++)
    out->max_row_db[b] = db (mx[b] / out->peak_stat);
  out->max_other_db = db (mx_other / out->peak_stat);
  free (s);
  free (raw);
  dp_wfm_synth_destroy (syn);
  return 0;
}

typedef struct
{
  size_t D;
  int    hit;
  double peak_stat, gate, conc;
  double width_chips;    /* columns within 3 dB of the peak, in chips   */
  double doppler_hz_est; /* the hand-off's Doppler                      */
  double chip_raw;       /* the hand-off's phase, no carrier            */
  double chip_adv;       /* the same with the half-dwell advance        */
} dil_t;

/* One ALIGNED block of a clean emitter at the specification's Doppler, two
   ways: the synth's own carrier offset with the code standing still (`dilate`
   0), or the synth at baseband through the shipped channel at `ppm` of the
   carrier, the chips dilated with it (`dilate` 1). Noise, when cn0_dbhz >
   0, from the shipped awgn after the channel, as a receiver sees it. */
static int
measure_dilated (const uint8_t *code, dp_correlator_state_t *a, double ppm,
                 int dilate, int comp, double cn0_dbhz, uint32_t seed,
                 dil_t *out)
{
  /* `comp`: the engine told the carrier, so every tile carries its own
     code-rate hypothesis and the hand-off its half-dwell advance. */
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, comp ? CARRIER_HZ : 0.0)
              == DP_OK);
  const size_t D = a->search->coherent_bins, nx = a->search->code_bins;
  const double fs           = a->search->fs;
  const double f            = ppm * 1e-6 * CARRIER_HZ;
  dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
      DP_WFM_SYNTH_DSSS, fs, dilate ? 0.0 : f, DP_WFM_SYNTH_SNR_CLEAN, 1, seed,
      (int)SPC, 7, 0, 0, 0.0);
  DP_REQUIRE_MSG (syn
                      && dp_wfm_synth_set_dsss_cont (syn, code, SF, (double)SF,
                                                     DP_WFM_DSSS_DATA_NONE,
                                                     NULL, 0)
                             == 0,
                  "the synth takes the aligned block");
  const size_t   discard = TAU0, blk = D * nx, need = discard + blk;
  float complex *raw = dp_xmalloc ((need + 8192) * sizeof *raw);
  if (dilate)
    {
      dp_doppler_channel_state_t *ch
          = dp_doppler_channel_create (fs, CARRIER_HZ, ppm, 0.0);
      DP_REQUIRE_MSG (ch != NULL, "the channel opens");
      const size_t   chunk = 8192,
                     cap   = dp_doppler_channel_execute_max_out (ch, chunk);
      float complex *in    = dp_xmalloc (chunk * sizeof *in);
      float complex *tmp   = dp_xmalloc (cap * sizeof *tmp);
      size_t         have  = 0;
      while (have < need)
        {
          dp_wfm_synth_steps (syn, in, chunk);
          size_t n = dp_doppler_channel_execute (ch, in, chunk, tmp, cap);
          if (have + n > need + 8192)
            n = need + 8192 - have;
          memcpy (raw + have, tmp, n * sizeof *tmp);
          have += n;
        }
      free (tmp);
      free (in);
      dp_doppler_channel_destroy (ch);
    }
  else
    dp_wfm_synth_steps (syn, raw, need);
  if (cn0_dbhz > 0.0)
    {
      dp_awgn_state_t *g = dp_awgn_create (
          seed * 7919u + 1u, dp_awgn_amplitude_for_snr (
                                 (float)(cn0_dbhz - 10.0 * log10 (fs)), 1.0f));
      float complex *nz = dp_xmalloc (blk * sizeof *nz);
      dp_awgn_generate (g, blk, nz, blk);
      for (size_t i = 0; i < blk; i++)
        raw[discard + i] += nz[i];
      free (nz);
      dp_awgn_destroy (g);
    }
  dp_correlator_hit_t hit[4];
  dp_correlator_reset (a);
  size_t nh = dp_correlator_push (a, raw + discard, blk, hit, 4);
  float *s  = dp_xmalloc (a->search->n_surf * sizeof *s);
  DP_REQUIRE_MSG (dp_correlator_surface (a, s, a->search->n_surf)
                      == a->search->n_surf,
                  "the surface tap reads the decided block");
  out->D         = D;
  out->hit       = nh > 0;
  out->peak_stat = a->test_stat;
  out->gate      = a->threshold;
  out->conc      = a->search->peak_conc;
  /* The peak's width along the code axis: columns of the peak's own
     surface row within 3 dB of it, circular. */
  const size_t prow = a->peak_row * a->search->interp;
  const size_t lb   = a->search->lag_bins; /* the surface's columns */
  size_t       wide = 0;
  for (size_t c = 0; c < lb; c++)
    if (s[prow * lb + c] >= 0.7071 * s[prow * lb + a->peak_col])
      wide++;
  /* columns are nx/lb of a sample each */
  out->width_chips = (double)wide * (double)nx / (double)lb / (double)SPC;
  /* The hand-off, without and with the carrier (the half-dwell advance
     of #1254 -- for one look of D epochs, D * SF / 2 of the drift). The
     hit is the engine's own; when the gate did not fire, its peak. */
  dp_correlator_hit_t h = nh > 0 ? hit[0]
                                 : (dp_correlator_hit_t){ .row = a->peak_row,
                                                          .col = a->peak_col };
  dp_correlator_handoff_t ho;
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, 0.0) == DP_OK);
  dp_correlator_build_handoff (a, &h, SF, &ho);
  out->doppler_hz_est = ho.doppler_hz_est;
  out->chip_raw       = ho.chip_phase;
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, CARRIER_HZ) == DP_OK);
  dp_correlator_build_handoff (a, &h, SF, &ho);
  out->chip_adv = ho.chip_phase;
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, 0.0) == DP_OK);
  free (s);
  free (raw);
  dp_wfm_synth_destroy (syn);
  return 0;
}

/* A run of `blocks` decided blocks of one emitter at `hz` through the
   channel (its chips dilated by hz/carrier), the carrier told, awgn at
   cn0_dbhz: how many of the engine's hand-offs are more than half a tile
   from the truth, and the worst |error| of the rest, Hz. One look per
   block (ONE_LOOK), so a decision per block. */
static int
measure_edge (const uint8_t *code, dp_correlator_state_t *a, double hz,
              double cn0_dbhz, uint32_t seed, int blocks, int *n_hits,
              int *n_off, double *worst_hz)
{
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, CARRIER_HZ) == DP_OK);
  const size_t D = a->search->coherent_bins, nx = a->search->code_bins;
  const double fs = a->search->fs, span = fs / (double)nx;
  const double ppm          = hz / CARRIER_HZ * 1e6;
  dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
      DP_WFM_SYNTH_DSSS, fs, 0.0, DP_WFM_SYNTH_SNR_CLEAN, 1, seed, (int)SPC, 7,
      0, 0, 0.0);
  DP_REQUIRE_MSG (syn
                      && dp_wfm_synth_set_dsss_cont (syn, code, SF, (double)SF,
                                                     DP_WFM_DSSS_DATA_NONE,
                                                     NULL, 0)
                             == 0,
                  "the synth takes the edge emitter");
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create (fs, CARRIER_HZ, ppm, 0.0);
  DP_REQUIRE_MSG (ch != NULL, "the channel opens");
  dp_awgn_state_t *g = dp_awgn_create (
      seed * 7919u + 1u,
      dp_awgn_amplitude_for_snr ((float)(cn0_dbhz - 10.0 * log10 (fs)), 1.0f));
  const size_t        cap = dp_doppler_channel_execute_max_out (ch, nx);
  float complex      *in  = dp_xmalloc (nx * sizeof *in);
  float complex      *tmp = dp_xmalloc (cap * sizeof *tmp);
  float complex      *nz  = dp_xmalloc (cap * sizeof *nz);
  dp_correlator_hit_t hit[4];
  dp_correlator_reset (a);
  *n_hits = *n_off = 0;
  *worst_hz        = 0.0;
  for (size_t e = 0; e < (size_t)blocks * D; e++)
    {
      dp_wfm_synth_steps (syn, in, nx);
      size_t n = dp_doppler_channel_execute (ch, in, nx, tmp, cap);
      dp_awgn_generate (g, n, nz, cap);
      for (size_t i = 0; i < n; i++)
        tmp[i] += nz[i];
      size_t nh = dp_correlator_push (a, tmp, n, hit, 4);
      for (size_t h = 0; h < nh; h++)
        {
          dp_correlator_handoff_t ho;
          dp_correlator_build_handoff (a, &hit[h], SF, &ho);
          const double err = fabs (ho.doppler_hz_est - hz);
          (*n_hits)++;
          if (err > 0.5 * span)
            (*n_off)++;
          else if (err > *worst_hz)
            *worst_hz = err;
        }
    }
  free (nz);
  free (tmp);
  free (in);
  dp_awgn_destroy (g);
  dp_doppler_channel_destroy (ch);
  dp_wfm_synth_destroy (syn);
  DP_REQUIRE (dp_correlator_set_carrier_freq_hz (a, 0.0) == DP_OK);
  return 0;
}

static const char *
kind_name (block_kind_t k)
{
  static const char *const names[] = {
    [BLK_ALIGNED]     = "aligned (pure code)",
    [BLK_FLIP_MID]    = "one transition mid-block",
    [BLK_PRBS]        = "PRBS data, whole block",
    [BLK_WINDOW_EDGE] = "window edge mid-block",
    [BLK_NOISE]       = "noise",
  };
  return names[k];
}

int
main (int argc, char **argv)
{
  int     check = (argc > 1 && strcmp (argv[1], "--check") == 0);
  uint8_t code[SF];
  dp_dsss_gold_1023 (code);

  /* ── the floor, and the straddles: one clean emitter per block ────── */
  const double rates[2] = { 5.0e6, 2.0e6 };
  block_t      aligned[2];
  for (int i = 0; i < (check ? 1 : 2); i++)
    {
      dp_correlator_state_t *a = engine_open (code, rates[i], 0, 1e-3);
      ONE_LOOK (a);
      printf ("\n%.0f Mcps: %zu tiles x D = %zu rows (%zu whole code-only "
              "epochs, rate %.0f Hz/s), %.1f Hz per row, %zu surface rows\n",
              rates[i] / 1e6, a->search->window_bins, a->search->coherent_bins,
              a->search->code_only_epochs, RATE, a->search->doppler_res_hz,
              a->search->n_surf / a->search->lag_bins);
      printf ("  %-26s %-9s %-8s %-6s %-6s %-6s %-6s %-6s %-6s\n", "block",
              "peak/gate", "conc", "row0", "row1", "row2", "row3+", "other",
              "col");
      for (int kd = BLK_ALIGNED; kd <= BLK_WINDOW_EDGE; kd++)
        {
          block_t b;
          DP_REQUIRE (measure (code, a, (block_kind_t)kd, 0.25, 0.0, 11u, &b)
                      == 0);
          if (kd == BLK_ALIGNED)
            aligned[i] = b;
          printf ("  %-26s %5.1f/%-4.1f %-8.2f %-6.1f %-6.1f %-6.1f %-6.1f "
                  "%-6.1f %zu\n",
                  kind_name ((block_kind_t)kd), b.peak_stat, b.gate, b.conc,
                  b.max_row_db[0], b.max_row_db[1], b.max_row_db[2],
                  b.max_row_db[3], b.max_other_db, b.peak_col);
          if (check)
            {
              DP_CHECK (b.hit);
              DP_CHECK_MSG (b.peak_col == b.want_col,
                            "the peak is at the emitter's code phase");
              if (kd == BLK_ALIGNED)
                {
                  DP_CHECK_MSG (b.max_other_db < -18.0,
                                "an aligned block's floor at another code "
                                "phase is the transition-free number");
                  DP_CHECK_MSG (b.conc > 0.8, "an aligned block: one lobe");
                }
              else
                {
                  DP_CHECK_MSG (b.conc < aligned[i].conc,
                                "a straddling block reads less concentrated");
                  DP_CHECK_MSG (b.peak_stat < aligned[i].peak_stat,
                                "and weaker");
                }
            }
        }
      dp_correlator_destroy (a);
    }
  printf ("  (dB below the peak, cells outside the exclusion zone, by "
          "Doppler-row distance; `other` = at another code phase)\n");

  /* ── pfa per block: pure noise at D = 16 ───────────────────────────── */
  {
    const double           pfa    = check ? 0.2 : 0.1;
    const int              blocks = check ? 400 : 300;
    dp_correlator_state_t *a      = engine_open (code, 5.0e6, 31, pfa);
    ONE_LOOK (a);
    int fired = 0;
    for (int t = 0; t < blocks; t++)
      {
        block_t b;
        DP_REQUIRE (
            measure (code, a, BLK_NOISE, 0.0, 45.0, 1000u + (uint32_t)t, &b)
            == 0);
        fired += b.hit;
      }
    /* The slow-time axis is interpolated `interp`-fold and the maximum runs
       over the interpolated surface, so the gate is priced over every row
       of it, in every tile (search_band_cells, doppler#2218). The realized
       rate is the configured one, and that is what is held. Priced over
       the native rows instead it fired about a third of the blocks at
       0.20 (measured 37 of 100, and 127 of these 400 with the native count
       put back), and this check DETECTS that rather than pinning one draw:
       400 blocks put it past the band's edge (80 +- 24) by about 2.5 of
       its own sigma at the measured rate, an escape of well under 1%. At 100
       blocks the band was 8..32, and a native-priced draw landed inside it a
       quarter to half of the time. The exact guard is the cell count, pinned
       to the band mask in test_correlator_search.c. */
    const double expect = pfa;
    double       sd     = sqrt (expect * (1.0 - expect) * blocks);
    printf ("\npfa per block, D = %zu, %zu tiles, interp %zu, configured "
            "%.2f: %d of %d blocks fired (expected %.0f +- %.0f, the "
            "configured rate)\n",
            a->search->coherent_bins, a->search->window_bins,
            a->search->interp, pfa, fired, blocks, expect * blocks, sd);
    if (check)
      DP_CHECK_MSG (fabs ((double)fired - expect * blocks) <= 3.0 * sd,
                    "the realized pfa is the configured one: the gate is "
                    "priced over every interpolated row of every tile "
                    "(#2218)");
    dp_correlator_destroy (a);
  }

  /* ── sensitivity: realized Pd against C/N0, per depth ──────────────── */
  {
    const size_t epochs[3] = { 1, 31, 0 }; /* D = 1, 16, the window's 150 */
    const double cn0s[4]   = { 30.0, 34.0, 38.0, 42.0 };
    const int    trials    = check ? 3 : 20;
    printf ("\nsensitivity at 5 Mcps, one look, realized Pd over %d trials"
            " (mean peak/gate):\n  %-6s",
            trials, "D");
    for (int c = 0; c < 4; c++)
      printf ("   %5.0f dB-Hz", cn0s[c]);
    printf ("\n");
    double       pd_d1_chk = -1.0, pd_dwin_chk = -1.0;
    const double chk_cn0 = 38.0; /* measured at D = 154: 2.7x the gate,
                                    D = 1 at 0.8x -- robust both ways; the
                                    7-smooth 150 costs 0.1 dB of it */
    for (int e = 0; e < 3; e++)
      {
        dp_correlator_state_t *a = engine_open (code, 5.0e6, epochs[e], 1e-3);
        ONE_LOOK (a);
        printf ("  %-6zu", a->search->coherent_bins);
        for (int c = 0; c < (check ? 2 : 4); c++)
          {
            const double cn0 = check ? chk_cn0 : cn0s[c];
            if (check && c == 1)
              break;
            int    hits = 0;
            double marg = 0.0;
            for (int t = 0; t < trials; t++)
              {
                block_t b;
                DP_REQUIRE (measure (code, a, BLK_ALIGNED, 0.25, cn0,
                                     5000u + (uint32_t)(100 * c + t), &b)
                            == 0);
                hits += b.hit;
                marg += b.peak_stat / b.gate;
              }
            double pd = (double)hits / trials;
            printf ("   %4.2f (%4.1f)", pd, marg / trials);
            if (a->search->coherent_bins == 1 && cn0 == chk_cn0)
              pd_d1_chk = pd;
            if (epochs[e] == 0 && cn0 == chk_cn0)
              pd_dwin_chk = pd;
          }
        printf ("\n");
        dp_correlator_destroy (a);
      }
    if (check)
      {
        DP_CHECK_MSG (pd_dwin_chk == 1.0,
                      "at 38 dB-Hz the window's depth detects every block");
        DP_CHECK_MSG (pd_d1_chk == 0.0, "and a single epoch detects none");
      }
  }
  /* ── the dilated block: the specification's 20 ppm through the channel
   * (#1256) ── */
  {
    const size_t epochs[3] = { 1, 31, 0 }; /* D = 1, 16, the window's 150 */
    printf ("\nSPEC's Doppler at 5 Mcps: %.0f ppm of %.1f GHz = %.0f Hz, "
            "%.0f chips/s; one aligned block, clean, the code standing "
            "still (the synth's offset) or dilated through the channel:\n",
            SPEC_PPM, CARRIER_HZ / 1e9, SPEC_PPM * 1e-6 * CARRIER_HZ,
            SPEC_PPM * 1e-6 * 5.0e6);
    printf ("  %-5s %-9s %-11s %-6s %-11s %-10s %-9s %-9s %s\n", "D", "code",
            "peak/gate", "conc", "width chip", "dopp Hz", "chip raw",
            "chip adv", "drift/block");
    dil_t                    still[3], dil[3], cmp[3];
    static const char *const way[3]
        = { "still", "dilated", "dilated+c" }; /* +c: the carrier told */
    for (int e = 0; e < 3; e++)
      {
        dp_correlator_state_t *a = engine_open (code, 5.0e6, epochs[e], 1e-3);
        ONE_LOOK (a);
        DP_REQUIRE (
            measure_dilated (code, a, SPEC_PPM, 0, 0, 0.0, 11u, &still[e])
            == 0);
        DP_REQUIRE (
            measure_dilated (code, a, SPEC_PPM, 1, 0, 0.0, 11u, &dil[e]) == 0);
        DP_REQUIRE (
            measure_dilated (code, a, SPEC_PPM, 1, 1, 0.0, 11u, &cmp[e]) == 0);
        for (int w = 0; w < 3; w++)
          {
            const dil_t *b = w == 0 ? &still[e] : w == 1 ? &dil[e] : &cmp[e];
            printf ("  %-5zu %-9s %6.0f/%-4.1f %-6.2f %-11.1f %-10.0f "
                    "%-9.2f %-9.2f %.2f\n",
                    b->D, way[w], b->peak_stat, b->gate, b->conc,
                    b->width_chips, b->doppler_hz_est, b->chip_raw,
                    b->chip_adv,
                    w ? SPEC_PPM * 1e-6 * (double)b->D * (double)SF : 0.0);
          }
        dp_correlator_destroy (a);
      }
    printf ("  (peak/gate in the gate's units; chip phases are the "
            "hand-off's, at the block's end: the still block's is the "
            "truth, the dilated block's truth is that plus the channel's "
            "delay plus a whole block's drift)\n");

    /* The told carrier's recovery is position-independent only across a
       row: the still block's peak moves 1.5 dB with where the carrier sits
       on the Doppler grid (half-row period, interp 2), the compensated
       block's 0.5 dB, so their ratio at one carrier is a statement about
       that carrier's grid position. Measured across one row, eight
       carriers: the worst ratio and the ratio of the row's means. */
    double rec_worst = 0.0, rec_mean = 0.0;
    {
      dp_correlator_state_t *ar = engine_open (code, 5.0e6, 0, 1e-3);
      ONE_LOOK (ar);
      const double row   = ar->search->doppler_res_hz;
      double       sum_s = 0.0, sum_c = 0.0;
      printf ("\nThe told carrier across one row at D = %zu (%.1f Hz), from "
              "50 kHz:\n  %-9s %-7s %-7s %s\n",
              ar->search->coherent_bins, row, "offset", "still", "comp", "dB");
      for (int k = 0; k < 8; k++)
        {
          const double ppm
              = SPEC_PPM + (double)k * (row / 8.0) / (CARRIER_HZ * 1e-6);
          dil_t s0, c0;
          DP_REQUIRE (measure_dilated (code, ar, ppm, 0, 0, 0.0, 11u, &s0)
                      == 0);
          DP_REQUIRE (measure_dilated (code, ar, ppm, 1, 1, 0.0, 11u, &c0)
                      == 0);
          const double r = db (c0.peak_stat / s0.peak_stat);
          printf ("  %-9.2f %-7.0f %-7.0f %.2f\n", (double)k * row / 8.0,
                  s0.peak_stat, c0.peak_stat, r);
          rec_worst = k == 0 || r < rec_worst ? r : rec_worst;
          sum_s += s0.peak_stat;
          sum_c += c0.peak_stat;
        }
      rec_mean = db (sum_c / sum_s);
      printf ("  worst %.2f dB, the row's means %.2f dB\n", rec_worst,
              rec_mean);
      dp_correlator_destroy (ar);
    }

    /* The depth's sensitivity both ways: realized Pd at D = 150. */
    const double           cn0s[3] = { 34.0, 38.0, 42.0 };
    const int              trials  = check ? 5 : 20;
    dp_correlator_state_t *a       = engine_open (code, 5.0e6, 0, 1e-3);
    ONE_LOOK (a);
    printf ("\nD = %zu, one look, realized Pd over %d trials (mean "
            "peak/gate):\n  %-9s",
            a->search->coherent_bins, trials, "code");
    for (int c = 0; c < 3; c++)
      printf ("   %5.0f dB-Hz", cn0s[c]);
    printf ("\n");
    double pd_chk[3] = { -1.0, -1.0, -1.0 };
    for (int w = 0; w < 3; w++)
      {
        printf ("  %-9s", way[w]);
        for (int c = 0; c < (check ? 2 : 3); c++)
          {
            int    hits = 0;
            double marg = 0.0;
            for (int t = 0; t < trials; t++)
              {
                dil_t b;
                DP_REQUIRE (
                    measure_dilated (code, a, SPEC_PPM, w > 0, w > 1, cn0s[c],
                                     7000u + (uint32_t)(100 * c + t), &b)
                    == 0);
                hits += b.hit;
                marg += b.peak_stat / b.gate;
              }
            printf ("   %4.2f (%4.1f)", (double)hits / trials, marg / trials);
            if (c == 0)
              pd_chk[w] = (double)hits / trials;
          }
        printf ("\n");
      }
    dp_correlator_destroy (a);
    if (check)
      {
        /* Pinned where the measurement put them (design §12.12): the
           uncompensated block's loss is the defect the section exists to
           see, the compensated one's recovery is the claim. */
        DP_CHECK_MSG (still[2].hit && cmp[2].hit,
                      "the aligned block at 50 kHz is seen still and "
                      "dilated with the carrier told");
        DP_CHECK_MSG (db (dil[2].peak_stat / still[2].peak_stat) < -10.0,
                      "told nothing, the D = 150 block smears 3 chips and "
                      "loses over 10 dB");
        /* Measured across a row at D = 150: worst -4.43 dB, means -3.26
           (1.4 of it the channel's own resampler); a lost compensation is
           the 10 dB above. At D = 154 the one carrier read 3.0 because it
           fell between rows, which is why this is not pinned at one. */
        DP_CHECK_MSG (rec_worst > -5.0,
                      "told the carrier, it is within 5 dB of the still "
                      "block wherever the carrier sits on a row");
        DP_CHECK_MSG (rec_mean > -3.5, "and within 3.5 dB on the row's means");
        DP_CHECK_MSG (cmp[2].width_chips <= 1.0 && dil[2].width_chips >= 2.0,
                      "and its peak is a chip wide, not three");
        /* The hand-off: the block's end is the D = 1 block's phase (its
           own start, to a hundredth of a chip) plus a whole block's drift;
           the searcher's cell is half a chip. */
        double truth_end = dil[0].chip_raw
                           + SPEC_PPM * 1e-6 * (double)cmp[2].D * (double)SF;
        DP_CHECK_MSG (fabs (cmp[2].chip_adv - truth_end) <= 0.5,
                      "the advanced seed is the phase at the block's end "
                      "within the searcher's cell");
        DP_CHECK_MSG (pd_chk[0] == 1.0 && pd_chk[1] == 0.0 && pd_chk[2] == 1.0,
                      "at 34 dB-Hz the depth detects every still block, "
                      "no dilated one told nothing, every one told the "
                      "carrier");
      }
  }
  /* ── the tile edge (#1270): the pick asked at the row's frequency ── */
  {
    dp_correlator_state_t *a = engine_open (code, 5.0e6, 0, 1e-3);
    ONE_LOOK (a);
    const double span    = a->search->fs / (double)a->search->code_bins;
    const double hzs[2]  = { 2.5 * span, 2.5 * span + 68.0 };
    const double cn0s[2] = { 45.0, 40.0 };
    const int    blocks  = check ? 20 : 60;
    printf ("\nThe tile edge at D = %zu, tiles %.0f Hz apart, %d decided "
            "blocks each, the carrier told: hand-offs a whole tile from the "
            "truth, and the worst error of the rest\n  %-14s",
            a->search->coherent_bins, span, blocks, "emitter");
    for (int c = 0; c < 2; c++)
      printf ("   %5.0f dB-Hz", cn0s[c]);
    printf ("\n");
    int off_total = 0, hits_total = 0;
    for (int f = 0; f < 2; f++)
      {
        printf ("  %-14s", f ? "68 Hz inside" : "on the edge");
        for (int c = 0; c < (check ? 1 : 2); c++)
          {
            int    nh, off;
            double worst;
            DP_REQUIRE (measure_edge (code, a, hzs[f], cn0s[c],
                                      9000u + (uint32_t)(10 * f + c), blocks,
                                      &nh, &off, &worst)
                        == 0);
            printf ("   %2d/%2d, %3.0f Hz", off, nh, worst);
            off_total += off;
            hits_total += nh;
          }
        printf ("\n");
      }
    dp_correlator_destroy (a);
    if (check)
      DP_CHECK_MSG (hits_total >= 2 * blocks - 2 && off_total == 0,
                    "an emitter on a tile's edge is handed off in its own "
                    "tile on every decided block");
  }
  if (check)
    DP_TEST_END ("validate_acq_block_coherent");
  return 0;
}
