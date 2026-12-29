/*
 * desc.c — 131.0-B-3 section 9 as a dp_wfm_frame_desc_t, plus the kernels that
 * run it.
 *
 * frame.c is the assembler this component grew first: it knows the four
 * stages by name and runs each over a span it works out itself. This file is
 * the same standard expressed as DATA — three fields and three stages handed
 * to the general assembler in `wfm/wfm_frame.h`, which knows nothing about
 * CCSDS.
 *
 * The two are checked against each other byte for byte
 * (test_ccsds_tm_frame.c), which is the only claim worth making about a
 * generalization: not that it is tidier, but that it produces the same bits
 * as the code that was already falsified against published vectors.
 *
 * ## Why the kernels travel rather than being called
 *
 * `wfm_frame.h` must not depend on `ccsds_tm` — this file depends on IT, to
 * get the descriptor — so the general assembler cannot call
 * `dp_ccsds_tm_randomise` directly without the two components forming a cycle.
 * The transforms are passed in as a table instead. That is a layering
 * requirement first and an extension point second, but it is a real one: a
 * caller with a stage doppler has never heard of supplies its own entry.
 *
 * Every kernel below is the SAME function frame.c calls. Nothing here
 * reimplements a transform; what differs between the two paths is only which
 * bits each stage is handed, and that is exactly what the description states.
 */
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_once.h"

#include <string.h>

/* wfm_frame.h states DP_WFM_FIELD_MAX_BITS as a number, because it cannot see
   the R-S constants it is derived from; this file sees both. The deepest R-S
   codeblock, times a margin of 16: a codeblock that grows makes this fail,
   and the bound is re-derived rather than silently outgrown. */
_Static_assert (DP_WFM_FIELD_MAX_BITS
                    == 16 * DP_CCSDS_TM_RS_N * 8 * DP_CCSDS_TM_RS_MAX_DEPTH,
                "DP_WFM_FIELD_MAX_BITS is 16 deepest R-S codeblocks");
_Static_assert (DP_WFM_FIELD_MAX_BITS >= DP_CCSDS_TM_RAND_PERIOD,
                "a Field holds one whole default randomiser period");
_Static_assert (DP_WFM_FIELD_MAX_BITS / 2 < DP_CCSDS_TM_RAND_PERIOD,
                "16 is the smallest power-of-two margin that does");

/* Field and stage indices. Named because every cover is a range of them, and
   an off-by-one would move a span silently -- which is the failure this whole
   component is shaped around. */
enum
{
  F_ASM = 0,
  F_FRAME,
  F_PARITY,
  N_FIELD
};
enum
{
  S_OUTER = 0,
  S_RAND,
  S_INNER,
  N_STAGE
};

/* The marker's bits, expanded once by the function that owns the expansion.
 * A description carries a pointer to a field's bits, so the pattern needs a
 * home that outlives the call -- and it must not become a second
 * transcription of 0x1ACFFC1D, which is the whole reason
 * dp_ccsds_tm_asm_bits() exists. Filled lazily under dp_once(), the guard
 * rs.c builds its tables under. */
static uint8_t   asm_pattern[DP_CCSDS_TM_ASM_BITS];
static dp_once_t asm_once = DP_ONCE_INIT;

static void
asm_build (void)
{
  dp_ccsds_tm_asm_bits (asm_pattern);
}

static const uint8_t *
marker_bits (void)
{
  dp_once (&asm_once, asm_build);
  return asm_pattern;
}

/* Unpacked bits to octets and back, MSB-first: figure 9-1 puts the first
 * transmitted bit of the ASM at the top of 0x1A and 4.3.9.2 orders an R-S
 * symbol the same way, so one direction serves both. frame.c has the same
 * pair for the same reason; they are four lines of bit shuffling rather than
 * a transform, and the alternative is a public header for them. */
static void
pack (const uint8_t *bits, size_t nbytes, uint8_t *bytes)
{
  for (size_t i = 0; i < nbytes; i++)
    {
      uint8_t v = 0;
      for (unsigned b = 0; b < 8u; b++)
        v = (uint8_t)(((unsigned)v << 1u) | (bits[i * 8u + b] & 1u));
      bytes[i] = v;
    }
}

static void
unpack (const uint8_t *bytes, size_t nbytes, uint8_t *bits)
{
  for (size_t i = 0; i < nbytes; i++)
    {
      for (unsigned b = 0; b < 8u; b++)
        bits[i * 8u + b] = (uint8_t)((bytes[i] >> (7u - b)) & 1u);
    }
}

/* 4.3, 4.4.1. The span is the whole codeblock — the information section at
 * its head and the check symbols this derives in its tail — which is the
 * shape wfm_frame.h requires of a derived field, and is also exactly how the
 * standard lays a codeblock out. */
