/*
 * cellular_core.c -- LTE and NR downlink carriers as layouts over Ofdm, and
 * 3GPP's pseudo-random sequence (cellular_core.h; docs/design/cellular.md).
 */
#include "doppler/cellular/cellular_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/wfm/wfm_dsp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ── The 3GPP pseudo-random sequence ──────────────────────────────────── */

/* The 3GPP registers in gold's convention (cellular_core.h): x(n) at bit 30,
   x(n + k) at bit 30 - k, feedback x(n + 31) entering at bit 0. */
#define GOLD3GPP_LEN 31u
#define GOLD3GPP_TAPS_A ((1u << 30) | (1u << 27)) /* x1: n, n + 3 */
#define GOLD3GPP_TAPS_B ((1u << 30) | (1u << 29) | (1u << 28) | (1u << 27))
#define GOLD3GPP_SEED_A (1u << 30) /* x1(0) = 1, the rest 0 */

dp_gold_state_t *
dp_cellular_gold_create (uint32_t c_init)
{
  if (c_init >> GOLD3GPP_LEN)
    return NULL;
  /* x2(i) is bit i of c_init and belongs at bit 30 - i. */
  uint64_t seed_b = 0;
  for (uint32_t i = 0; i < GOLD3GPP_LEN; i++)
    seed_b |= (uint64_t)((c_init >> i) & 1u) << (GOLD3GPP_LEN - 1u - i);
  /* create() refuses a zero seed (gold_core.h), which c_init = 0 gives:
     create with x1's seed in both registers, then load x2's own. */
  dp_gold_state_t *g
      = dp_gold_create (GOLD3GPP_TAPS_A, GOLD3GPP_SEED_A, GOLD3GPP_TAPS_B,
                        GOLD3GPP_SEED_A, GOLD3GPP_LEN);
  if (!g)
    return NULL;
  g->seed_b = seed_b;
  g->reg_b  = seed_b;
  for (uint32_t n = 0; n < DP_CELLULAR_GOLD_NC; n++)
    (void)dp_gold_step (g);
  g->seed_a = g->reg_a;
  g->seed_b = g->reg_b;
  return g;
}

size_t
dp_cellular_rs_sequence (uint32_t c_init, float _Complex *out, size_t n)
{
  dp_gold_state_t *g = dp_cellular_gold_create (c_init);
  if (!g)
    return 0;
  const float a = (float)M_SQRT1_2;
  for (size_t m = 0; m < n; m++)
    {
      const float re = dp_gold_step (g) ? -a : a;
      const float im = dp_gold_step (g) ? -a : a;
      out[m]         = re + im * I;
    }
  dp_gold_destroy (g);
  return n;
}

/* ── The modulation mapper (TS 38.211 5.1) ────────────────────────────── */

/* One axis's level from its bits, sign first: k bits give
   (1 - 2 s) A_k(m1 ..), A_1 = 1 and A_k = 2^(k-1) - (1 - 2 m1) A_(k-1)(m2 ..),
   which is 38.211 5.1's nesting written once for every order. */
static float
axis_level (const uint8_t *b, unsigned k)
{
  float a = 1.0f;
  for (unsigned j = k - 1u; j >= 1u; j--)
    a = (float)(1u << (k - j)) - (b[j] ? -1.0f : 1.0f) * a;
  return b[0] ? -a : a;
}

/* A group of q = 2k bits, b0 first: I from b0 b2 .., Q from b1 b3 ..,
   scaled to unit average power (2, 10, 42, 170 for k = 1 .. 4). */
static float _Complex map_point (const uint8_t *b, unsigned q)
{
  static const float norm[5]
      = { 0.0f, 0.70710678f, 0.31622777f, 0.15430335f, 0.07669650f };
  const unsigned k = q / 2u;
  uint8_t        bi[4], bq[4];
  for (unsigned j = 0; j < k; j++)
    {
      bi[j] = b[2u * j];
      bq[j] = b[2u * j + 1u];
    }
  return norm[k] * (axis_level (bi, k) + axis_level (bq, k) * I);
}

/* ── The layout ───────────────────────────────────────────────────────── */

/* A grid of kinds and fixed values while the layout is built, symbol-major
   by ascending subcarrier index i (0 .. n_occ - 1). */
typedef struct
{
  uint8_t        *kind;
  float _Complex *val;
  uint32_t        n_occ;
} grid_t;

