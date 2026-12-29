/*
 * ccsds_tc.c — the tables of CCSDS 231.0-B-4 and its stages (ccsds_tc.h).
 */
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_once.h"

#include <string.h>

const dp_bch_code_t dp_CCSDS_TC_BCH = {
  /* .n      */ 63u,
  /* .poly   */ (1u << 7) | (1u << 6) | (1u << 2) | 1u,
  /* .invert */ 0x7Fu,
  /* .filler */ 1u,
};

/* The mask follows from the polynomial by the rule rand.c states: with
   degree D, the term x^k feeds back from stage D-1-k. Here D = 8 and the
   terms are k = 6, 4, 3, 2, 1, 0, so stages 1, 3, 4, 5, 6 and 7. */
const dp_ccsds_tm_rand_t dp_CCSDS_TC_RAND = {
  /* .taps   */ (1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6)
      | (1u << 7),
  /* .seed   */ 0xFFu,
  /* .stages */ 8u,
  /* .period */ 255u,
};

/* ── the description ─────────────────────────────────────────────────── */

/* The clear fields' bits. A description points at them, so they need a home
   that outlives the call. */
static uint8_t   start_bits[DP_CCSDS_TC_START_BITS];
static uint8_t   tail_bits[DP_CCSDS_TC_TAIL_BITS];
static uint8_t   fill_bits[56]; /* 3.4: 0, 1, 0, 1... */
static dp_once_t bits_once = DP_ONCE_INIT;

static void
bits_build (void)
{
  for (unsigned i = 0; i < DP_CCSDS_TC_START_BITS; i++)
    start_bits[i] = (uint8_t)((DP_CCSDS_TC_START_SEQ
                               >> (DP_CCSDS_TC_START_BITS - 1u - i))
                              & 1u);
  for (unsigned i = 0; i < DP_CCSDS_TC_TAIL_BITS; i++)
    tail_bits[i]
        = (uint8_t)((DP_CCSDS_TC_TAIL_SEQ >> (DP_CCSDS_TC_TAIL_BITS - 1u - i))
                    & 1u);
  for (unsigned i = 0; i < sizeof fill_bits; i++)
    fill_bits[i] = (uint8_t)(i & 1u);
}

int
dp_ccsds_tc_frame_describe (size_t frame_len, const uint8_t *frame_bits,
                            dp_wfm_frame_desc_t *out)
{
  dp_bch_t bch;
  if (frame_len == 0 || frame_len > DP_CCSDS_TC_FRAME_MAX - 2u
      || !dp_bch_init (&bch, &dp_CCSDS_TC_BCH))
    return -1;
  dp_once (&bits_once, bits_build);

  const size_t info  = 8u * frame_len + 16u;
  const size_t words = (info + bch.k - 1u) / bch.k;

  dp_wfm_seq_t start = { 0 }, frame = { 0 }, fill = { 0 }, tail = { 0 };
  start.kind = fill.kind = tail.kind = DP_WFM_SEQ_LITERAL;
  start.bits                         = start_bits;
  start.len                          = DP_CCSDS_TC_START_BITS;
  frame.kind = frame_bits ? DP_WFM_SEQ_LITERAL : DP_WFM_SEQ_DATA;
  frame.bits = frame_bits;
  frame.len  = 8u * frame_len;
  fill.bits  = fill_bits;
  fill.len   = words * bch.k - info;
  tail.bits  = tail_bits;
  tail.len   = DP_CCSDS_TC_TAIL_BITS;

  memset (out, 0, sizeof *out);
  dp_wfm_frame_add_field (out, "start", &start, 1);
  dp_wfm_frame_add_field (out, "frame", &frame, 1);
  dp_wfm_frame_add_derived (out, "fecf", 16u);
  dp_wfm_frame_add_field (out, "fill", &fill, 1);
  dp_wfm_frame_add_derived (out, "check", words * (bch.len - bch.k));
  dp_wfm_frame_add_field (out, "tail", &tail, 1);
  dp_wfm_frame_add_stage (out, DP_WFM_STAGE_CRC16, "frame", "fecf");
  const int r
      = dp_wfm_frame_add_stage (out, DP_WFM_STAGE_RANDOMISE, "frame", "fecf");
  out->stage[r].depth = DP_CCSDS_TC_RAND_DEPTH;
  dp_wfm_frame_add_stage (out, DP_WFM_STAGE_BCH, "frame", "check");
  return 0;
}

/* ── the kernels ─────────────────────────────────────────────────────── */