static int
outer_in_unit (const dp_wfm_stage_t *st, uint8_t *bits, size_t n, void *user)
{
  (void)user;
  if (st->depth == 0 || st->depth > DP_CCSDS_TM_RS_MAX_DEPTH
      || n != (size_t)DP_CCSDS_TM_RS_N * st->depth * 8u)
    return -1;

  uint8_t info[DP_CCSDS_TM_RS_K * DP_CCSDS_TM_RS_MAX_DEPTH];
  uint8_t block[DP_CCSDS_TM_RS_N * DP_CCSDS_TM_RS_MAX_DEPTH];
  pack (bits, (size_t)DP_CCSDS_TM_RS_K * st->depth, info);
  if (dp_ccsds_tm_rs_encode_block (info, st->depth, block) == 0)
    return -1;

  /* The whole codeblock, not just the parity: 4.4.1 has S2 reassembling the
     information "in the same way as they entered", so the head is unchanged
     and writing it back costs nothing and asserts nothing. */
  unpack (block, (size_t)DP_CCSDS_TM_RS_N * st->depth, bits);
  return 0;
}

/* Section 10. Its own inverse and length-preserving, so the receive side runs
 * the identical call over the identical span. */
/* `depth` carries WHICH generator, because B-6 specifies two: 1 (or 0, the
 * unset default) selects 10.4.1's, 2 selects 10.4.2's legacy sequence, and
 * anything else selects nothing -- the stage refuses its unit. A
 * kernel that picked for itself would produce a waveform the transmitter and
 * the receiver could disagree about, which is the failure this component is
 * shaped around. */
static const dp_ccsds_tm_rand_t *
rand_choice (const dp_wfm_stage_t *st)
{
  return dp_ccsds_tm_rand_select (st->depth);
}

static int
rand_in_unit (const dp_wfm_stage_t *st, uint8_t *bits, size_t n, void *user)
{
  (void)user;
  /* A depth naming no generator is NULL, which randomise_with refuses: the
     frame is refused with it. */
  if (dp_ccsds_tm_randomise_with (rand_choice (st), bits, n) != DP_OK)
    return -1;
  return 0;
}

/* Section 3. The one stage that consumes the frame and emits a different
 * stream, and the only one whose state outlives the frame: 3.3.2 fixes the
 * output as one uninterrupted symbol sequence, so the register belongs to the
 * caller and arrives as `user`. A NULL says "this frame stands alone" rather
 * than "I forgot", exactly as it does for dp_ccsds_tm_frame_encode. */
static size_t
inner_emit (const dp_wfm_stage_t *st, const uint8_t *in, size_t n,
            uint8_t *out, size_t max_out, void *user)
{
  (void)st;
  dp_conv_enc_t  own;
  dp_conv_enc_t *s = (dp_conv_enc_t *)user;
  if (s == NULL)
    {
      dp_conv_enc_init (&own);
      s = &own;
    }
  return dp_conv_encode (s, &dp_CCSDS_TM_CONV, in, n, out, max_out);
}

/* ── the receive direction ────────────────────────────────────────────
 *
 * The same spans, read from the same description, which is the property that
 * matters: an encoder and a decoder that work out their own coverage cannot
 * be checked against each other, only against a third thing. Here there is no
 * third thing to disagree with.
 */

/* 4.3, 4.4.1 in reverse: de-interleave, decode each codeword up to E = 16
 * symbol errors, write the repairs back. The counts are the point -- an outer
 * code that is correcting is a margin being spent, and that is visible long
 * before the link fails. */
static int
outer_undo (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
            dp_wfm_frame_stage_rx_t *rx, void *user)
{
  (void)user;
  if (st->depth == 0 || st->depth > DP_CCSDS_TM_RS_MAX_DEPTH
      || n != (size_t)DP_CCSDS_TM_RS_N * st->depth * 8u)
    return -1;

  uint8_t block[DP_CCSDS_TM_RS_N * DP_CCSDS_TM_RS_MAX_DEPTH];
  pack (bits, (size_t)DP_CCSDS_TM_RS_N * st->depth, block);

  dp_ccsds_tm_rs_block_rx_t br;
  if (dp_ccsds_tm_rs_decode_block (block, st->depth, &br) == 0)
    return -1;
  unpack (block, (size_t)DP_CCSDS_TM_RS_N * st->depth, bits);

  rx->units     = br.codewords;
  rx->ok        = br.codewords - br.uncorrectable;
  rx->corrected = br.corrected;
  rx->symbols   = br.symbols;
  rx->checked   = 1;
  return 0;
}

/* Section 10, and it is its OWN inverse -- 10.3.4 has the receiver run the
 * identical call over the identical span, which is why this is the same
 * function the transmit side uses. It detects nothing, so it is undone and
 * reports no units: a unit is something that could have come out bad. */