static void
put (grid_t *g, uint32_t l, uint32_t i, uint8_t kind, float _Complex v)
{
  const size_t at = (size_t)l * g->n_occ + i;
  g->kind[at]     = kind;
  g->val[at]      = v;
}

/* The subcarrier Ofdm takes for occupied index i: LTE skips DC (36.211
   6.12), NR occupies it (38.211 5.3.1). */
static int32_t
subcarrier (int standard, uint32_t n_occ, uint32_t i)
{
  const int32_t half = (int32_t)(n_occ / 2u), k = (int32_t)i - half;
  return (standard == DP_CELLULAR_LTE && k >= 0) ? k + 1 : k;
}

static void
lte_grid (grid_t *g, uint32_t n_rb, uint32_t cell_id, uint32_t cs)
{
  const uint32_t n_occ = g->n_occ, c = n_occ / 2u; /* i = c is +1 */
  const uint32_t vshift = cell_id % 6u;
  /* Stand-ins: the control region, then PBCH (slot 1, symbols 0..3, the
     central 72) and SSS (symbol 5 of slots 0 and 10, the central 62, with
     5 reserved elements a side: TS 36.211 6.11.2.2). */
  for (uint32_t sf = 0; sf < 10u; sf++)
    for (uint32_t l = 0; l < cs; l++)
      for (uint32_t i = 0; i < n_occ; i++)
        put (g, 14u * sf + l, i, DP_CELLULAR_RE_STANDIN, 0.0f);
  for (uint32_t l = 7u; l < 11u; l++)
    for (uint32_t i = c - 36u; i < c + 36u; i++)
      put (g, l, i, DP_CELLULAR_RE_STANDIN, 0.0f);
  const uint32_t sync_sym[2] = { 5u, 75u }; /* SSS; PSS follows each */
  for (uint32_t s = 0; s < 2u; s++)
    for (uint32_t i = c - 36u; i < c + 36u; i++)
      {
        const int edge = i < c - 31u || i >= c + 31u; /* 5 reserved a side */
        put (g, sync_sym[s], i,
             edge ? DP_CELLULAR_RE_FIXED : DP_CELLULAR_RE_STANDIN, 0.0f);
      }
  /* Reserved zeros, as a subcarrier class: every i with i mod 3 = v_shift
     mod 3 on a subframe's first control symbol, and on PBCH's symbols 0
     and 1 of slot 1. That class is every CRS position at v = 0 and v = 3
     (6.10.1.2), so it covers ports 0 to 3 at once. Port 0's elements in
     it are overwritten by its pilot below; the rest stay zero. */
  for (uint32_t i = 0; i < n_occ; i++)
    if (i % 3u == vshift % 3u)
      {
        for (uint32_t sf = 0; sf < 10u && cs > 0u; sf++)
          put (g, 14u * sf, i, DP_CELLULAR_RE_FIXED, 0.0f);
        if (i >= c - 36u && i < c + 36u)
          {
            put (g, 7u, i, DP_CELLULAR_RE_FIXED, 0.0f);
            put (g, 8u, i, DP_CELLULAR_RE_FIXED, 0.0f);
          }
      }
  /* CRS port 0 (36.211 6.10.1): symbols 0 and 4 of each slot, k = 6m +
     (v + v_shift) mod 6, value r(m + 110 - n_rb) at its slot's c_init. */
  float _Complex r[220];
  for (uint32_t ns = 0; ns < 20u; ns++)
    for (uint32_t li = 0; li < 2u; li++)
      {
        const uint32_t l = li ? 4u : 0u, v = li ? 3u : 0u;
        const uint64_t c_init = (1u << 10)
                                    * (uint64_t)(7u * (ns + 1u) + l + 1u)
                                    * (2u * cell_id + 1u)
                                + 2u * cell_id + 1u;
        dp_cellular_rs_sequence ((uint32_t)c_init, r, 220);
        for (uint32_t m = 0; m < 2u * n_rb; m++)
          put (g, 7u * ns + l, 6u * m + (v + vshift) % 6u,
               DP_CELLULAR_RE_FIXED, r[m + 110u - n_rb]);
      }
  /* PSS (36.211 6.11.1): Zadoff-Chu of 63 less index 31, root by cell id
     mod 3, on the central 62 of symbol 6 of slots 0 and 10, 5 zeros a
     side. */
  static const uint32_t root[3] = { 25u, 29u, 34u };
  float _Complex zc[63];
  dp_wfm_zadoff_chu (root[cell_id % 3u], 63u, zc, 63u, NULL);
  const uint32_t pss_sym[2] = { 6u, 76u };
  for (uint32_t s = 0; s < 2u; s++)
    for (uint32_t i = c - 36u; i < c + 36u; i++)
      {
        const int32_t n = (int32_t)i - (int32_t)c + 31;
        const float _Complex v
            = (n < 0 || n > 61) ? 0.0f : zc[n < 31 ? n : n + 1];
        put (g, pss_sym[s], i, DP_CELLULAR_RE_FIXED, v);
      }
}