static int
rand_in_unit (const dp_wfm_stage_t *st, uint8_t *bits, size_t n, void *user)
{
  (void)user;
  const dp_ccsds_tm_rand_t *r = st->depth == DP_CCSDS_TC_RAND_DEPTH
                                    ? &dp_CCSDS_TC_RAND
                                    : dp_ccsds_tm_rand_select (st->depth);
  return dp_ccsds_tm_randomise_with (r, bits, n) == DP_OK ? 0 : -1;
}

/* Its own inverse. It can find no error, so it reports no units. */
static int
rand_undo (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
           dp_wfm_frame_stage_rx_t *rx, void *user)
{
  if (rand_in_unit (st, bits, n, user) != 0)
    return -1;
  rx->checked = 1;
  return 0;
}

/* The code, and how many codewords a span of n bits is: 0 if not whole. The
   stage has one code and does not interleave, so a parameter it would leave
   unread is refused: it stays free to get a meaning. */
static size_t
codewords (const dp_wfm_stage_t *st, dp_bch_t *bch, size_t n)
{
  if (st->depth || st->unit_bits || !dp_bch_init (bch, &dp_CCSDS_TC_BCH)
      || n % bch->len)
    return 0;
  return n / bch->len;
}

/* The information arrives together, at the head of the span. The last
   codeword goes first: each one lands at or behind where its bits were, so
   none is written over before it has moved. */
static int
bch_in_unit (const dp_wfm_stage_t *st, uint8_t *bits, size_t n, void *user)
{
  (void)user;
  dp_bch_t     bch;
  const size_t words = codewords (st, &bch, n);
  if (words == 0)
    return -1;
  for (size_t w = words; w-- > 0;)
    {
      uint8_t *word = bits + w * bch.len;
      memmove (word, bits + w * bch.k, bch.k);
      dp_bch_encode (&bch, word, word + bch.k);
    }
  return 0;
}

static int
bch_undo (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
          dp_wfm_frame_stage_rx_t *rx, int correct)
{
  dp_bch_t     bch;
  const size_t words = codewords (st, &bch, n);
  if (words == 0)
    return -1;
  for (size_t w = 0; w < words; w++)
    {
      uint8_t  *word = bits + w * bch.len;
      const int r    = dp_bch_decode (&bch, word, correct);
      if (r >= 0 && rx->leading == w)
        rx->leading++;
      rx->ok += r >= 0;
      rx->corrected += r > 0;
      memmove (bits + w * bch.k, word, bch.k);
    }
  memset (bits + words * bch.k, 0, n - words * bch.k);
  rx->units   = (unsigned)words;
  rx->symbols = rx->corrected; /* one bit each */
  rx->checked = 1;
  return 0;
}

static int
bch_undo_correct (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                  dp_wfm_frame_stage_rx_t *rx, void *user)
{
  (void)user;
  return bch_undo (st, bits, n, rx, 1);
}

static int
bch_undo_detect (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
                 dp_wfm_frame_stage_rx_t *rx, void *user)
{
  (void)user;
  return bch_undo (st, bits, n, rx, 0);
}

/* The two of this file first, since a lookup takes the first of a kind, then
   the downlink's. Correcting or detecting is a table of its own, because
   `user` is the inner encoder's. */
#define OWN 2u
static dp_wfm_stage_op_t ops_table[2][OWN + 8u];
static unsigned          ops_count;
static dp_once_t         ops_once = DP_ONCE_INIT;

static void
ops_build (void)
{
  static const dp_wfm_stage_op_t own[2][OWN] = {
    { { DP_WFM_STAGE_RANDOMISE, rand_in_unit, NULL, rand_undo },
      { DP_WFM_STAGE_BCH, bch_in_unit, NULL, bch_undo_detect } },
    { { DP_WFM_STAGE_RANDOMISE, rand_in_unit, NULL, rand_undo },
      { DP_WFM_STAGE_BCH, bch_in_unit, NULL, bch_undo_correct } },
  };
  dp_wfm_frame_ops_t tm;
  dp_ccsds_tm_frame_ops (&tm, NULL);
  ops_count = OWN;
  for (unsigned c = 0; c < 2u; c++)
    memcpy (ops_table[c], own[c], sizeof own[c]);
  for (unsigned i = 0; i < tm.n_op && ops_count < OWN + 8u; i++, ops_count++)
    ops_table[0][ops_count] = ops_table[1][ops_count] = tm.op[i];
}

void
dp_ccsds_tc_frame_ops (dp_wfm_frame_ops_t *out, int correct)
{
  dp_once (&ops_once, ops_build);
  out->op   = ops_table[correct != 0];
  out->n_op = ops_count;
  out->user = NULL;
}