static int
rand_undo (const dp_wfm_stage_t *st, uint8_t *bits, size_t n,
           dp_wfm_frame_stage_rx_t *rx, void *user)
{
  (void)user;
  if (dp_ccsds_tm_randomise_with (rand_choice (st), bits, n) != DP_OK)
    return -1; /* as rand_in_unit: never derandomise with a guess */
  rx->checked = 1;
  return 0;
}

static const dp_wfm_stage_op_t OPS[] = {
  { DP_WFM_STAGE_RS, outer_in_unit, NULL, outer_undo },
  { DP_WFM_STAGE_RANDOMISE, rand_in_unit, NULL, rand_undo },
  /* No undo for the inner code, deliberately. It is streaming and emits its
     decisions `depth` bits late, so it is undone before frame synchronisation
     and a frame checker never sees channel symbols -- the boundary
     ccsds_tm_frame.h argues at length is the only place it can go.
     dp_wfm_frame_check reports it as NOT CHECKED rather than as passed. */
  { DP_WFM_STAGE_CONV, NULL, inner_emit, NULL },
};

void
dp_ccsds_tm_frame_ops (dp_wfm_frame_ops_t *out, dp_conv_enc_t *conv)
{
  if (out == NULL)
    return;
  out->op   = OPS;
  out->n_op = (unsigned)(sizeof OPS / sizeof OPS[0]);
  out->user = conv;
}

int
dp_ccsds_tm_frame_describe (const dp_ccsds_tm_frame_cfg_t *cfg,
                            size_t frame_len, const uint8_t *frame_bits,
                            dp_wfm_frame_desc_t *out)
{
  /* The refusals are dp_ccsds_tm_frame_layout's, asked of it rather than
     restated: an unallowed depth, an empty frame, or a frame off the
     223*I grid. A second copy of that rule is a second thing to get wrong,
     and this one would be wrong in the direction of describing a CADU the
     encoder refuses to build. */
  if (out == NULL || dp_ccsds_tm_frame_layout (cfg, frame_len, NULL) == 0)
    return -1;

  memset (out, 0, sizeof *out);
  out->n_fields = N_FIELD;
  out->n_stages = N_STAGE;

  /* The names a reader of the description finds the fields by. */
  static const char *const names[N_FIELD]
      = { [F_ASM] = "marker", [F_FRAME] = "frame", [F_PARITY] = "parity" };
  for (unsigned i = 0; i < N_FIELD; i++)
    memcpy (out->field[i].name, names[i], strlen (names[i]) + 1u);

  /* 9.4.1: the marker is field ZERO, and that placement plus the covers
     below is the entire content of the coverage table. */
  out->field[F_ASM].seq.kind = DP_WFM_SEQ_LITERAL;
  out->field[F_ASM].seq.bits = marker_bits ();
  out->field[F_ASM].seq.len  = cfg->attach_asm ? DP_CCSDS_TM_ASM_BITS : 0u;

  out->field[F_FRAME].seq.kind = DP_WFM_SEQ_LITERAL;
  out->field[F_FRAME].seq.bits = frame_bits;
  out->field[F_FRAME].seq.len  = frame_len * 8u;

  out->field[F_PARITY].bits = (size_t)DP_CCSDS_TM_RS_2E * cfg->rs_depth * 8u;
  out->field[F_PARITY].derived_by = S_OUTER + 1u;

  /* 9.5.1 / 9.2.1.5: the outer code's data space is the Transfer Frame and
     the check symbols it derives — and NOT the marker. */
  out->stage[S_OUTER].kind        = DP_WFM_STAGE_RS;
  out->stage[S_OUTER].depth       = cfg->rs_depth;
  out->stage[S_OUTER].first_field = F_FRAME;
  out->stage[S_OUTER].n_fields    = cfg->rs_depth ? 2u : 0u;

  /* 10.3.2 / 10.3.4 note 1: the same span, for a different reason — which is
     why they are two stages rather than one. */
  out->stage[S_RAND].kind        = DP_WFM_STAGE_RANDOMISE;
  out->stage[S_RAND].depth       = (unsigned)cfg->randomise; /* 0..2 */
  out->stage[S_RAND].first_field = F_FRAME;
  out->stage[S_RAND].n_fields
      = cfg->randomise ? (cfg->rs_depth ? 2u : 1u) : 0u;

  /* 3.2.1 / 9.2.1.4: everything, marker included. The one span that starts
     at bit 0, and the one stage that emits a different stream. */
  out->stage[S_INNER].kind        = DP_WFM_STAGE_CONV;
  out->stage[S_INNER].first_field = F_ASM;
  out->stage[S_INNER].n_fields    = cfg->convolutional ? N_FIELD : 0u;
  out->stage[S_INNER].emit_num    = 2u;
  out->stage[S_INNER].emit_den    = 1u;
  return 0;
}