static void
nr_grid (grid_t *g, uint32_t cell_id, uint32_t cs)
{
  const uint32_t n_occ = g->n_occ, n_dmrs = n_occ / 2u;
  /* CORESET stand-in: the first cs symbols of each slot. */
  for (uint32_t ns = 0; ns < 10u; ns++)
    for (uint32_t l = 0; l < cs; l++)
      for (uint32_t i = 0; i < n_occ; i++)
        put (g, 14u * ns + l, i, DP_CELLULAR_RE_STANDIN, 0.0f);
  /* DM-RS type 1, CDM group 0 (38.211 7.4.1.1): the even subcarriers of
     symbol l0 = 2 of each slot, value r(k / 2) at its slot's c_init. */
  float _Complex *r = dp_xmallocn (n_dmrs, sizeof *r);
  for (uint32_t ns = 0; ns < 10u; ns++)
    {
      const uint64_t c_init
          = ((1ull << 17) * (14u * ns + 2u + 1u) * (2u * cell_id + 1u)
             + 2u * cell_id)
            % (1ull << 31);
      dp_cellular_rs_sequence ((uint32_t)c_init, r, n_dmrs);
      for (uint32_t i = 0; i < n_occ; i += 2u)
        put (g, 14u * ns + 2u, i, DP_CELLULAR_RE_FIXED, r[i / 2u]);
    }
  free (r);
  /* The SS/PBCH block (38.211 Table 7.4.3.1-1), centered, at symbols 2..5
     of slot 0: PSS on 56..182 of its first symbol, SSS on 56..182 of its
     third with 48..55 and 183..191 zero, PBCH elsewhere in the second,
     third and fourth. The PSS is the m-sequence x(i + 7) = x(i + 4) + x(i),
     x(6..0) = 1110110 (7.4.2.2.1): PN's Fibonacci register on that seed. */
  uint8_t        x[127];
  dp_pn_state_t *pn
      = dp_pn_create ((1u << 6) | (1u << 3), 118u, 7u, DP_PN_FIBONACCI);
  for (uint32_t n = 0; n < 127u; n++)
    x[n] = dp_pn_step (pn);
  dp_pn_destroy (pn);
  const uint32_t i0 = n_occ / 2u - 120u, shift = 43u * (cell_id % 3u);
  for (uint32_t j = 0; j < 240u; j++)
    {
      const uint32_t i   = i0 + j;
      const int      mid = j >= 56u && j <= 182u;
      put (g, 2u, i, DP_CELLULAR_RE_FIXED,
           mid ? (x[(j - 56u + shift) % 127u] ? -1.0f : 1.0f) : 0.0f);
      put (g, 3u, i, DP_CELLULAR_RE_STANDIN, 0.0f);
      const int zero = (j >= 48u && j < 56u) || (j > 182u && j <= 191u);
      put (g, 4u, i, zero ? DP_CELLULAR_RE_FIXED : DP_CELLULAR_RE_STANDIN,
           0.0f);
      put (g, 5u, i, DP_CELLULAR_RE_STANDIN, 0.0f);
    }
}

/* The bins a transform needs to hold the occupied subcarriers: LTE's top
   subcarrier is +6 n_rb, which needs n_fft / 2 above it; NR's is
   6 n_rb - 1. */
static uint64_t
cell_n_fft_need (int standard, uint32_t n_rb)
{
  return standard == DP_CELLULAR_LTE ? 12u * (uint64_t)n_rb + 2u
                                     : 12u * (uint64_t)n_rb;
}

/* The control region's range, in OFDM symbols, as table rows:
   - LTE: TS 36.211 V19.3.0 Table 6.7-1, "All other cases" (an FDD,
     non-MBSFN subframe with no positioning reference signals, which is
     every subframe Downlink renders): 1 to 3 when N_RB^DL > 10, 2 to 4 when
     N_RB^DL <= 10.
   - NR: a CORESET's duration, 1 to 3 symbols (TS 38.211 7.3.2.2).
   Rows are by the largest n_rb they hold, in order. */
typedef struct
{
  uint32_t n_rb_max, min, max;
} cell_ctrl_row_t;

static const cell_ctrl_row_t CELL_LTE_CTRL[]
    = { { 10u, 2u, 4u }, { UINT32_MAX, 1u, 3u } };
static const cell_ctrl_row_t CELL_NR_CTRL[] = { { UINT32_MAX, 1u, 3u } };

static const cell_ctrl_row_t *
cell_ctrl_row (int standard, uint32_t n_rb)
{
  const cell_ctrl_row_t *t
      = standard == DP_CELLULAR_LTE ? CELL_LTE_CTRL : CELL_NR_CTRL;
  while (n_rb > t->n_rb_max)
    t++;
  return t;
}

static uint32_t
cell_ctrl_min (int standard, uint32_t n_rb)
{
  return cell_ctrl_row (standard, n_rb)->min;
}

static uint32_t
cell_ctrl_max (int standard, uint32_t n_rb)
{
  return cell_ctrl_row (standard, n_rb)->max;
}

uint32_t
dp_cellular_control_symbols_default (int standard)
{
  return standard == DP_CELLULAR_LTE ? 2u : 1u;
}

uint32_t
dp_cellular_n_fft_default (int standard, uint32_t n_rb)
{
  const uint64_t need  = cell_n_fft_need (standard, n_rb);
  uint64_t       n_fft = 128u;
  while (n_fft < need)
    n_fft *= 2u;
  /* 2^31 is the largest power of two a uint32_t holds; a block count past
     it has no default transform (none is built near it: dp_cellular_create
     refuses n_rb past 110 or 270 first). */
  return n_fft > ((uint64_t)1 << 31) ? 0u : (uint32_t)n_fft;
}

/* (bandwidth in Hz, n_rb) rows: TS 36.101 V20.1.0 Table 5.6-1, and
   TS 38.101-1 V20.1.0 Table 5.3.2-1's 15 kHz row from 5 MHz
   (docs/design/cellular.md, section 8); every row is pinned by
   test_the_bandwidth_tables in native/tests/cellular. */
typedef struct
{
  double   bw;
  uint32_t n_rb;
} cell_bw_row_t;

static const cell_bw_row_t CELL_LTE_BW[]
    = { { 1.4e6, 6u }, { 3e6, 15u },  { 5e6, 25u },
        { 10e6, 50u }, { 15e6, 75u }, { 20e6, 100u } };

static const cell_bw_row_t CELL_NR_BW[]
    = { { 5e6, 25u },   { 7e6, 35u },   { 10e6, 52u },  { 15e6, 79u },
        { 20e6, 106u }, { 25e6, 133u }, { 30e6, 160u }, { 35e6, 188u },
        { 40e6, 216u }, { 45e6, 242u }, { 50e6, 270u } };

uint32_t
dp_cellular_n_rb_for_bandwidth (int standard, double bandwidth)
{
  const cell_bw_row_t *t;
  size_t               n;
  if (standard == DP_CELLULAR_LTE)
    {
      t = CELL_LTE_BW;
      n = sizeof CELL_LTE_BW / sizeof *CELL_LTE_BW;
    }
  else if (standard == DP_CELLULAR_NR)
    {
      t = CELL_NR_BW;
      n = sizeof CELL_NR_BW / sizeof *CELL_NR_BW;
    }
  else
    return 0u;
  for (size_t k = 0; k < n; k++)
    if (t[k].bw == bandwidth)
      return t[k].n_rb;
  return 0u;
}

dp_cellular_state_t *
dp_cellular_create (int standard, uint32_t n_rb, uint32_t cell_id,
                    int constellation, uint32_t n_fft,
                    uint32_t control_symbols, uint32_t window,
                    const char **why)
{
  const char *bad = NULL;
  const int   lte = standard == DP_CELLULAR_LTE;
  if (standard != DP_CELLULAR_LTE && standard != DP_CELLULAR_NR)
    bad = "standard is lte or nr";
  else if (n_rb == 0u)
    n_rb = lte ? 100u : 106u;
  if (!bad && lte && (n_rb < 6u || n_rb > 110u))
    bad = "n_rb is 6 to 110 for lte";
  else if (!bad && !lte && (n_rb < 20u || n_rb > 270u))
    bad = "n_rb is 20 to 270 for nr";
  /* 504 physical-layer cell identities in LTE (TS 36.211 6.11), 1008 in
     NR (TS 38.211 7.4.2.1) */
  else if (!bad && cell_id > (lte ? 503u : 1007u))
    bad = lte ? "cell_id is 0 to 503 for lte" : "cell_id is 0 to 1007 for nr";
  else if (!bad
           && (constellation < DP_CELLULAR_QPSK
               || constellation > DP_CELLULAR_QAM256))
    bad = "constellation is qpsk, qam16, qam64 or qam256";
  else if (!bad && control_symbols != 0u
           && (control_symbols < cell_ctrl_min (standard, n_rb)
               || control_symbols > cell_ctrl_max (standard, n_rb)))
    bad = "control_symbols is 1 to 3, or 2 to 4 for lte at 10 resource "
          "blocks or fewer (TS 36.211 Table 6.7-1; nr TS 38.211 7.3.2.2), "
          "or 0 for the standard's";
  const uint64_t need = cell_n_fft_need (standard, n_rb);
  if (!bad && n_fft == 0u)
    n_fft = dp_cellular_n_fft_default (standard, n_rb);
  else if (!bad
           && (n_fft % 128u != 0u || n_fft < need
               || n_fft > DP_OFDM_N_FFT_MAX))
    bad = "n_fft is a multiple of 128, at most 65536, that holds the "
          "occupied subcarriers";
  if (!bad && window > 9u * n_fft / 128u)
    bad = "window is no longer than the shorter prefix, 144 n_fft / 2048";
  if (bad)
    {
      if (why)
        *why = bad;
      return NULL;
    }
  if (control_symbols == 0u)
    control_symbols = dp_cellular_control_symbols_default (standard);

  dp_cellular_state_t *st = dp_xcalloc (1, sizeof *st);
  st->standard            = standard;
  st->n_rb                = n_rb;
  st->cell_id             = cell_id;
  st->constellation       = constellation;
  st->n_fft               = n_fft;
  st->control_symbols     = control_symbols;
  st->window              = window;
  st->bits                = 2u * (uint32_t)(constellation + 1);
  st->n_occ               = 12u * n_rb;
  st->fs                  = 15e3 * (double)n_fft; /* 36.211 6.2.3; 38.211
                                                     Table 4.2-1, mu = 0 */

  /* The kinds, then the fixed entries in (symbol, subcarrier) order, the
     order the modulator keeps them in. */
  const size_t n_re = (size_t)DP_CELLULAR_N_SYM * st->n_occ;
  grid_t       g
      = { dp_xcalloc (n_re, 1), dp_xcalloc (n_re, sizeof *g.val), st->n_occ };
  if (lte)
    lte_grid (&g, n_rb, cell_id, control_symbols);
  else
    nr_grid (&g, cell_id, control_symbols);
  st->kind = g.kind;

  uint8_t *map = dp_xcalloc (n_fft, 1);
  for (uint32_t i = 0; i < st->n_occ; i++)
    map[(int32_t)(n_fft / 2u) + subcarrier (standard, st->n_occ, i)]
        = DP_OFDM_DATA;
  /* 160 and 144 samples at n_fft 2048 (TS 36.211 Table 6.12-1; TS 38.211
     5.3.1 at mu = 0), scaled to n_fft */
  const uint32_t cp_long = 5u * n_fft / 64u, cp_short = 9u * n_fft / 128u;
  st->ofdm = dp_ofdm_create ();
  int rc
      = dp_ofdm_add_class (st->ofdm, n_fft, map, n_fft, 0u, cp_short, window,
                           1.0 / sqrt ((double)st->n_occ), DP_CELLULAR_N_SYM);
  free (map);
  for (uint32_t l = 0; l < DP_CELLULAR_N_SYM && rc >= 0; l++)
    for (uint32_t i = 0; i < st->n_occ && rc >= 0; i++)
      {
        const size_t at = (size_t)l * st->n_occ + i;
        if (g.kind[at] == DP_CELLULAR_RE_FIXED)
          rc = dp_ofdm_add_fixed (st->ofdm, 0u, l,
                                  subcarrier (standard, st->n_occ, i),
                                  (double _Complex)g.val[at]);
        else
          {
            st->n_points++;
            st->data_bits
                += g.kind[at] == DP_CELLULAR_RE_STANDIN ? 2u : st->bits;
          }
      }
  free (g.val);
  /* The prefix: long on symbols 0 and 7 of each subframe, which at 15 kHz
     is symbol 0 of each 7. */
  for (uint32_t l = 0; l < DP_CELLULAR_N_SYM && rc >= 0; l += 7u)
    {
      rc = dp_ofdm_add_run (st->ofdm, 0u, 1u, cp_long, 0u, l);
      if (rc >= 0)
        rc = dp_ofdm_add_run (st->ofdm, 0u, 6u, DP_OFDM_CP_DEFAULT, 0u,
                              l + 1u);
    }
  const char *ow = NULL;
  if (rc < 0 || dp_ofdm_check_why (st->ofdm, &ow) < 0)
    {
      /* Every argument the modulator could refuse was refused above. */
      if (why)
        *why = ow ? ow : "the layout was refused by the modulator";
      dp_cellular_destroy (st);
      return NULL;
    }
  st->frame_len = (size_t)DP_CELLULAR_N_SYM / 7u
                  * (cp_long + 6u * cp_short + 7u * (size_t)n_fft);
  st->pts       = dp_xmallocn (st->n_points, sizeof *st->pts);
  return st;
}

void
dp_cellular_destroy (dp_cellular_state_t *state)
{
  if (!state)
    return;
  dp_ofdm_destroy (state->ofdm);
  free (state->kind);
  free (state->pts);
  free (state);
}

void
dp_cellular_reset (dp_cellular_state_t *state)
{
  (void)state; /* no running state: frame() starts its Ofdm each call */
}

size_t
dp_cellular_points_max_out (dp_cellular_state_t *state, size_t n_in)
{
  (void)n_in;
  return state->n_points;
}

int64_t
dp_cellular_points (dp_cellular_state_t *state, const uint8_t *in, size_t n_in,
                    float _Complex *out, size_t max_out, const char **why)
{
  const char *bad = NULL;
  if (n_in != state->data_bits)
    bad = "the payload is data_bits bits";
  else if (max_out < state->n_points)
    bad = "the output is smaller than n_points";
  for (size_t j = 0; !bad && j < n_in; j++)
    if (in[j] > 1u)
      bad = "a payload bit is 0 or 1";
  if (bad)
    {
      if (why)
        *why = bad;
      return -1;
    }
  const size_t n_re = (size_t)DP_CELLULAR_N_SYM * state->n_occ;
  size_t       p = 0, b = 0;
  for (size_t at = 0; at < n_re; at++)
    {
      const uint8_t k = state->kind[at];
      if (k == DP_CELLULAR_RE_FIXED)
        continue;
      const unsigned q = k == DP_CELLULAR_RE_STANDIN ? 2u : state->bits;
      out[p++]         = map_point (in + b, q);
      b += q;
    }
  return (int64_t)p;
}

size_t
dp_cellular_frame_max_out (dp_cellular_state_t *state, size_t n_in)
{
  (void)n_in;
  return state->frame_len;
}

int64_t
dp_cellular_frame (dp_cellular_state_t *state, const uint8_t *in, size_t n_in,
                   float _Complex *out, size_t max_out, const char **why)
{
  if (max_out < state->frame_len)
    {
      if (why)
        *why = "the output is smaller than frame_len";
      return -1;
    }
  if (dp_cellular_points (state, in, n_in, state->pts, state->n_points, why)
      < 0)
    return -1;
  dp_ofdm_reset (state->ofdm);
  return dp_ofdm_modulate_why (state->ofdm, state->pts, state->n_points, out,
                               max_out, why);
}

int64_t
dp_cellular_frame_tail (dp_cellular_state_t *state, const uint8_t *in,
                        size_t n_in, float _Complex *out, size_t max_out,
                        const char **why)
{
  const size_t w = state->window;
  if (max_out < state->frame_len + w)
    {
      if (why)
        *why = "the output is smaller than frame_len + window";
      return -1;
    }
  const int64_t n = dp_cellular_frame (state, in, n_in, out, max_out, why);
  if (n < 0)
    return -1;
  /* every class has the one window, so the tail held is exactly w long */
  if (w && dp_ofdm_finish (state->ofdm, w, out + n, w) != w)
    {
      if (why)
        *why = "the modulator held no window tail";
      return -1;
    }
  return n + (int64_t)w;
}
