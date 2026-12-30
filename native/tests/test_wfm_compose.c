/*
 * test_wfm_compose.c — multi-segment composer (Phase B).
 *
 * Verifies segment sequencing, gaps (noise-floor by default, zeros when
 * clean/off), delays, once-through completion, and repeat looping — all
 * over the reused Phase-A synth engine.
 */
#include "../src/wfm/wfm_draw.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_crc16.h"
#include "doppler/dp_hash64.h"
#include "doppler/dp_interleave.h"
#include "doppler/gold/gold_core.h"
#include "doppler/pn/pn_core.h"
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_defaults.h" /* DP_WFM_SOURCE_DEFAULTS */
#include "doppler/wfm/wfm_dsp.h"
#include "doppler/wfm/wfm_frame.h" /* the descriptor the unspread frame section reads */
#include "doppler/wfm/wfm_path.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_cadu_test.h"
#include "dp_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <process.h> /* getpid, under its POSIX name; the UCRT has no <unistd.h> */
/* The pipe calls the data-source tests make, per platform (functions, not
   function-like macros: a call may pass a compound literal). */
static int
t_pipe (int p[2])
{
  return _pipe (p, 4096, _O_BINARY);
}
static int
t_write (int f, const void *b, size_t n)
{
  return _write (f, b, (unsigned)n);
}
#define t_close _close
#define t_dup _dup
#define t_dup2 _dup2
#else
#include <fcntl.h> /* O_NONBLOCK: a paced test must not hang when red */
#include <unistd.h>
static int
t_pipe (int p[2])
{
  return pipe (p);
}
static int
t_write (int f, const void *b, size_t n)
{
  return (int)write (f, b, n);
}
#define t_close close
#define t_dup dup
#define t_dup2 dup2
#endif

/* The standalone-Synth half of the shared bridge. It has no header of its own
   — the Python binding declares it the same way (wfm_compose_ext.c) — and the
   unspread-frame section below asserts it refuses exactly what the composer's
   path refuses, which is the only way "they share the attach" is checkable. */
extern dp_wfm_synth_state_t *dp_wfm_source_to_synth (const dp_wfm_source_t *,
                                                     double);

/* ── the SEAM functions, whose whole job is that two faces agree ─────────
 *
 * This is the composition, so its subject is the seam rather than a re-run
 * of the parts (Synth, Writer, Reader and Frame are certified separately
 * and this cites them rather than re-deriving them).
 *
 * Four functions in wfm_compose.h exist for no reason except to stop the
 * faces drifting, and each says so in its own doc. Two of them had ZERO
 * mentions in any C test in the tree:
 *
 *   dp_wfm_source_create_snr    "the one create-time entry point shared by the
 *                            composer and the standalone-Synth bridge, so
 *                            every face agrees to the bit"      -- 0 tests
 *   dp_wfm_source_attach_frame  "called from the same two places for the same
 *                            reason"                            -- 0 tests
 *
 * A function whose entire purpose is agreement, with nothing asserting the
 * agreement, is the shape this campaign exists to find.
 */
static int
test_the_create_snr_seam (void)
{
  /* ── every non-dsss type passes through UNCHANGED, mode included ─────
     The pre-referral exists for dsss, and for a FRAMED PN-sourced type
     (built as BITS -- test_a_framed_pn_type_sends_its_frame). These
     sources are unframed. For the rest, touching either
     value here would silently move the noise of every composed source,
     and the generator's own conversion would then be applied twice. */
  {
    const int types[]
        = { DP_WFM_SYNTH_TONE, DP_WFM_SYNTH_NOISE,  DP_WFM_SYNTH_PN,
            DP_WFM_SYNTH_BPSK, DP_WFM_SYNTH_QPSK,   DP_WFM_SYNTH_CHIRP,
            DP_WFM_SYNTH_BITS, DP_WFM_SYNTH_SYMBOLS };
    const int modes[] = { 0, 1, 2, 3 };
    for (size_t t = 0; t < sizeof types / sizeof types[0]; t++)
      for (size_t m = 0; m < sizeof modes / sizeof modes[0]; m++)
        {
          dp_wfm_source_t s = { 0 };
          s.type            = types[t];
          s.sps             = 8;
          s.snr_mode        = modes[m];
          int    mode       = -1;
          double got        = dp_wfm_source_create_snr (&s, 1e6, 7.5, &mode);
          DP_REQUIRE_MSG (got == 7.5,
                          "a non-dsss source's SNR passes through");
          DP_REQUIRE_MSG (mode == modes[m],
                          "and so does its mode -- the conversion is for "
                          "dsss alone");
        }
  }

  /* ── a dsss source is pre-referred to fs, because create() cannot ────
     dp_wfm_synth_create() runs before the codes attach, so it cannot know the
     spreading factor its own esno would need. The composer does, and hands
     over an already-fs figure. Scored against the arithmetic the header
     states -- snr - 10log10(span) - not against dp_wfm_snr_over_fs(), which
     is the same conversion and would move with it. */
  {
    const size_t sf  = 8; /* chips per data symbol */
    const int    sps = 2; /* samples per chip      */
    /* burst: the span is sf*sps = 16 samples, so 10log10(16) = 12.0412 dB */
    dp_wfm_source_t b = { 0 };
    b.type            = DP_WFM_SYNTH_DSSS;
    b.sps             = sps;
    b.snr_mode        = 3; /* esno */
    b.data_code.len   = sf;
    int    mode       = -1;
    double got        = dp_wfm_source_create_snr (&b, 1e6, 9.0, &mode);
    DP_REQUIRE_MSG (mode == 1, "a dsss source is handed over as fs");
    DP_REQUIRE_MSG (dp_near (got, 9.0 - 12.041199826559248, 1e-9),
                    "burst span is sf*sps -- 9 dB Es/N0 over 16 samples is "
                    "-3.0412 dB over fs");

    /* continuous: the symbol clock is INDEPENDENT of the code, so the span
       is fs/symbol_rate, NOT sf*sps. The two coincide only in the
       synchronous case the continuous mode exists to avoid, so a fixture
       where they agree would prove nothing -- these deliberately differ. */
    dp_wfm_source_t c = b;
    c.symbol_rate     = 12500.0; /* fs/symbol_rate = 80 samples */
    mode              = -1;
    got               = dp_wfm_source_create_snr (&c, 1e6, 9.0, &mode);
    DP_REQUIRE_MSG (mode == 1, "continuous dsss too");
    DP_REQUIRE_MSG (dp_near (got, 9.0 - 19.030899869919434, 1e-9),
                    "continuous span is fs/symbol_rate (80), NOT sf*sps");
    DP_REQUIRE_MSG (
        !dp_near (9.0 - 19.030899869919434, 9.0 - 12.041199826559248, 1e-6),
        "precondition: the two spans give different answers here");
  }

  /* ── a CLEAN dsss source passes through, or the no-AWGN shortcut dies ─
     dp_wfm_synth_create() skips AWGN entirely at snr >=
     DP_WFM_SYNTH_SNR_CLEAN. Pre-referring a clean figure would push it below
     the threshold and make every clean dsss source pay for noise it did not
     ask for. */
  {
    dp_wfm_source_t s = { 0 };
    s.type            = DP_WFM_SYNTH_DSSS;
    s.sps             = 2;
    s.snr_mode        = 3;
    s.data_code.len   = 8;
    int    mode       = -1;
    double got
        = dp_wfm_source_create_snr (&s, 1e6, DP_WFM_SYNTH_SNR_CLEAN, &mode);
    DP_REQUIRE_MSG (got >= DP_WFM_SYNTH_SNR_CLEAN,
                    "a clean dsss source stays clean -- the no-AWGN "
                    "shortcut still applies");
  }
  return 0;
}

/* ── the two synth-construction faces agree, in C as well as Python ─────
 *
 * The claim is "every face agrees to the bit", and until now C deferred it
 * ("covered from Python, where that face actually lives") while Python's
 * own three-faces test compares kwargs-Composer, from_json and the CLI --
 * three spellings of the COMPOSER path. The standalone bridge was compared
 * with none of them. It is one memcmp; it belongs here.
 */
static int
test_the_two_faces_agree (void)
{
  const size_t    n = 512;
  float _Complex *a = malloc (n * sizeof *a);
  float _Complex *b = malloc (n * sizeof *b);
  DP_REQUIRE_MSG (a && b, "faces: alloc");

  const int types[]
      = { DP_WFM_SYNTH_TONE, DP_WFM_SYNTH_BPSK, DP_WFM_SYNTH_QPSK,
          DP_WFM_SYNTH_PN, DP_WFM_SYNTH_NOISE };
  for (size_t t = 0; t < sizeof types / sizeof types[0]; t++)
    for (int noisy = 0; noisy <= 1; noisy++)
      {
        dp_wfm_source_t s = { 0 };
        s.type            = types[t];
        s.sps             = 8;
        s.seed            = 5;
        s.pn_length       = 9;
        s.snr             = noisy ? 9.0 : 100.0;
        s.snr_mode        = noisy ? 3 : 0;

        dp_wfm_synth_state_t *comp = dp_wfm_compose_build_synth (
            &s, 1e6, n, s.freq, s.snr, s.f_end, 0, 0, 0);
        dp_wfm_synth_state_t *bridge = dp_wfm_source_to_synth (&s, 1e6);
        DP_REQUIRE_MSG (comp && bridge, "both faces build");
        dp_wfm_synth_steps (comp, a, n);
        dp_wfm_synth_steps (bridge, b, n);
        DP_REQUIRE_MSG (memcmp (a, b, n * sizeof *a) == 0,
                        "the composer's synth and the standalone bridge's "
                        "are byte-identical");
        /* and not vacuously: a noisy source must not be all zeros, and a
           signal source must not be silent */
        double p = 0.0;
        for (size_t i = 0; i < n; i++)
          p += (double)(crealf (a[i]) * crealf (a[i]));
        DP_REQUIRE_MSG (p > 0.0, "precondition: the face produced signal");
        dp_wfm_synth_destroy (comp);
        dp_wfm_synth_destroy (bridge);
      }
  /* ── a chirp: the span is declared, never read off the first block ────
   *
   * #1115. The bridge used to leave the span to dp_wfm_synth_steps()'s first
   * block, so the standalone face swept over whatever the caller read first.
   * A declared span must reach BOTH faces, and must beat the on-time. */
  {
    dp_wfm_source_t s          = { 0 };
    s.type                     = DP_WFM_SYNTH_CHIRP;
    s.freq                     = 1e5;
    s.f_end                    = 3e5;
    s.snr                      = 100.0;
    s.span                     = n / 4; /* deliberately not the on-time */
    dp_wfm_synth_state_t *comp = dp_wfm_compose_build_synth (
        &s, 1e6, n, s.freq, s.snr, s.f_end, 0, 0, 0);
    dp_wfm_synth_state_t *bridge = dp_wfm_source_to_synth (&s, 1e6);
    DP_REQUIRE_MSG (comp && bridge, "both faces build a declared chirp");
    DP_REQUIRE_MSG (comp->chirp_span == n / 4 && bridge->chirp_span == n / 4,
                    "the declared span beats the on-time on both faces");
    dp_wfm_synth_steps (comp, a, n);
    for (size_t off = 0; off < n; off += 16) /* chunked: must not matter */
      dp_wfm_synth_steps (bridge, b + off, 16);
    DP_REQUIRE_MSG (memcmp (a, b, n * sizeof *a) == 0,
                    "a declared chirp is byte-identical across faces and "
                    "read chunkings");
    dp_wfm_synth_destroy (comp);
    dp_wfm_synth_destroy (bridge);

    /* undeclared: the composer lends the on-time, the bridge has none */
    s.span = 0;
    comp   = dp_wfm_compose_build_synth (&s, 1e6, n, s.freq, s.snr, s.f_end, 0,
                                         0, 0);
    DP_REQUIRE_MSG (comp && comp->chirp_span == n,
                    "an undeclared span falls back to the on-time");
    dp_wfm_synth_destroy (comp);
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&s, 1e6),
                    "a standalone sweep with no span is refused, not guessed");
    s.f_end = s.freq; /* flat: no slope to lose */
    bridge  = dp_wfm_source_to_synth (&s, 1e6);
    DP_REQUIRE_MSG (bridge != NULL, "a flat chirp needs no span");
    dp_wfm_synth_destroy (bridge);
  }
  /* ── and the case where the shared helper actually DOES work ─────────
   *
   * The loop above uses types for which dp_wfm_source_create_snr is a
   * pass-through, so it cannot see the two faces drift: sabotaging the
   * bridge to skip the helper entirely left it green. A dsss source at a
   * data-symbol Es/N0 is where the pre-referral happens, and it is the only
   * shape that can catch that. Found by sabotage, which is what it is for.
   */
  {
    static const uint8_t code[8] = { 1, 0, 0, 1, 1, 0, 1, 0 };
    static const uint8_t pay[5]  = { 1, 0, 1, 1, 0 };
    dp_wfm_source_t      s       = { 0 };
    s.type                       = DP_WFM_SYNTH_DSSS;
    s.sps                        = 2;
    s.seed                       = 3;
    s.pn_length                  = 9;
    s.snr                        = 9.0;
    s.snr_mode                   = 3; /* esno: the pre-referral runs */
    s.acq_code.kind              = DP_WFM_SEQ_LITERAL;
    s.acq_code.bits              = code;
    s.acq_code.len               = sizeof code;
    s.acq_reps                   = 3;
    s.data_code.kind             = DP_WFM_SEQ_LITERAL;
    s.data_code.bits             = code;
    s.data_code.len              = sizeof code;
    s.data.kind                  = DP_WFM_SEQ_LITERAL;
    s.data.bits                  = pay;
    s.data.len                   = sizeof pay;
    /* A frame with a CRC-16 trailer: a description, since a source carries
       no CRC of its own. */
    dp_wfm_frame_desc_t fd;
    DP_REQUIRE (dp_wfm_source_common_frame (&s, NULL, 1, &fd) == 0);
    s.frame = &fd;

    float _Complex *da = malloc (n * sizeof *da);
    float _Complex *db = malloc (n * sizeof *db);
    DP_REQUIRE_MSG (da && db, "dsss faces: alloc");
    dp_wfm_synth_state_t *comp = dp_wfm_compose_build_synth (
        &s, 1e6, n, s.freq, s.snr, s.f_end, 0, 0, 0);
    dp_wfm_synth_state_t *bridge = dp_wfm_source_to_synth (&s, 1e6);
    DP_REQUIRE_MSG (comp && bridge, "both faces build a dsss burst");
    dp_wfm_synth_steps (comp, da, n);
    dp_wfm_synth_steps (bridge, db, n);
    DP_REQUIRE_MSG (memcmp (da, db, n * sizeof *da) == 0,
                    "the two faces agree on a dsss source, where the "
                    "shared SNR referral actually runs");
    /* precondition: the noise is really there, or the comparison is of two
       clean waveforms and the referral could not have shown up either way */
    double p = 0.0;
    for (size_t i = 0; i < n; i++)
      p += (double)(crealf (da[i]) * crealf (da[i])
                    + cimagf (da[i]) * cimagf (da[i]));
    DP_REQUIRE_MSG (p / (double)n > 1.5,
                    "precondition: the source is genuinely noisy, so the "
                    "referral is in the answer");
    dp_wfm_synth_destroy (comp);
    dp_wfm_synth_destroy (bridge);
    free (da);
    free (db);
  }

  free (a);
  free (b);
  return 0;
}

/* The bits an unspread source puts on the WIRE, read back off its samples:
 * the source's own synth (dp_wfm_compose_build_synth -- the one
 * construction path), clean, BPSK, the sign of every sps-th sample. A test
 * asserting on these observes the whole source path, whatever frame the
 * bridge built, rather than a private step inside it. The modulation is
 * forced to BPSK because the claim is about the bits, and BPSK is where the
 * sign IS the bit (0 -> +1, 1 -> -1). Returns @p n, or 0 if the source did
 * not build. */
static size_t
wire_bits (const dp_wfm_source_t *src, uint8_t *out, size_t n)
{
  dp_wfm_source_t s         = *src;
  s.modulation              = 1; /* bpsk */
  const size_t          sps = (s.sps < 1) ? 1u : (size_t)s.sps;
  dp_wfm_synth_state_t *sy = dp_wfm_compose_build_synth (&s, 1.0, n * sps, 0.0,
                                                         100.0, 0.0, 0, 0, 0);
  if (!sy)
    return 0;
  float _Complex *x = malloc (n * sps * sizeof *x);
  if (!x)
    {
      dp_wfm_synth_destroy (sy);
      return 0;
    }
  dp_wfm_synth_steps (sy, x, n * sps);
  for (size_t i = 0; i < n; i++)
    out[i] = crealf (x[i * sps]) < 0.0f ? 1u : 0u;
  free (x);
  dp_wfm_synth_destroy (sy);
  return n;
}

/* A CODED frame, described by name -- the shapes a `--frame FILE` carries,
 * written the way a caller writes one. The covers are 131.0-B-6's rule,
 * generalised past the CADU: a marker, a preamble and a sync word are
 * FOUND, so only the inner code covers them; the payload, its CRC and the
 * outer code's parity are the data group the outer code, the randomiser and
 * the interleaver reach over; stages are listed in APPLICATION order, the
 * interleaver last of the data-group stages so it is what the channel sees.
 * The sequences are borrowed; the marker's bits are static. Returns 0. */
typedef struct
{
  int                 asm_;    /* the 0x1ACFFC1D marker, first            */
  const dp_wfm_seq_t *pre;     /* preamble, or NULL                        */
  size_t              reps;    /* its repetitions                          */
  const dp_wfm_seq_t *sync;    /* sync word, or NULL                       */
  const dp_wfm_seq_t *payload; /* the payload: a data:LEN field this long,
                               its bits the source's data (#1718)      */
  int      crc;                /* CRC-16 over the payload                  */
  unsigned rs;                 /* outer code depth; 0 = none               */
  unsigned rand;               /* randomiser: 1 = 10.4.1, 2 = 10.4.2       */
  unsigned ilv, unit;          /* interleaver depth and unit bits          */
  int      conv;               /* inner code over every field              */
} coded_t;

static int
coded_frame (const coded_t *c, dp_wfm_frame_desc_t *d)
{
  static uint8_t marker[DP_CCSDS_TM_ASM_BITS];
  const char    *first = NULL;
  memset (d, 0, sizeof *d);
  if (c->asm_)
    {
      dp_ccsds_tm_asm_bits (marker);
      const dp_wfm_seq_t m = { .kind = DP_WFM_SEQ_LITERAL,
                               .bits = marker,
                               .len  = DP_CCSDS_TM_ASM_BITS };
      if (dp_wfm_frame_add_field (d, "asm", &m, 0u) < 0)
        return -1;
      first = "asm";
    }
  if (c->pre && c->reps)
    {
      if (dp_wfm_frame_add_field (d, "preamble", c->pre, c->reps) < 0)
        return -1;
      first = first ? first : "preamble";
    }
  if (c->sync)
    {
      if (dp_wfm_frame_add_field (d, "sync", c->sync, 0u) < 0)
        return -1;
      first = first ? first : "sync";
    }
  const dp_wfm_seq_t dq = { .kind = DP_WFM_SEQ_DATA, .len = c->payload->len };
  if (dp_wfm_frame_add_field (d, "payload", &dq, 0u) < 0)
    return -1;
  first = first ? first : "payload";
  if (c->crc && dp_wfm_frame_add_derived (d, "crc", DP_WFM_FRAME_CRC_BITS) < 0)
    return -1;
  if (c->rs
      && dp_wfm_frame_add_derived (d, "rs_parity",
                                   (size_t)DP_CCSDS_TM_RS_2E * c->rs * 8u)
             < 0)
    return -1;
  const char *last = c->rs ? "rs_parity" : (c->crc ? "crc" : "payload");
  int         st;
  if (c->crc
      && dp_wfm_frame_add_stage (d, DP_WFM_STAGE_CRC16, "payload", "crc") < 0)
    return -1;
  if (c->rs)
    {
      if ((st = dp_wfm_frame_add_stage (d, DP_WFM_STAGE_RS, "payload", last))
          < 0)
        return -1;
      d->stage[st].depth = c->rs;
    }
  if (c->rand)
    {
      if ((st = dp_wfm_frame_add_stage (d, DP_WFM_STAGE_RANDOMISE, "payload",
                                        last))
          < 0)
        return -1;
      d->stage[st].depth = c->rand;
    }
  if (c->ilv)
    {
      if ((st = dp_wfm_frame_add_stage (d, DP_WFM_STAGE_INTERLEAVE, "payload",
                                        last))
          < 0)
        return -1;
      d->stage[st].depth     = c->ilv;
      d->stage[st].unit_bits = c->unit;
    }
  if (c->conv)
    {
      if ((st = dp_wfm_frame_add_stage (d, DP_WFM_STAGE_CONV, first, last))
          < 0)
        return -1;
      d->stage[st].emit_num = 2u; /* rate 1/2 */
      d->stage[st].emit_den = 1u;
    }
  return 0;
}

/* ── a source EATS a frame the caller built ──────────────────────────
 * The frame builder already did everything asked of it -- named fields,
 * a caller's own bits at a position they choose, stages covering spans
 * they name, kernels looked up by kind. What it could not do was reach
 * wfmgen: dp_wfm_source_t restated 13 flat framing/coding fields, derived a
 * description from them, and offered no way to hand one in. So every new
 * coding type had to become another wfmgen flag rather than a stage.
 *
 * These pin the seam that fixes it, and the rule that came with it: a
 * carried description is the WHOLE frame, so a second spelling of part of
 * it beside it is refused rather than silently dropped. */
static int
test_a_source_carries_the_frame_a_caller_built (void)
{
  /* A field of the caller's own bits -- 0x5C5C, spelled bit by bit -- is
     the case the flat fields cannot express at all: they offer a preamble,
     a sync word and a payload, at fixed positions, and nothing else. */
  static uint8_t marker_bits[16];
  for (int i = 0; i < 16; i++)
    marker_bits[i] = (uint8_t)((0x5C5Cu >> (15 - i)) & 1u);
  static uint8_t payload_bits[24];
  for (int i = 0; i < 24; i++)
    payload_bits[i] = (uint8_t)(i & 1u);

  dp_wfm_seq_t marker  = { 0 };
  marker.kind          = DP_WFM_SEQ_LITERAL;
  marker.bits          = marker_bits;
  marker.len           = 16;
  dp_wfm_seq_t payload = { 0 };
  payload.kind         = DP_WFM_SEQ_LITERAL;
  payload.bits         = payload_bits;
  payload.len          = 24;

  /* The payload is the frame's data:LEN field, its bits the source's data
     (doppler#1718): a description says where the data goes, never what. */
  const dp_wfm_seq_t  dq = { .kind = DP_WFM_SEQ_DATA, .len = 24 };
  dp_wfm_frame_desc_t d;
  memset (&d, 0, sizeof d);
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_field (&d, "mark", &marker, 0u) == 0,
      "frame: dp_wfm_frame_add_field (&d, 'mark', &marker, 0u) == 0");
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_field (&d, "payload", &dq, 0u) == 1,
      "frame: dp_wfm_frame_add_field (&d, 'payload', &dq, 0u) == 1");
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, "payload", "payload")
          == 0,
      "frame: dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, 'payload', "
      "'payl");

  dp_wfm_source_t src = { 0 };
  src.type            = DP_WFM_SYNTH_BITS;
  src.pn_length       = 7;
  src.modulation      = 1; /* bpsk */
  src.sps             = 1;

  /* With nothing set the source is unframed -- the precondition that makes
     the next lines mean something rather than restating a default. */
  DP_REQUIRE_MSG (!dp_wfm_source_has_frame (&src),
                  "frame: !dp_wfm_source_has_frame (&src)");

  src.data  = payload;
  src.frame = &d;
  DP_REQUIRE_MSG (
      dp_wfm_source_has_frame (&src),
      "frame: dp_wfm_source_has_frame (&src)"); /* carried == framed */

  /* And the frame on the wire is the one handed in: the source's own synth
     emits exactly what the description assembles to. */
  dp_wfm_frame_desc_layout_t l;
  DP_REQUIRE (dp_wfm_frame_desc_layout (&d, &l) == 0);
  uint8_t want[64], got[64];
  DP_REQUIRE_MSG (l.out_bits <= sizeof want
                      && dp_wfm_frame_assemble_data (&d, NULL, payload_bits,
                                                     want, sizeof want)
                             == l.out_bits,
                  "the description assembles");
  DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) == NULL,
                  "a carried frame is honoured as given");
  DP_REQUIRE_MSG (wire_bits (&src, got, l.out_bits) == l.out_bits,
                  "the source builds");
  DP_REQUIRE_MSG (memcmp (got, want, l.out_bits) == 0,
                  "frame: the wire carries the caller's description, bit for "
                  "bit");

  /* ONE frame, said one way. A sync word or a CRC on the source is the
     retired spelling of part of the description (doppler#1617), refused by
     name whatever sits beside it -- the sentence names frame=. An unspread
     preamble beside a carried frame is a second spelling too. */
  src.retired_sync     = marker;
  const char *why_sync = dp_wfm_source_error (&src);
  DP_REQUIRE_MSG (
      why_sync == dp_wfm_why_retired_sync && strstr (why_sync, "frame="),
      "frame: a sync word on the source is refused, naming frame=");
  memset (&src.retired_sync, 0, sizeof src.retired_sync);
  src.retired_crc     = marker;
  const char *why_crc = dp_wfm_source_error (&src);
  DP_REQUIRE_MSG (why_crc == dp_wfm_why_retired_crc
                      && strstr (why_crc, "frame="),
                  "frame: so is a crc, whatever its value");
  memset (&src.retired_crc, 0, sizeof src.retired_crc);
  src.acq_code = marker;
  src.acq_reps = 2;
  DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) != NULL,
                  "frame: so is an unspread preamble");

  /* Drop the description and the same fields describe the COMMON frame --
     the flat path is untouched, which is what keeps every existing scene
     working. */
  src.frame = NULL;
  DP_REQUIRE_MSG (dp_wfm_source_has_frame (&src),
                  "frame: a preamble alone frames the common frame");
  DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) == NULL,
                  "frame: and it builds");

  /* A carried frame of FIXED bits -- no data:LEN field, so no data source
     -- is a FINITE source of one frame, sent once (doppler#1718 deleted the
     cycle): the run is the frame, whatever count is given beside it, and
     more of it is repeats, each from its first bit. */
  {
    dp_wfm_frame_desc_t fixed;
    memset (&fixed, 0, sizeof fixed);
    DP_REQUIRE (dp_wfm_frame_add_field (&fixed, "mark", &marker, 0u) == 0
                && dp_wfm_frame_add_field (&fixed, "payload", &payload, 0u)
                       == 1);
    dp_wfm_source_t once = { 0 };
    once.type            = DP_WFM_SYNTH_BITS;
    once.pn_length       = 7;
    once.modulation      = 1;
    once.sps             = 1;
    once.snr             = 200.0;
    once.frame           = &fixed;
    DP_REQUIRE_MSG (dp_wfm_source_error (&once) == NULL,
                    "a carried frame of fixed bits needs no data source");
    enum
    {
      FB = 16 + 24 /* mark + payload */
    };
    DP_CHECK_MSG (dp_wfm_source_data_frames (&once) == 1
                      && dp_wfm_source_data_samples (&once, 1e6, 1) == FB,
                  "it is a finite source of one frame");
    /* A count beside it is refused, not dropped (doppler#1729). */
    {
      dp_wfm_segment_t seg = {
        .sources = &once, .n_sources = 1, .fs = 1e6, .num_samples = 3 * FB
      };
      DP_CHECK_MSG (dp_wfm_scene_error (&seg, 1, 0, 0)
                        == dp_wfm_why_count_derived,
                    "a count beside a fixed frame is refused");
    }
    for (size_t reps = 1; reps <= 2; reps++)
      {
        dp_wfm_segment_t seg
            = { .sources = &once, .n_sources = 1, .fs = 1e6, .repeats = reps };
        dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
        DP_REQUIRE (c != NULL);
        float _Complex y[3 * FB];
        size_t n = 0, got;
        while ((got = dp_wfm_compose_execute (c, y + n, 3 * FB - n)) > 0)
          n += got;
        dp_wfm_compose_destroy (c);
        int sent = n == reps * FB;
        for (size_t i = 0; i < n; i++)
          sent &= cabsf (y[i]) > 0.5f;
        if (reps == 2)
          sent &= memcmp (y, y + FB, FB * sizeof *y) == 0;
        DP_CHECK_MSG (sent, "the run is the frame -- once, or once a "
                            "repeat -- and never the count given beside it");
      }
    /* So a scene that GIVES a count beside it is refused, naming repeats,
       as for any finite source: the face that can tell a count given from
       its default says so. */
    const char             *why = NULL;
    dp_wfm_compose_state_t *bad = dp_wfm_compose_from_json_why (
        "{\"segments\":[{\"type\":\"bits\",\"fs\":1e6,"
        "\"num_samples\":64,\"frame\":{\"fields\":"
        "[{\"name\":\"a\",\"spec\":\"1010\"}]}}]}",
        &why);
    DP_CHECK_MSG (bad == NULL && why && strstr (why, "repeats"),
                  "a scene's count beside a fixed frame is refused, naming "
                  "repeats");
    dp_wfm_compose_destroy (bad);
  }

  printf ("  a source carries the frame a caller built\n");
  return 0;
}

/* The scene JSON carries a description across, in BOTH directions.
 *
 * A carried frame that the spec cannot write is a frame Python and
 * `--from-file` cannot reach, and one the spec writes but cannot read back is
 * worse: `--record` then `--from-file` rebuilds the DERIVED frame, silently,
 * and the capture nobody can reproduce looks exactly like one that works.
 *
 * Two kinds of assertion, because they catch different failures and neither
 * subsumes the other.
 *
 * Field-by-field catches a value mangled in transit. The byte-identical
 * emit -> parse -> emit catches a key the READER has no line for: the value
 * regresses to its default, the second emit writes something different, and
 * the strings diverge. That is why one stage below carries a non-zero
 * `depth`/`unit_bits` that no field assert reads back -- with every
 * uncompared key sitting at 0 the re-emit could not fail and would be
 * decoration. Sabotage-checked: a parser that drops "depth" is caught HERE
 * and by nothing else in this test.
 *
 * What the re-emit does NOT catch, measured rather than assumed: a key the
 * WRITER alone adds. Both emissions write it, so the strings still match and
 * every assert here passes. `additionalProperties: false` in
 * docs/schema/wfmgen.schema.json is what refuses an undeclared key, checked
 * by test_schema.py against real --record output. */
static int
test_a_carried_frame_survives_the_scene_json (void)
{
  static const uint8_t marker_bits[8] = { 1, 0, 1, 0, 1, 1, 0, 0 };

  static const uint8_t payload_bits[16]
      = { 1, 1, 0, 0, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 1 };

  dp_wfm_seq_t marker = { 0 };
  marker.kind         = DP_WFM_SEQ_LITERAL;
  marker.bits         = marker_bits;
  marker.len          = 8;

  dp_wfm_seq_t payload = { 0 };
  payload.kind         = DP_WFM_SEQ_LITERAL;
  payload.bits         = payload_bits;
  payload.len          = 16;

  /* A GENERATED field, so the seq marshaling this reuses is exercised too:
     the parameters cross, not a million-symbol run. */
  dp_wfm_seq_t code = { 0 };
  code.kind         = DP_WFM_SEQ_PN;
  code.len          = 31;
  code.reg_bits     = 5;
  code.poly         = 0x12u;
  code.seed         = 1u;
  code.lfsr         = 0;

  dp_wfm_frame_desc_t d;
  memset (&d, 0, sizeof d);
  DP_REQUIRE_MSG (dp_wfm_frame_add_field (&d, "mark", &marker, 0u) == 0,
                  "json-frame: add_field mark == 0");
  DP_REQUIRE_MSG (dp_wfm_frame_add_field (&d, "code", &code, 0u) == 1,
                  "json-frame: add_field code == 1");
  DP_REQUIRE_MSG (dp_wfm_frame_add_derived (&d, "check", 16u) == 2,
                  "json-frame: add_derived check == 2");
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, "code", "check") == 0,
      "json-frame: add_stage crc16 == 0");
  /* A second named kind, renderable, so this scene is one the composer
     accepts; the caller's-own-kind case is its own block after this one. */
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "mark", "check")
          == 1,
      "json-frame: add_stage randomise == 1");
  /* A stage carrying NON-ZERO geometry, and deliberately geometry no assert
     below reads back field-by-field. That is what gives the byte-identical
     re-emit something to catch that nothing else here would: a parser that
     drops "depth" leaves it at its 0 default, the second emit then OMITS the
     key, and only the string comparison notices. With every uncompared key
     sitting at 0 the re-emit could not fail, and would be decoration. */
  DP_REQUIRE_MSG (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_INTERLEAVE, "mark", "check")
          == 2,
      "json-frame: add_stage interleave == 2");
  /* depth x unit_bits must divide the 55 bits it covers (8 + 31 + 16), or
     the interleaver refuses and -- since the composer builds each source at
     create -- so does the scene. 5 x 11 keeps both keys non-zero. */
  d.stage[2].depth     = 5u;
  d.stage[2].unit_bits = 11u;
  /* The payload: a data:LEN field, filled from the source's data
     (doppler#1718). Last, and outside every stage's cover, so the covers
     and the interleaver's geometry above stay what they say. */
  const dp_wfm_seq_t dq = { .kind = DP_WFM_SEQ_DATA, .len = 16 };
  DP_REQUIRE_MSG (dp_wfm_frame_add_field (&d, "payload", &dq, 0u) == 3,
                  "json-frame: add_field payload == 3");

  /* BITS rather than BPSK: a bits source's payload is the literal it was
     given, and a payload that did not survive the round trip would make the
     reject below fire for the wrong reason. */
  dp_wfm_source_t src = { .type      = DP_WFM_SYNTH_BITS,
                          .freq      = 0.0,
                          .snr       = 40.0,
                          .snr_mode  = 0,
                          .seed      = 1,
                          .sps       = 4,
                          .pn_length = 7 };
  /* The description is the whole frame; the bits its data:LEN field
     carries are the source's data. */
  src.frame = &d;
  src.data  = payload;
  dp_wfm_segment_t seg
      = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 256 };

  char *js1 = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (js1, "json-frame: to_json");
  DP_REQUIRE_MSG (strstr (js1, "\"frame\""),
                  "json-frame: the spec carries a \"frame\" key");
  /* A named kind reads as its name, a caller's own as its number. */
  DP_REQUIRE_MSG (strstr (js1, "\"crc16\""),
                  "json-frame: a named kind is written by NAME");
  /* (the caller's own kind: see the block after this one) */

  dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (js1);
  DP_REQUIRE_MSG (c, "json-frame: from_json");

  size_t                  n  = 0;
  int                     rp = 0, ct = 0;
  const dp_wfm_segment_t *gs = dp_wfm_compose_segments (c, &n, &rp, &ct);
  DP_REQUIRE_MSG (gs && n == 1 && gs[0].n_sources == 1,
                  "json-frame: one segment, one source came back");
  const dp_wfm_frame_desc_t *g = gs[0].sources[0].frame;
  DP_REQUIRE_MSG (g, "json-frame: the parsed source CARRIES a description");

  DP_REQUIRE_MSG (g->n_fields == d.n_fields && g->n_stages == d.n_stages,
                  "json-frame: field and stage counts survive");
  DP_REQUIRE_MSG (strcmp (g->field[0].name, "mark") == 0
                      && strcmp (g->field[1].name, "code") == 0
                      && strcmp (g->field[2].name, "check") == 0,
                  "json-frame: field names survive");
  DP_REQUIRE_MSG (g->field[0].seq.kind == DP_WFM_SEQ_LITERAL
                      && g->field[0].seq.len == 8
                      && memcmp (g->field[0].seq.bits, marker_bits, 8) == 0,
                  "json-frame: a literal field's BITS survive");
  DP_REQUIRE_MSG (
      g->field[1].seq.kind == DP_WFM_SEQ_PN && g->field[1].seq.len == 31
          && g->field[1].seq.reg_bits == 5 && g->field[1].seq.poly == 0x12u
          && g->field[1].seq.seed == 1u,
      "json-frame: a generated field's PARAMETERS survive");
  DP_REQUIRE_MSG (g->field[2].bits == 16u
                      && g->field[2].derived_by == d.field[2].derived_by,
                  "json-frame: a derived field's length and producer survive");
  DP_REQUIRE_MSG (g->stage[0].kind == DP_WFM_STAGE_CRC16
                      && g->stage[1].kind == DP_WFM_STAGE_RANDOMISE,
                  "json-frame: every named kind survives");
  DP_REQUIRE_MSG (g->stage[0].first_field == d.stage[0].first_field
                      && g->stage[0].n_fields == d.stage[0].n_fields
                      && g->stage[1].first_field == d.stage[1].first_field
                      && g->stage[1].n_fields == d.stage[1].n_fields,
                  "json-frame: every stage's COVER survives");

  /* The one that catches a key with only one direction wired. */
  char *js2 = dp_wfm_spec_to_json (gs, n, rp, ct, 0, 0.0);
  DP_REQUIRE_MSG (js2, "json-frame: re-emit");
  DP_REQUIRE_MSG (strcmp (js1, js2) == 0,
                  "json-frame: emit -> parse -> emit is byte-identical");

  free (js2);
  dp_wfm_compose_destroy (c);
  free (js1);

  /* A kind doppler has NEVER heard of. The wire form carries it -- as an
     integer, the case a name-only encoding could not carry at all -- but a
     composer runs only the built-in and ccsds_tm kernels, so a scene naming
     it can never render. Since doppler#1590 that is refused at create rather
     than accepted and rendered as a silent gap: both halves are pinned. */
  {
    dp_wfm_frame_desc_t du = d;
    du.stage[1].kind       = DP_WFM_STAGE_USER + 1u;
    dp_wfm_source_t su     = src;
    su.frame               = &du;
    dp_wfm_segment_t sgu   = seg;
    sgu.sources            = &su;
    char *ju               = dp_wfm_spec_to_json (&sgu, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (
        ju && strstr (ju, "4097"),
        "json-frame: a caller's own kind is written as its integer");
    DP_REQUIRE_MSG (dp_wfm_compose_from_json (ju) == NULL,
                    "json-frame: a kind with no kernel is refused at create");
    free (ju);
  }

  /* Each reject below differs from THIS scene by exactly one thing: the
     frame defect under test. Asserting the control PARSES is what stops
     them passing for an unrelated reason. */
#define FRAME_SCENE(FR)                                                       \
  "{\"segments\":[{\"type\":\"bits\",\"fs\":1e6,\"data\":\"1010\","           \
  "\"frame\":" FR "}]}"

  dp_wfm_compose_state_t *ctl = dp_wfm_compose_from_json (
      FRAME_SCENE ("{\"fields\":[{\"name\":\"a\",\"spec\":\"data:4\"}]}"));
  DP_REQUIRE_MSG (ctl, "json-frame: the control scene parses");
  dp_wfm_compose_destroy (ctl);

  /* A kind this build does not know is REFUSED, not defaulted -- kind 0 is
     crc16, so a reader that fell back would turn a typo into a CRC stage. */
  DP_REQUIRE_MSG (!dp_wfm_compose_from_json (FRAME_SCENE (
                      "{\"fields\":[{\"name\":\"a\",\"spec\":\"data:4\"}],"
                      "\"stages\":[{\"kind\":\"crc32\",\"n_fields\":1}]}")),
                  "json-frame: an unknown stage NAME is refused");
  /* A field's bits are ONE Field, "spec"; the keys it replaced are
     refused by name rather than read beside it. */
  DP_REQUIRE_MSG (!dp_wfm_compose_from_json (FRAME_SCENE (
                      "{\"fields\":[{\"name\":\"a\",\"lit\":\"1010\"}]}")),
                  "json-frame: a field's retired \"lit\" key is refused");
#undef FRAME_SCENE

  printf ("  a carried frame survives the scene json\n");
  return 0;
}

/* ── a framed bpsk/qpsk/pn puts its FRAME on the wire (doppler#1616) ────
 *
 * gh-762 made the PN-sourced types frameable: `frame_modulation()` names
 * their mapping and `dp_wfm_source_frame_error()` passes them. But the
 * synth was created with the source's own type, and `set_bits` is a no-op
 * for anything but a BITS synth -- so the frame was assembled, handed over
 * and dropped, and the waveform was the LFSR stream. No test read one back
 * off the wire.
 *
 * The truth for bpsk is the issue's own reproduction, read off the CLI's
 * `--type bits --modulation bpsk` twin: Barker-13 | 10110011 | CRC-16. For
 * every type the twin is `bits` with the modulation the type names, sample
 * for sample, on BOTH construction faces -- clean, and noisy in the type's
 * own SNR reference, so the noise a framed bpsk gets is still Es/N0.
 */
static int
test_a_framed_pn_type_sends_its_frame (void)
{
  static const uint8_t barker[13] = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1 };
  static const uint8_t pay[8]     = { 1, 0, 1, 1, 0, 0, 1, 1 };
  static const char    want[]     = "1111100110101101100110111011001001000";
  const size_t         nw         = sizeof want - 1u; /* 13 + 8 + 16 */

  dp_wfm_source_t src = { 0 };
  src.type            = DP_WFM_SYNTH_BPSK;
  src.sps             = 1;
  src.seed            = 5;
  src.pn_length       = 7;
  src.snr             = 100.0;
  src.data.kind       = DP_WFM_SEQ_LITERAL;
  src.data.bits       = pay;
  src.data.len        = sizeof pay;
  /* Barker-13 | payload | CRC-16: a frame DESCRIPTION, since a source
     carries neither a sync word nor a CRC of its own. */
  const dp_wfm_seq_t barker_seq
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = barker, .len = sizeof barker };
  dp_wfm_frame_desc_t fd;
  DP_REQUIRE (dp_wfm_source_common_frame (&src, &barker_seq, 1, &fd) == 0);
  src.frame = &fd;
  DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) == NULL,
                  "precondition: a framed bpsk is a shape the rule accepts");

  uint8_t got[64];
  DP_REQUIRE_MSG (wire_bits (&src, got, nw) == nw, "framed bpsk builds");
  int same = 1;
  for (size_t i = 0; i < nw; i++)
    same &= (got[i] == (uint8_t)(want[i] - '0'));
  DP_CHECK_MSG (same, "a framed --type bpsk sends Barker-13 | payload | "
                      "CRC-16 -- the frame, not its own PN stream (#1616)");

  const size_t    n = 4u * nw * 4u; /* four frames at sps 4 */
  float _Complex *a = malloc (n * sizeof *a);
  float _Complex *b = malloc (n * sizeof *b);
  DP_REQUIRE_MSG (a && b, "framed pn: alloc");
  const struct
  {
    int type, modulation;
  } T[] = { { DP_WFM_SYNTH_BPSK, 1 },
            { DP_WFM_SYNTH_QPSK, 2 },
            { DP_WFM_SYNTH_PN, 1 } };
  for (size_t t = 0; t < sizeof T / sizeof T[0]; t++)
    for (int noisy = 0; noisy <= 2; noisy++)
      {
        /* clean; noisy in auto (Es/N0 for bpsk/qpsk, fs for pn -- a BITS
           synth's own auto is fs); noisy in Eb/No, where qpsk's two bits
           per symbol count and a BITS synth's one would not. */
        dp_wfm_source_t s = src;
        s.type            = T[t].type;
        s.sps             = 4;
        s.snr             = noisy ? 9.0 : 100.0;
        s.snr_mode        = noisy == 2 ? 2 : 0;

        /* The twin: the same frame as a `bits` source with the mapping the
           type names, its noise stated over fs -- what the TYPE's own
           reference resolves to, through the shared conversion. */
        dp_wfm_source_t tw = s;
        tw.type            = DP_WFM_SYNTH_BITS;
        tw.modulation      = T[t].modulation;
        tw.snr_mode        = noisy ? 1 : 0;
        tw.snr = noisy ? dp_wfm_snr_over_fs (s.snr_mode, s.type, s.sps, 0, 0.0,
                                             s.snr)
                       : 100.0;

        dp_wfm_synth_state_t *twin = dp_wfm_compose_build_synth (
            &tw, 1e6, n, 0.0, tw.snr, 0.0, 0, 0, 0);
        dp_wfm_synth_state_t *comp = dp_wfm_compose_build_synth (
            &s, 1e6, n, 0.0, s.snr, 0.0, 0, 0, 0);
        dp_wfm_synth_state_t *bridge = dp_wfm_source_to_synth (&s, 1e6);
        DP_REQUIRE_MSG (twin && comp && bridge, "framed pn: all build");

        dp_wfm_synth_steps (twin, a, n);
        dp_wfm_synth_steps (comp, b, n);
        DP_CHECK_MSG (memcmp (a, b, n * sizeof *a) == 0,
                      "composer: a framed bpsk/qpsk/pn is its `bits` twin, "
                      "sample for sample, noise included");
        dp_wfm_synth_steps (bridge, b, n);
        DP_CHECK_MSG (memcmp (a, b, n * sizeof *a) == 0,
                      "standalone: and so is the bridge's synth");
        dp_wfm_synth_destroy (twin);
        dp_wfm_synth_destroy (comp);
        dp_wfm_synth_destroy (bridge);
      }

  /* An UNFRAMED bpsk -- no frame, no data source -- keeps its PN stream:
     the switch is the frame's, not the type's. A bridge that made every
     bpsk a BITS synth would pass everything above and silence every
     unframed PN source. */
  {
    dp_wfm_source_t u = src;
    u.frame           = NULL;
    memset (&u.data, 0, sizeof u.data);
    DP_REQUIRE (!dp_wfm_source_has_frame (&u));
    DP_CHECK_MSG (dp_wfm_source_synth_type (&u) == DP_WFM_SYNTH_BPSK,
                  "an unframed bpsk is built as a bpsk, not a bits synth");
    DP_REQUIRE (wire_bits (&u, got, 32) == 32);
    int varies = 0;
    for (size_t i = 1; i < 32; i++)
      varies |= got[i] != got[0];
    DP_CHECK_MSG (varies, "and it sends its own PN stream, not silence");
  }
  free (a);
  free (b);
  printf ("  a framed bpsk/qpsk/pn sends its frame\n");
  return 0;
}

/* dp_wfm_frame_from_json / dp_wfm_frame_free, called directly: the entry
 * point `wfmgen --frame FILE` uses, which the scene tests above reach only
 * through the reader they share. Each check is a header claim (D13). */
static int
test_frame_from_json_directly (void)
{
  /* Every stage kind by name, each key it may carry, and a derived field. */
  static const char full[]
      = "{\"fields\":[{\"name\":\"asm\",\"spec\":\"0x1ACFFC1D\"},"
        "{\"name\":\"data\",\"spec\":\"pn:31:5*4\"},"
        "{\"name\":\"crc\",\"bits\":16,\"derived_by\":1}],"
        "\"stages\":[{\"kind\":\"crc16\",\"first_field\":1,\"n_fields\":2},"
        "{\"kind\":\"rs\",\"first_field\":1,\"n_fields\":1,\"depth\":1},"
        "{\"kind\":\"randomise\",\"first_field\":1,\"n_fields\":2},"
        "{\"kind\":\"interleave\",\"first_field\":1,\"n_fields\":1,"
        "\"depth\":4,\"unit_bits\":31},"
        "{\"kind\":\"conv\",\"first_field\":0,\"n_fields\":3,"
        "\"emit_num\":2,\"emit_den\":1}]}";
  const char          *why = "unset";
  dp_wfm_frame_desc_t *d   = dp_wfm_frame_from_json (full, &why);
  DP_REQUIRE_MSG (d != NULL, "frame_from_json: a full description reads");
  DP_CHECK_MSG (why == NULL, "frame_from_json: success leaves why NULL");
  DP_CHECK_MSG (d->n_fields == 3 && d->n_stages == 5,
                "frame_from_json: three fields, five stages");
  DP_CHECK_MSG (d->field[0].seq.kind == DP_WFM_SEQ_LITERAL
                    && d->field[0].seq.len == 32 && d->field[0].seq.bits,
                "frame_from_json: a literal spec owns its bits");
  DP_CHECK_MSG (d->field[1].seq.kind == DP_WFM_SEQ_PN && d->field[1].reps == 4,
                "frame_from_json: a generated spec keeps its *REPS");
  DP_CHECK_MSG (d->field[2].bits == 16 && d->field[2].derived_by == 1,
                "frame_from_json: a derived field is bits + derived_by");
  DP_CHECK_MSG (d->stage[0].kind == DP_WFM_STAGE_CRC16
                    && d->stage[1].kind == DP_WFM_STAGE_RS
                    && d->stage[2].kind == DP_WFM_STAGE_RANDOMISE
                    && d->stage[3].kind == DP_WFM_STAGE_INTERLEAVE
                    && d->stage[4].kind == DP_WFM_STAGE_CONV,
                "frame_from_json: all five kinds read by name");
  DP_CHECK_MSG (d->stage[3].depth == 4 && d->stage[3].unit_bits == 31,
                "frame_from_json: depth and unit_bits");
  DP_CHECK_MSG (d->stage[4].emit_num == 2 && d->stage[4].emit_den == 1,
                "frame_from_json: emit_num and emit_den");
  dp_wfm_frame_free (d); /* bits and all: LSan holds it under test-asan */

  /* Reading is not laying out: a derived field that is not the last of its
     producer's cover is an invariant of the LAYOUT (wfm_frame.h), so this
     description reads, and does not lay out. */
  d = dp_wfm_frame_from_json (
      "{\"fields\":[{\"name\":\"crc\",\"bits\":16,\"derived_by\":1},"
      "{\"name\":\"data\",\"spec\":\"pn:31:5\"}],"
      "\"stages\":[{\"kind\":\"crc16\",\"first_field\":0,"
      "\"n_fields\":2}]}",
      NULL);
  dp_wfm_frame_desc_layout_t lay;
  DP_CHECK_MSG (d != NULL && dp_wfm_frame_desc_layout (d, &lay) != 0,
                "frame_from_json: a description that will not lay out "
                "still reads");
  dp_wfm_frame_free (d); /* bits and all: LSan holds it under test-asan */

  /* A caller's own kind, by number. */
  d = dp_wfm_frame_from_json ("{\"fields\":[{\"spec\":\"1010\"}],"
                              "\"stages\":[{\"kind\":4097,\"n_fields\":1}]}",
                              NULL);
  DP_CHECK_MSG (d && d->stage[0].kind == DP_WFM_STAGE_USER + 1u,
                "frame_from_json: a numeric kind reads as that kind");
  dp_wfm_frame_free (d);

  /* Not a frame object: NULL, each with a static reason. */
  static const char *const not_frame[]
      = { "[]", "garbage", "{\"fields\":{}}",
          "{\"fields\":[{\"spec\":\"2\"}]}", NULL };
  for (size_t i = 0; i < sizeof not_frame / sizeof *not_frame; i++)
    {
      const char *w1 = NULL, *w2 = NULL;
      DP_CHECK_MSG (dp_wfm_frame_from_json (not_frame[i], &w1) == NULL,
                    not_frame[i] ? not_frame[i] : "(NULL text)");
      (void)dp_wfm_frame_from_json (not_frame[i], &w2);
      DP_CHECK_MSG (w1 != NULL && w1 == w2,
                    not_frame[i] ? not_frame[i] : "(NULL text) has a reason");
      DP_CHECK_MSG (dp_wfm_frame_from_json (not_frame[i], NULL) == NULL,
                    "frame_from_json: why may be NULL");
    }
  dp_wfm_frame_free (NULL); /* NULL is a no-op */

  /* The header's @code example, as written. */
  {
    const char          *why;
    dp_wfm_frame_desc_t *ex = dp_wfm_frame_from_json (
        "{\"fields\": [{\"name\": \"sync\", \"spec\": \"0x1ACFFC1D\"},"
        "              {\"name\": \"data\", \"spec\": \"pn:31:5*4\"}]}",
        &why);
    DP_CHECK_MSG (ex && ex->n_fields == 2 && ex->field[1].reps == 4,
                  "frame_from_json @code: two fields, the second *4");
    dp_wfm_frame_free (ex);
    dp_wfm_frame_free (dp_wfm_frame_from_json ("{\"fields\": []}", NULL));
  }
  printf ("  dp_wfm_frame_from_json reads, refuses and frees\n");
  return 0;
}

/* dp_wfm_source_bits_refuse_text: a source's bit field takes bits, so its
 * text face always refuses, with one reason naming field_bits(). */
static int
test_source_bits_refuse_text (void)
{
  uint8_t     out[4] = { 7, 7, 7, 7 };
  const char *why    = NULL;
  DP_CHECK_MSG (dp_wfm_source_bits_refuse_text ("0101", out, sizeof out, &why)
                    == 0,
                "bits_refuse_text: valid Field text is still refused");
  DP_CHECK_MSG (why && strstr (why, "field_bits()"),
                "bits_refuse_text: the reason names field_bits()");
  DP_CHECK_MSG (out[0] == 7 && out[3] == 7,
                "bits_refuse_text: nothing is written");
  DP_CHECK_MSG (dp_wfm_source_bits_refuse_text ("", NULL, 0, NULL) == 0,
                "bits_refuse_text: why may be NULL");
  /* The header's @code example, as written. */
  {
    const char *w;
    size_t      n = dp_wfm_source_bits_refuse_text ("0101", NULL, 0, &w);
    DP_CHECK_MSG (n == 0 && strstr (w, "field_bits()"),
                  "bits_refuse_text @code: n == 0, why names field_bits()");
  }
  printf ("  dp_wfm_source_bits_refuse_text refuses every str\n");
  return 0;
}

/* dp_wfm_frame_refuse_text: `frame=` takes a description, so its text face
 * refuses, naming the object forms and the scene's "frame" key. */
static int
test_frame_refuse_text (void)
{
  const char *why = NULL;
  DP_CHECK_MSG (dp_wfm_frame_refuse_text ("{\"fields\": []}", &why) == NULL,
                "frame_refuse_text: a valid description's text is refused");
  DP_CHECK_MSG (why && strstr (why, "FrameDesc")
                    && strstr (why, "\"frame\" key"),
                "frame_refuse_text: the reason names the object and the key");
  DP_CHECK_MSG (dp_wfm_frame_refuse_text ("x", NULL) == NULL,
                "frame_refuse_text: why may be NULL");
  /* The header's @code example, as written. */
  {
    const char          *w;
    dp_wfm_frame_desc_t *d = dp_wfm_frame_refuse_text ("{\"fields\": []}", &w);
    DP_CHECK_MSG (d == NULL && strstr (w, "FrameDesc"),
                  "frame_refuse_text @code: NULL, why names FrameDesc");
  }
  printf ("  dp_wfm_frame_refuse_text refuses every str\n");
  return 0;
}

/* The CCSDS 415.1-B-1 description through a scene file. All four of its count
 * keys are non-zero, so one that is not written or not read changes the length
 * sent, and the CRC covers that wrong length and passes: only the bits show
 * it. */
static int
test_frame_count_json (void)
{
  dp_ccsds_415_frame_t       f;
  dp_wfm_frame_desc_layout_t lay;
  uint8_t                    data[8 * 17];
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 17, NULL) == 0);
  DP_REQUIRE (dp_wfm_frame_set_marker (&f.desc, "start") == 0);
  DP_REQUIRE (dp_wfm_frame_desc_layout (&f.desc, &lay) == 0);
  for (size_t i = 0; i < sizeof data; i++)
    data[i] = (uint8_t)(i % 3 == 0);
  const size_t n     = lay.frame_bits;
  uint8_t     *sent  = calloc (n, 1);
  uint8_t     *again = calloc (n, 1);
  DP_REQUIRE (sent && again);
  DP_REQUIRE (dp_wfm_frame_assemble_data (&f.desc, NULL, data, sent, n) == n);

  char                *text = dp_wfm_frame_to_json (&f.desc);
  dp_wfm_frame_desc_t *back = dp_wfm_frame_from_json (text, NULL);
  DP_REQUIRE_MSG (back != NULL, "the 415 description reads back from JSON");
  const int k = dp_wfm_frame_field_index (&f.desc, "length");
  DP_REQUIRE (k >= 0 && dp_wfm_frame_field_index (back, "length") == k);
  const dp_wfm_field_t *a = &f.desc.field[k], *b = &back->field[k];
  DP_CHECK_MSG (a->count_first && a->count_fields && a->count_unit
                    && a->count_offset < 0,
                "every count key is in play, the offset negative");
  DP_CHECK (
      b->count_first == a->count_first && b->count_fields == a->count_fields
      && b->count_unit == a->count_unit && b->count_offset == a->count_offset);
  unsigned marked = 0, fixed = 0;
  for (unsigned i = 0; i < f.desc.n_fields; i++)
    {
      DP_CHECK_MSG (back->field[i].marker == f.desc.field[i].marker
                        && back->field[i].fixed == f.desc.field[i].fixed,
                    "the receiver's two marks come back on their fields");
      marked += f.desc.field[i].marker;
      fixed += f.desc.field[i].fixed;
    }
  DP_CHECK (marked == 1u && fixed == 2u);
  DP_CHECK_MSG (dp_wfm_frame_assemble_data (back, NULL, data, again, n) == n
                    && memcmp (sent, again, n) == 0,
                "and sends the same bits, the length included");
  unsigned v = 0;
  for (size_t i = 0; i < lay.field_bits[k]; i++)
    v = 2u * v + again[lay.field_off[k] + i];
  DP_CHECK_MSG (v == 5u + 17u + 2u - 1u, "octets of the frame, minus one");
  dp_wfm_frame_free (back);
  free (text);
  free (sent);
  free (again);

  /* An offset an int cannot hold exactly is refused, in its own words. */
  static const char *const bad[] = { "-1.5", "3000000000", "-3000000000" };
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
    {
      char        json[256];
      const char *why = NULL;
      snprintf (json, sizeof json,
                "{\"fields\":[{\"name\":\"n\",\"bits\":8,"
                "\"count_fields\":2,\"count_offset\":%s},"
                "{\"name\":\"d\",\"spec\":\"1010\"}]}",
                bad[i]);
      DP_CHECK_MSG (dp_wfm_frame_from_json (json, &why) == NULL && why
                        && strstr (why, "count_offset"),
                    bad[i]);
    }
  printf ("  a count field reads back from JSON and sends the same bits\n");
  return 0;
}

/* dp_wfm_frame_to_json / _copy: with dp_wfm_frame_from_json, the three a
 * binding's owned-pointer field calls (just-makeit#1711), each pinned on the
 * header's claims. */
static int
test_frame_to_json_copy (void)
{
  static const char full[]
      = "{\"fields\":[{\"name\":\"asm\",\"spec\":\"0x1ACFFC1D\"},"
        "{\"name\":\"data\",\"spec\":\"pn:31:5*4\"},"
        "{\"name\":\"crc\",\"bits\":16,\"derived_by\":1}],"
        "\"stages\":[{\"kind\":\"crc16\",\"first_field\":1,"
        "\"n_fields\":2}]}";

  dp_wfm_frame_desc_t *d = dp_wfm_frame_from_json (full, NULL);
  DP_REQUIRE_MSG (d != NULL && d->n_fields == 3 && d->n_stages == 1,
                  "frame_to_json: the description under test reads");

  /* to_json is the scene writer's text, and it reads back to itself. */
  char *once = dp_wfm_frame_to_json (d);
  DP_REQUIRE_MSG (once != NULL, "frame_to_json: a description writes");
  DP_CHECK_MSG (strstr (once, "\"name\":\"asm\"")
                    && strstr (once, "\"derived_by\":1")
                    && strstr (once, "\"kind\":\"crc16\""),
                "frame_to_json: fields, a derived field and the stage");
  dp_wfm_frame_desc_t *back  = dp_wfm_frame_from_json (once, NULL);
  char                *twice = dp_wfm_frame_to_json (back);
  DP_CHECK_MSG (back && twice && strcmp (once, twice) == 0,
                "frame_to_json: parse(to_json(d)) writes the same text");
  DP_CHECK_MSG (dp_wfm_frame_to_json (NULL) == NULL,
                "frame_to_json: NULL gives NULL");
  free (twice);
  dp_wfm_frame_free (back);

  /* copy owns its bits: equal text, distinct buffers, and it outlives the
     original (LSan and ASan hold the frees under test-asan). */
  dp_wfm_frame_desc_t *c = dp_wfm_frame_copy (d);
  DP_REQUIRE_MSG (c != NULL, "frame_copy: a description copies");
  DP_CHECK_MSG (c->field[0].seq.bits != NULL
                    && c->field[0].seq.bits != d->field[0].seq.bits
                    && memcmp (c->field[0].seq.bits, d->field[0].seq.bits,
                               d->field[0].seq.len)
                           == 0,
                "frame_copy: a literal field's bits are copied, not shared");
  DP_CHECK_MSG (c->field[2].seq.bits == NULL,
                "frame_copy: a derived field stays without bits");
  dp_wfm_frame_free (d);
  char *copied = dp_wfm_frame_to_json (c);
  DP_CHECK_MSG (copied && strcmp (copied, once) == 0,
                "frame_copy: the copy survives the original's free");
  free (copied);
  free (once);
  dp_wfm_frame_free (c);
  DP_CHECK_MSG (dp_wfm_frame_copy (NULL) == NULL,
                "frame_copy: NULL gives NULL");

  /* The header's @code examples, as written. */
  {
    dp_wfm_frame_desc_t *e = dp_wfm_frame_from_json (
        "{\"fields\": [{\"spec\": \"1010\"}]}", NULL);
    DP_CHECK_MSG (e && e->n_fields == 1, "frame @code: one field");
    char *text = dp_wfm_frame_to_json (e);
    DP_CHECK_MSG (text
                      && strcmp (text, "{\"fields\":[{\"spec\":\"0xa\"}],"
                                       "\"stages\":[]}")
                             == 0,
                  "frame_to_json @code: the text as documented");
    free (text);
    dp_wfm_frame_desc_t *b = dp_wfm_frame_copy (e);
    dp_wfm_frame_free (e);
    DP_CHECK_MSG (b && b->field[0].seq.len == 4,
                  "frame_copy @code: the copy keeps four bits");
    dp_wfm_frame_free (b);
  }
  printf ("  dp_wfm_frame_to_json/_copy round-trip and own\n");
  return 0;
}

/* ── #1619 F6a: a frame's payload drawn from a data source ──────────────
 *
 * Every source here is type=bits at one sample per bit with no CRC, so the
 * air IS the data: each output sample is a 0/1 bit and the frames can be
 * read back against the source's own bits. */
static const uint8_t SIX[6] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB };

static void
six_bits (uint8_t *b)
{
  for (size_t i = 0; i < 48; i++)
    b[i] = (uint8_t)((SIX[i / 8] >> (7 - i % 8)) & 1u);
}

static dp_wfm_source_t
data_line (void)
{
  dp_wfm_source_t s = { 0 };
  s.type            = DP_WFM_SYNTH_BITS;
  s.snr             = 200.0;
  s.seed            = 1;
  s.sps             = 1;
  s.pn_length       = 7;
  s.data_len        = 16;
  return s;
}

/* Read n samples back as bits; -1 if any is not a clean 0 or 1. */
static int
as_bits (const float _Complex *x, size_t n, uint8_t *b)
{
  for (size_t i = 0; i < n; i++)
    {
      const float a = crealf (x[i]);
      b[i]          = a > 0.5f;
      if (fabsf (a - (float)b[i]) > 1e-3f)
        return -1;
    }
  return 0;
}

static int
test_a_finite_data_source_sets_the_run (void)
{
  uint8_t bits[48], got[48];
  six_bits (bits);
  dp_wfm_source_t src = data_line ();
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 48 };
  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "a source drawing from a Field composes");
  float _Complex out[200];
  const size_t n = dp_wfm_compose_execute (c, out, 200);
  DP_CHECK_MSG (n == 48,
                "48 bits in 16-bit frames is 3 frames: the run's length is "
                "DERIVED from the data, not the 1024 default");
  DP_CHECK_MSG (as_bits (out, 48, got) == 0 && memcmp (got, bits, 48) == 0,
                "and the frames carry the data, in order, each its own chunk");
  dp_wfm_compose_destroy (c);

  /* One 8-bit frame of 0xFF; the second frame's 4 bits padded from fill. */
  static const uint8_t twelve[12] = { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0 };
  static const uint8_t f01[2]     = { 0, 1 };
  src.data                        = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                                    .bits = twelve,
                                                    .len  = 12 };
  src.data_len                    = 8;
  DP_CHECK_MSG (dp_wfm_source_error (&src) != NULL,
                "12 bits in 8-bit frames with no fill: refused before a "
                "sample");
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = f01, .len = 2 };
  c = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE (c != NULL);
  DP_CHECK_MSG (dp_wfm_compose_execute (c, out, 200) == 16,
                "two 8-bit frames, the last padded");
  dp_wfm_compose_destroy (c);
  return 0;
}

/* A dsss BURST over a data source: one burst per chunk, each the preamble
   then that chunk's frame spread, so the bursts differ -- not one burst
   cycled. The run is the bursts, derived (doppler#1719). */
static int
test_a_dsss_burst_draws_a_chunk_per_burst (void)
{
  enum
  {
    SF   = 4,             /* data-code chips per frame bit */
    LEN  = 16,            /* data bits per burst           */
    NCH  = SF + LEN * SF, /* preamble once, then the frame */
    NBUR = 3              /* 48 bits / 16                  */
  };
  static const uint8_t acq[SF] = { 1, 0, 0, 1 }, code[SF] = { 1, 1, 0, 1 };
  uint8_t              bits[48];
  six_bits (bits);
  dp_wfm_source_t src = data_line ();
  src.type            = DP_WFM_SYNTH_DSSS;
  src.acq_code
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = acq, .len = SF };
  src.acq_reps = 1;
  src.data_code
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = SF };
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 48 };
  DP_REQUIRE_MSG (dp_wfm_source_error (&src) == NULL,
                  "a data source on a dsss burst is a source");
  DP_REQUIRE_MSG (dp_wfm_source_data_samples (&src, 1e6, 1) == NCH,
                  "a burst's samples are its chips at sps 1");

  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "it composes");
  float _Complex out[NBUR * NCH + 64];
  const size_t n = dp_wfm_compose_execute (c, out, NBUR * NCH + 64);
  dp_wfm_compose_destroy (c);
  DP_CHECK_MSG (n == NBUR * NCH,
                "the run is 3 bursts, derived from 48 bits in 16-bit "
                "chunks -- not one burst, not a count");

  /* Each burst against the one spreader, over ITS chunk. Chips are BPSK:
     0 is +1, 1 is -1. */
  dp_wfm_frame_desc_t d;
  const dp_wfm_seq_t  dq = { .kind = DP_WFM_SEQ_DATA, .len = LEN };
  DP_REQUIRE (dp_wfm_frame_fixed (&d, NULL, 0, NULL, &dq, 0) == 0);
  int same = 1, differ = 0;
  for (size_t b = 0; b < NBUR; b++)
    {
      uint8_t want[NCH];
      DP_REQUIRE (dp_wfm_dsss_desc_chips_data (&d, NULL, bits + b * LEN, acq,
                                               SF, 1, code, SF, want, NCH)
                  == NCH);
      for (size_t i = 0; i < NCH; i++)
        {
          const float chip = crealf (out[b * NCH + i]);
          if (fabsf (chip - (want[i] ? -1.0f : 1.0f)) > 1e-3f)
            same = 0;
          if (b && fabsf (chip - crealf (out[i])) > 1e-3f)
            differ = 1;
        }
    }
  DP_CHECK_MSG (same, "every burst is the preamble, then ITS chunk spread");
  DP_CHECK_MSG (differ, "and the bursts differ: no burst is cycled");

  /* A C caller that skips dp_wfm_source_error: a carried frame with no
     data:LEN field has nothing for the source to fill, so the attach
     refuses rather than send a burst over nothing. */
  {
    dp_wfm_frame_desc_t fd;
    const dp_wfm_seq_t  dotted = { .kind = DP_WFM_SEQ_DOTTED, .len = 8 };
    DP_REQUIRE (dp_wfm_frame_fixed (&fd, NULL, 0, NULL, &dotted, 0) == 0);
    dp_wfm_source_t bare      = src;
    bare.frame                = &fd;
    dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
        DP_WFM_SYNTH_DSSS, 1e6, 0.0, 200.0, 0, 1, 1, 7, 0, 0, 0.0);
    DP_REQUIRE (syn != NULL);
    DP_CHECK_MSG (dp_wfm_source_attach_dsss (syn, &bare, 1e6) == -1,
                  "a dsss burst whose frame has no data field refuses a "
                  "data source");
    dp_wfm_synth_destroy (syn);
  }

  /* The same burst from stdin: the run is where the stream ends, 3 bursts,
     not the one burst a lone dsss source is otherwise sized to. */
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 6) == 6);
  t_close (p[1]);
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);
  static const uint8_t zero[1] = { 0 };
  src.data                     = (dp_wfm_seq_t){ 0 };
  src.data_from_file           = "-";
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  c = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "a dsss burst over stdin composes");
  float _Complex piped[NBUR * NCH + 64];
  size_t m = 0, got;
  while ((got = dp_wfm_compose_execute (c, piped + m, NBUR * NCH + 64 - m))
         > 0)
    m += got;
  dp_wfm_compose_destroy (c);
  t_dup2 (saved, 0);
  t_close (saved);
  DP_CHECK_MSG (m == NBUR * NCH,
                "stdin's 48 bits are 3 bursts: the run ends where the "
                "stream does, not after one burst");
  DP_CHECK_MSG (m == n && memcmp (piped, out, n * sizeof *out) == 0,
                "and they are the bursts the same bits make as a Field");
  return 0;
}

/* CONTINUOUS dsss over a data source: no frame, one bit per data symbol.
   Chip n is the code XOR the data bit of symbol floor(n / cps), with cps
   not a whole number, and the run ends with the last data symbol's chips
   (doppler#1719). */
static uint8_t
cont_want (const uint8_t *code, size_t nc, const uint8_t *bits, double cps,
           size_t n)
{
  return (uint8_t)(code[n % nc] ^ bits[(uint64_t)((double)n / cps)]);
}

static int
test_continuous_dsss_draws_a_bit_per_symbol (void)
{
  static const uint8_t code[5] = { 1, 1, 0, 1, 0 };
  uint8_t              bits[48];
  six_bits (bits);
  const double    fs = 1e6, rate = fs / 3.7; /* 3.7 chips per data symbol */
  const double    cps = (fs / 1.0) / rate;   /* the kernel's own expression */
  dp_wfm_source_t src = data_line ();
  src.type            = DP_WFM_SYNTH_DSSS;
  src.symbol_rate     = rate;
  src.data_len        = 0;
  src.data_code
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = 5 };
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 48 };
  DP_REQUIRE_MSG (dp_wfm_source_error (&src) == NULL,
                  "a data source on continuous dsss is a source");
  /* 48 symbols of 3.7 chips: chips 0..177 (floor(177/3.7) = 47), 178 of
     them, and chip 178 is symbol 48 -- ceil(48 * 3.7) = 178. */
  const size_t len = 178;
  DP_CHECK_MSG (dp_wfm_source_data_frames (&src) == 48
                    && dp_wfm_source_data_samples (&src, fs, 48) == len,
                "the run is every chip of the 48 data symbols, no more");

  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = fs };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "it composes");
  float _Complex out[256];
  size_t n = 0, got;
  while ((got = dp_wfm_compose_execute (c, out + n, 256 - n)) > 0)
    n += got;
  dp_wfm_compose_destroy (c);
  DP_CHECK_MSG (n == len, "the run is derived from the data, not a count");
  int same = 1;
  for (size_t i = 0; i < len && i < n; i++)
    if (fabsf (crealf (out[i])
               - (cont_want (code, 5, bits, cps, i) ? -1.0f : 1.0f))
        > 1e-3f)
      same = 0;
  DP_CHECK_MSG (same, "every chip is the code XOR its symbol's data bit, "
                      "the bits in order, none cycled");

  /* The same bits from stdin: a stream, ending where the input does. */
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 6) == 6);
  t_close (p[1]);
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);
  src.data           = (dp_wfm_seq_t){ 0 };
  src.data_from_file = "-";
  c                  = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "a continuous dsss source over stdin composes");
  float _Complex piped[256];
  size_t m = 0;
  while ((got = dp_wfm_compose_execute (c, piped + m, 256 - m)) > 0)
    m += got;
  dp_wfm_compose_destroy (c);
  t_dup2 (saved, 0);
  t_close (saved);
  DP_CHECK_MSG (m == len && memcmp (piped, out, len * sizeof *out) == 0,
                "stdin ends the run with its last data symbol, and sends "
                "the chips the same bits make as a Field");

  /* The length against the WAVEFORM: where the synth falls silent, the
     first chip past its last data symbol. At the CLI's own geometry
     (6138000 / 2 / 2700 chips a symbol) ceil(D * cps) overshoots at D = 51
     and undershoots at D = 15, and a fast-math reciprocal put D = 51 one
     chip long -- so the end is read from the chips the kernel sends, not
     from an expression this test would compile its own way. */
  {
    dp_wfm_source_t g  = src;
    g.symbol_rate      = 2700.0;
    g.data_from_file   = NULL;
    const double   gfs = 6138000.0 / 2.0; /* sps 1: chips are samples */
    static uint8_t alt[51];
    for (size_t i = 0; i < 51; i++)
      alt[i] = (uint8_t)(i & 1u);
    const unsigned ds[2] = { 51, 15 };
    for (size_t t = 0; t < 2; t++)
      {
        g.data               = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                               .bits = alt,
                                               .len  = ds[t] };
        const size_t    nmax = 60000;
        float _Complex *x    = malloc (nmax * sizeof *x);
        DP_REQUIRE (x != NULL);
        dp_wfm_synth_state_t *syn = dp_wfm_compose_build_synth (
            &g, gfs, 0, 0.0, 200.0, 0.0, 0, 0, 0);
        DP_REQUIRE (syn != NULL);
        dp_wfm_synth_steps (syn, x, nmax);
        dp_wfm_synth_destroy (syn);
        size_t k = 0;
        while (k < nmax && cabsf (x[k]) > 0.5f)
          k++;
        free (x);
        DP_CHECK_MSG (k < nmax
                          && dp_wfm_source_data_samples (&g, gfs, ds[t]) == k,
                      "the run ends on the chip where the waveform's data "
                      "does, at both of ceil()'s errors");
      }
    /* And the clock itself is the EXACT quotient, under this tree's
       -ffast-math: symbol 51 opens on 57970 (ceil, and a reciprocal, say
       57971), symbol 15 on 17051 (ceil says 17050). */
    const double ccps = gfs / 2700.0;
    DP_CHECK_MSG (dp_wfm_dsss_cont_edge (51, ccps) == 57970
                      && dp_wfm_dsss_cont_edge (15, ccps) == 17051,
                  "the one symbol clock is the exact quotient, not a "
                  "fast-math rewrite of it");
    g.symbol_rate = 2.0 * fs; /* half a chip a symbol: no such geometry */
    DP_CHECK_MSG (dp_wfm_source_data_samples (&g, fs, 4) == 0,
                  "a geometry with under a chip a symbol has no length");
    dp_wfm_segment_t bad = { .sources = &g, .n_sources = 1, .fs = fs };
    DP_CHECK_MSG (dp_wfm_compose_create (&bad, 1, 0, 0) == NULL,
                  "and is not built");
  }

  /* What has no meaning without a frame is refused, each by name. */
  static const uint8_t zero[1] = { 0 };
  src.data_from_file           = NULL;
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 48 };
  src.data_len    = 8;
  const char *why = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "data_len does not apply"),
                "data_len on continuous dsss is refused by name");
  src.data_len = 0;
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  why = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "fill does not apply"), "and fill");
  src.fill           = (dp_wfm_seq_t){ 0 };
  src.dsss_code_only = 1;
  why                = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "--code-only sends"),
                "and code_only beside a data source");
  src.dsss_code_only = 0;
  src.data           = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 8 };
  why                = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "no bits of its own"),
                "and data:LEN as the data");
  src.data           = (dp_wfm_seq_t){ 0 };
  src.data_from_file = "no-such-file.bin";
  why                = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "cannot be opened"),
                "and a file that cannot be read");
  return 0;
}

/* Every sample of a one-source scene, into a buffer the caller frees. */
static float _Complex *
cont_render (dp_wfm_source_t *src, double fs, size_t max, size_t *n)
{
  dp_wfm_segment_t        seg = { .sources = src, .n_sources = 1, .fs = fs };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  *n                          = 0;
  if (!c)
    return NULL;
  float _Complex *x = calloc (max, sizeof *x);
  size_t          got;
  /* An odd block, so frame edges fall anywhere in one. */
  while (x && *n < max
         && (got = dp_wfm_compose_execute (c, x + *n,
                                           max - *n < 97 ? max - *n : 97))
                > 0)
    *n += got;
  dp_wfm_compose_destroy (c);
  return x;
}

/* doppler#3083: a frame description on a continuous dsss source used to be
   dropped without a word. The stream is now the description's frames one
   after another, each over the next chunk of the data source: sample for
   sample what the same bits send as a raw data source, which is the path
   test_continuous_dsss_draws_a_bit_per_symbol holds to the chips. */
static int
test_continuous_dsss_sends_frames (void)
{
  static const uint8_t code[5] = { 1, 1, 0, 1, 0 };
  static const uint8_t sync[5] = { 1, 1, 1, 0, 1 };
  uint8_t              bits[48];
  six_bits (bits);
  const double       fs = 1e6, rate = fs / 3.7;
  const dp_wfm_seq_t sq
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = 5 };
  const dp_wfm_seq_t  dq = { .kind = DP_WFM_SEQ_DATA, .len = 16 };
  dp_wfm_frame_desc_t d;
  DP_REQUIRE (dp_wfm_frame_fixed (&d, NULL, 0, &sq, &dq, 1) == 0);
  enum
  {
    FRAME = 5 + 16 + 16,
    MAX   = 4096
  };
  /* 40 bits in 16-bit frames: two whole, and one padded from the fill. */
  static const uint8_t zero[1] = { 0 };
  uint8_t              want[3 * FRAME], chunk[16];
  for (size_t k = 0; k < 3; k++)
    {
      for (size_t i = 0; i < 16; i++)
        chunk[i] = 16 * k + i < 40 ? bits[16 * k + i] : 0;
      DP_REQUIRE (
          dp_wfm_frame_assemble_data (&d, NULL, chunk, want + k * FRAME, FRAME)
          == FRAME);
    }

  dp_wfm_source_t raw = data_line ();
  raw.type            = DP_WFM_SYNTH_DSSS;
  raw.symbol_rate     = rate;
  raw.data_len        = 0;
  raw.data_code
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = 5 };
  dp_wfm_source_t src = raw;
  raw.data            = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = want,
                                        .len  = sizeof want };
  src.frame           = &d;
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 40 };
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  DP_REQUIRE_MSG (dp_wfm_source_error (&src) == NULL,
                  "a description on continuous dsss is a source");
  size_t          n = 0, m = 0;
  float _Complex *a = cont_render (&src, fs, MAX, &n);
  float _Complex *b = cont_render (&raw, fs, MAX, &m);
  DP_REQUIRE (a && b && m);
  DP_CHECK_MSG (dp_wfm_source_data_frames (&src) == 3
                    && dp_wfm_source_data_samples (&src, fs, 3) == m,
                "three frames, and the run is their symbols");
  DP_CHECK_MSG (n == m && memcmp (a, b, m * sizeof *a) == 0,
                "the stream is the assembled frames, each with fresh data");

  /* The same from stdin, whose end pads and ends the run. */
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 5) == 5);
  t_close (p[1]);
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);
  dp_wfm_source_t in = src;
  in.data            = (dp_wfm_seq_t){ 0 };
  in.data_from_file  = "-";
  size_t          k  = 0;
  float _Complex *c  = cont_render (&in, fs, MAX, &k);
  t_dup2 (saved, 0);
  t_close (saved);
  DP_CHECK_MSG (c && k == m && memcmp (c, b, m * sizeof *c) == 0,
                "stdin sends the same frames and ends with its last");
  free (c);

  /* Paced, with the producer paused after one frame's bits: the next frame
     is an idle one, its data field the fill. A stream with no description
     has no such frame, and wfmgen refuses it under --realtime. */
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 2) == 2);
#ifndef _WIN32
  /* so a run that waits for the pipe fails here and does not hang */
  DP_REQUIRE (fcntl (p[0], F_SETFL, O_NONBLOCK) == 0);
#endif
  const int keep = t_dup (0);
  DP_REQUIRE (keep >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);
  uint8_t two[2 * FRAME];
  memcpy (two, want, FRAME);
  memset (chunk, 0, sizeof chunk);
  DP_REQUIRE (dp_wfm_frame_assemble_data (&d, NULL, chunk, two + FRAME, FRAME)
              == FRAME);
  dp_wfm_source_t tr         = raw;
  tr.data                    = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                               .bits = two,
                                               .len  = sizeof two };
  size_t                  nt = 0;
  float _Complex         *t  = cont_render (&tr, fs, MAX, &nt);
  dp_wfm_segment_t        ps = { .sources = &in, .n_sources = 1, .fs = fs };
  dp_wfm_compose_state_t *pc = dp_wfm_compose_create (&ps, 1, 0, 0);
  DP_REQUIRE (t && nt && pc);
  dp_wfm_compose_set_data_pacing (pc, DP_WFM_DATA_PACED);
  float _Complex live[MAX];
  const size_t nl = dp_wfm_compose_execute (pc, live, nt);
  DP_CHECK_MSG (nl == nt && memcmp (live, t, nt * sizeof *t) == 0,
                "a paused producer gets an idle frame, not a wait");
  dp_wfm_compose_destroy (pc);
  t_dup2 (keep, 0);
  t_close (keep);
  t_close (p[1]);
  free (t);

  /* Resumed inside the second frame, from a blob, into a synth that has
     drawn none of it. */
  dp_wfm_synth_state_t *s0 = dp_wfm_source_to_synth (&src, fs);
  dp_wfm_synth_state_t *s1 = dp_wfm_source_to_synth (&src, fs);
  DP_REQUIRE (s0 && s1);
  const size_t at = (size_t)((FRAME + 9) * 3.7);
  float _Complex x[MAX], y[MAX];
  dp_wfm_synth_steps (s0, x, at);
  void *blob = malloc (dp_wfm_synth_state_bytes (s0));
  DP_REQUIRE (blob);
  dp_wfm_synth_get_state (s0, blob);
  DP_REQUIRE_MSG (dp_wfm_synth_set_state (s1, blob) == 0,
                  "a framed continuous synth restores");
  dp_wfm_synth_steps (s1, y, m - at);
  DP_CHECK_MSG (memcmp (y, b + at, (m - at) * sizeof *y) == 0,
                "and it resumes mid-frame on the same samples");
  free (blob);
  dp_wfm_synth_destroy (s0);
  dp_wfm_synth_destroy (s1);

  /* A frame of fixed bits needs no data source: sent once, as elsewhere. */
  const dp_wfm_seq_t fq
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 16 };
  dp_wfm_frame_desc_t f;
  DP_REQUIRE (dp_wfm_frame_fixed (&f, NULL, 0, &sq, &fq, 1) == 0);
  dp_wfm_source_t once = src;
  once.frame           = &f;
  once.data = once.fill = (dp_wfm_seq_t){ 0 };
  raw.data.len          = FRAME;
  size_t          na = 0, nb = 0;
  float _Complex *fa = cont_render (&once, fs, MAX, &na);
  float _Complex *fb = cont_render (&raw, fs, MAX, &nb);
  DP_CHECK_MSG (fa && fb && na && na == nb
                    && memcmp (fa, fb, nb * sizeof *fa) == 0,
                "a frame of fixed bits is sent once");
  free (fa);
  free (fb);
  free (a);
  free (b);

  /* What the description decides is refused by name. */
  const char     *why;
  dp_wfm_source_t r = src;
  r.data            = (dp_wfm_seq_t){ 0 };
  why               = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "draws from a data source"),
                "a data field with no data source is refused");
  r      = src;
  r.fill = (dp_wfm_seq_t){ 0 };
  why    = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "no --fill"),
                "a last frame left short is refused");
  r                = once;
  r.dsss_code_only = 1;
  why              = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "frame would be ignored"),
                "a frame beside code_only is refused");

  /* The code-only window beside a description: the data pauses through it,
     so it is allowed, unless the description has a gap of its own. */
  r                   = src;
  r.code_only_symbols = 3;
  r.frame_symbols     = 3 + FRAME;
  DP_REQUIRE_MSG (dp_wfm_source_error (&r) == NULL,
                  "a window beside a description with no gap is a source");
  DP_CHECK_MSG (dp_wfm_source_data_samples (&r, fs, 3)
                    == dp_wfm_dsss_cont_edge (3 * (3 + FRAME), fs / rate),
                "and the run counts every window before the last bit");
  dp_ccsds_415_frame_t g;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&g, NULL, 2, NULL) == 0);
  r.frame = &g.desc;
  why     = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "opens with zeros")
                    && strstr (why, "code_only_symbols"),
                "a second gap is refused, and the sentence names both");
  /* By what is sent, not by the field's name. */
  dp_wfm_frame_desc_t named = g.desc;
  DP_REQUIRE (strcmp (named.field[0].name, "gap") == 0);
  (void)snprintf (named.field[0].name, sizeof named.field[0].name, "quiet");
  r.frame = &named;
  why     = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "opens with zeros"),
                "a gap under another name is refused too");
  named = *src.frame;
  (void)snprintf (named.field[0].name, sizeof named.field[0].name, "gap");
  r.data = src.data;
  DP_CHECK_MSG (dp_wfm_source_error (&r) == NULL,
                "a field named gap that is not zeros is no gap");
  r.frame             = &g.desc;
  r.code_only_symbols = r.frame_symbols = 0;
  DP_CHECK_MSG (dp_wfm_source_error (&r) == NULL,
                "the 415 description alone is a source");

  /* And its stream is dp_ccsds_415_period()'s, period after period. */
  static uint8_t per[3 * 700];
  size_t         np = 0;
  r.data.len        = 48;
  for (size_t q = 0; q < 3; q++)
    np += dp_ccsds_415_period (NULL, bits + 16 * q, 2, per + np,
                               sizeof per - np, NULL, NULL);
  raw.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = per, .len = np };
  a = cont_render (&r, fs, 16384, &n);
  b = cont_render (&raw, fs, 16384, &m);
  DP_CHECK_MSG (a && b && m && n == m && memcmp (a, b, m * sizeof *a) == 0,
                "the 415 periods, end to end");
  free (a);
  free (b);
  return 0;
}

/* The per-frame code-only window (doppler#1294) on a source, so the public
   Synth and a scene reach what only the raw synth did. The source carries it
   to the synth unchanged, each rule is refused by name, and a data source's
   run ends on its last data symbol with every window before it counted. */
static int
test_continuous_dsss_code_only_window (void)
{
  static const uint8_t code[5] = { 1, 1, 0, 1, 0 };
  const double         fs = 1e6, rate = fs / 3.7;
  dp_wfm_source_t      src = data_line ();
  src.type                 = DP_WFM_SYNTH_DSSS;
  src.symbol_rate          = rate;
  src.data_len             = 0;
  src.data_code
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = 5 };

  /* Carried unchanged: a source with the window builds the synth a
     windowless source builds with the window set on it, sample for sample,
     and that is not the windowless stream. PN data, so the window shows. */
  enum
  {
    N = 4000
  };
  static float _Complex a[N], b[N], c[N];
  src.code_only_symbols = 3;
  src.frame_symbols     = 8;
  DP_REQUIRE_MSG (dp_wfm_source_error (&src) == NULL,
                  "a window on continuous dsss is a source");
  dp_wfm_synth_state_t *sa
      = dp_wfm_compose_build_synth (&src, fs, 0, 0.0, 200.0, 0.0, 0, 0, 0);
  dp_wfm_source_t plain   = src;
  plain.code_only_symbols = plain.frame_symbols = 0;
  dp_wfm_synth_state_t *sb
      = dp_wfm_compose_build_synth (&plain, fs, 0, 0.0, 200.0, 0.0, 0, 0, 0);
  dp_wfm_synth_state_t *sc
      = dp_wfm_compose_build_synth (&plain, fs, 0, 0.0, 200.0, 0.0, 0, 0, 0);
  DP_REQUIRE (sa && sb && sc);
  DP_REQUIRE (dp_wfm_synth_set_dsss_window (sb, 3, 8) == 0);
  dp_wfm_synth_steps (sa, a, N);
  dp_wfm_synth_steps (sb, b, N);
  dp_wfm_synth_steps (sc, c, N);
  dp_wfm_synth_destroy (sa);
  dp_wfm_synth_destroy (sb);
  dp_wfm_synth_destroy (sc);
  DP_CHECK_MSG (memcmp (a, b, sizeof a) == 0,
                "the source's window is the synth's window, sample for "
                "sample");
  DP_CHECK_MSG (memcmp (a, c, sizeof a) != 0,
                "and it is not the windowless stream");

  /* Each rule, refused by name. */
  const char     *why;
  dp_wfm_source_t r = src;
  r.symbol_rate     = 0.0; /* a burst: no symbol clock to frame */
  why               = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "give type dsss with a symbol_rate"),
                "a window off continuous dsss is refused");
  r      = src;
  r.type = DP_WFM_SYNTH_TONE; /* no symbol clock at all */
  why    = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "give type dsss with a symbol_rate"),
                "a window on a non-dsss source is refused");
  r               = src;
  r.frame_symbols = 0;
  why             = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "give frame_symbols"),
                "a window with no frame is refused");
  r                   = src;
  r.code_only_symbols = 9;
  why                 = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "exceeds frame_symbols"),
                "a window longer than its frame is refused");
  r                = src;
  r.dsss_code_only = 1;
  why              = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "changes nothing"),
                "a window beside code_only is refused");
  r                   = src;
  r.code_only_symbols = 0; /* a frame with no window changes no sample */
  why                 = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "give code_only_symbols"),
                "a frame without a window is refused");
  r.code_only_symbols = 8; /* the whole frame, PN data: code only, for ever */
  DP_CHECK_MSG (dp_wfm_source_error (&r) == NULL,
                "an all-window frame without a data source is a source");

  /* With a data source, the data pauses through each window, so the run is
     longer than the windowless one by every window before the last data
     symbol. The closed form against a walk of the symbol clock, for every
     length up to three frames and a range of windows. */
  static uint8_t bits[64];
  for (size_t i = 0; i < 64; i++)
    bits[i] = (uint8_t)(i & 1u);
  const double cps = (fs / 1.0) / rate;
  for (size_t w = 0; w < 6; w++)
    for (size_t n = 1; n <= 3 * (8 - w) && n <= 64; n++)
      {
        dp_wfm_source_t d   = src;
        d.code_only_symbols = w;
        d.frame_symbols     = 8;
        d.data              = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                              .bits = bits,
                                              .len  = n };
        uint64_t sym = 0, seen = 0; /* the symbol after the n-th data one */
        while (seen < n)
          {
            if (sym % 8 >= w)
              seen++;
            sym++;
          }
        if (dp_wfm_source_data_samples (&d, fs, n)
            != dp_wfm_dsss_cont_edge (sym, cps))
          {
            DP_CHECK_MSG (0, "the run ends on the last data symbol, the "
                             "windows before it counted");
            return 1;
          }
      }
  r                   = src;
  r.code_only_symbols = 8;
  r.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 4 };
  why = dp_wfm_source_error (&r);
  DP_CHECK_MSG (why && strstr (why, "never be sent"),
                "an all-window frame beside a data source is refused");

  /* And where the run ends, the waveform does, silent for good after it.
     Two lengths, with 5 data symbols a frame: 7 ends mid-frame, and 10 ends
     on a frame's last data symbol, so the next symbol opens a window -- one
     the synth must not send, since no data follows it. */
  static const size_t n_bits[2] = { 7, 10 };
  for (int i = 0; i < 2; i++)
    {
      dp_wfm_source_t d   = src;
      d.code_only_symbols = 3;
      d.frame_symbols     = 8;
      d.data              = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                            .bits = bits,
                                            .len  = n_bits[i] };
      dp_wfm_synth_state_t *sd
          = dp_wfm_compose_build_synth (&d, fs, 0, 0.0, 200.0, 0.0, 0, 0, 0);
      DP_REQUIRE (sd != NULL);
      dp_wfm_synth_steps (sd, a, N);
      dp_wfm_synth_destroy (sd);
      size_t last = 0; /* one past the last sample that is not silence */
      for (size_t k = 0; k < N; k++)
        if (cabsf (a[k]) > 0.5f)
          last = k + 1;
      DP_CHECK_MSG (last && last < N
                        && dp_wfm_source_data_samples (&d, fs, n_bits[i])
                               == last,
                    "the stream ends on the sample its run does, no window "
                    "after the data's last bit");
    }
  return 0;
}

/* stdin: the validation build reads nothing, and the run ends where the
   stream does -- on a frame boundary -- rather than at a count. */
static int
test_a_data_stream_ends_the_run_on_a_frame (void)
{
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 6) == 6);
  t_close (p[1]);
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);

  static const uint8_t zero[1] = { 0 };
  dp_wfm_source_t      src     = data_line ();
  src.data_from_file           = "-";
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  /* compose_create builds every source once, just to validate it: with
     stdin as the source, that build must not read a byte. */
  dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "a stdin source composes");

  float _Complex out[400];
  uint8_t want[48], got[48];
  six_bits (want);
  const size_t n = dp_wfm_compose_execute (c, out, 400);
  DP_CHECK_MSG (n == 48,
                "the stream's 3 frames and no more: the run ends at the "
                "frame boundary where stdin ends, with no count");
  DP_CHECK_MSG (as_bits (out, 16, got) == 0 && memcmp (got, want, 16) == 0,
                "the FIRST frame out is the pipe's first 16 bits: the "
                "validation build consumed none of them");
  DP_CHECK_MSG (as_bits (out, 48, got) == 0 && memcmp (got, want, 48) == 0,
                "and every frame after it, in order");
  DP_CHECK_MSG (dp_wfm_compose_execute (c, out, 400) == 0,
                "then the run is done");
  dp_wfm_compose_destroy (c);

  t_dup2 (saved, 0);
  t_close (saved);
  return 0;
}

/* The one frame a Field of @p len bits makes under @p tmpl's framing, as
   bits into @p fr: what the data source sends for those bits. */
static int
frame_of (const dp_wfm_source_t *tmpl, const uint8_t *bits, size_t len,
          uint8_t *fr, size_t n)
{
  dp_wfm_source_t f = *tmpl;
  f.data_from_file  = NULL;
  f.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = len };
  dp_wfm_segment_t        seg = { .sources = &f, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  float _Complex x[128];
  const size_t got = c && n <= 128 ? dp_wfm_compose_execute (c, x, 128) : 0;
  dp_wfm_compose_destroy (c);
  return got == n ? as_bits (x, n, fr) : -1;
}

/* Paced AFTER create, as wfmgen paces it: create has already built the
   segment's synths, so the setter must reach them, or a pipe with nothing
   in it is waited on instead of sent as idle frames (doppler#1782). An idle
   frame is defined by the fill: a data frame whose data field is the
   declared fill, framed like any other -- the same sync and a CRC computed
   over it -- so it is pinned against the frame a Field of fill makes. */
static int
test_pacing_set_after_create_sends_idle_frames (void)
{
  enum
  {
    SYNC = 8,
    LEN  = 16,
    FR   = SYNC + LEN + 16 /* the CRC-16 */
  };
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
#ifndef _WIN32
  /* Red must not mean hung: unpaced, the pull would wait on this pipe for
     ever. Non-blocking, an unpaced pull fails at once and sends nothing. */
  DP_REQUIRE (fcntl (p[0], F_SETFL, fcntl (p[0], F_GETFL) | O_NONBLOCK) == 0);
#endif
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);

  static const uint8_t one[1]     = { 1 };
  static const uint8_t sync[SYNC] = { 1, 0, 1, 0, 0, 1, 0, 1 };
  dp_wfm_source_t      src        = data_line ();
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = one, .len = 1 };
  src.data_from_file = "-";
  /* sync | data:LEN | CRC-16 as a description (a source carries neither a
     sync word nor a CRC of its own). It is built once the data source is
     attached, because a description with no data source has no data field.
     The data field is what an idle frame's fill and a data frame's chunk
     both land in. */
  const dp_wfm_seq_t sync_seq
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = SYNC };
  dp_wfm_frame_desc_t fd;
  DP_REQUIRE (dp_wfm_source_common_frame (&src, &sync_seq, 1, &fd) == 0);
  src.frame = &fd;
  uint8_t ones[LEN], want[48], idle_fr[FR], data_fr[FR];
  memset (ones, 1, sizeof ones);
  six_bits (want);
  DP_REQUIRE (frame_of (&src, ones, LEN, idle_fr, FR) == 0);
  DP_REQUIRE (frame_of (&src, want, LEN, data_fr, FR) == 0);

  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE_MSG (c != NULL, "a stdin source composes");
  dp_wfm_compose_set_data_pacing (c, DP_WFM_DATA_PACED);
  /* wfmgen paces before it checks that create succeeded, so a NULL
     composer is a caller's real argument: a no-op, not a crash. */
  dp_wfm_compose_set_data_pacing (NULL, DP_WFM_DATA_PACED);

  /* Nothing in the pipe: three frames are due, and each is idle. */
  float _Complex out[4 * FR];
  uint8_t got[4 * FR];
  DP_CHECK_MSG (dp_wfm_compose_execute (c, out, 3 * FR) == 3 * FR,
                "paced after create, an empty pipe still sends: three "
                "frames are due and three are sent");
  int idle = as_bits (out, 3 * FR, got) == 0;
  for (size_t f = 0; f < 3 && idle; f++)
    idle = memcmp (got + f * FR, idle_fr, FR) == 0;
  DP_CHECK_MSG (idle, "each is an idle frame: the frame a Field of fill "
                      "makes, its sync and its CRC included");

  /* The data arrives: the next frame carries it, framed the same way. */
  DP_REQUIRE (t_write (p[1], SIX, 2) == 2);
  t_close (p[1]);
  const size_t n = dp_wfm_compose_execute (c, out, 4 * FR);
  DP_CHECK_MSG (n == FR && as_bits (out, FR, got) == 0
                    && memcmp (got, data_fr, FR) == 0,
                "then the pipe's 16 bits as one data frame, and the end");
  const dp_wfm_segment_t *segs = dp_wfm_compose_segments (c, NULL, NULL, NULL);
  const dp_wfm_data_stats_t *st = &segs[0].sources[0].data_sent;
  DP_CHECK_MSG (st->idle_frames == 3 && st->frames == 1 && st->bits == 16
                    && st->hashed
                    && st->hash == dp_hash64 (DP_HASH64_INIT, SIX, 2),
                "and the composer counts them: 3 idle frames, 1 data frame "
                "of 16 bits, hashed as read");
  dp_wfm_compose_destroy (c);
  t_dup2 (saved, 0);
  t_close (saved);
  return 0;
}

/* Run a composer to its end; the samples it sent. */
static size_t
run_out (dp_wfm_compose_state_t *c, float _Complex *out, size_t cap)
{
  size_t n = 0, got;
  while (n < cap && (got = dp_wfm_compose_execute (c, out + n, cap - n)) > 0)
    n += got;
  return n;
}

/* The record of @p c, after its run: what dp_wfm_spec_to_json writes from
   the borrowed segments. Caller frees. */
static char *
record_of (const dp_wfm_compose_state_t *c)
{
  size_t                  n = 0;
  int                     r = 0, k = 0;
  const dp_wfm_segment_t *segs = dp_wfm_compose_segments (c, &n, &r, &k);
  return dp_wfm_spec_to_json (segs, n, r, k, 0, 0.0);
}

static int
write_file (const char *path, const uint8_t *b, size_t n)
{
  FILE *f = fopen (path, "wb");
  if (!f)
    return -1;
  const size_t w = fwrite (b, 1, n, f);
  fclose (f);
  return w == n ? 0 : -1;
}

/* Whether @p why names @p h as the record writes a hash. */
static int
names_hash (const char *why, uint64_t h)
{
  char t[19];
  snprintf (t, sizeof t, "0x%016llx", (unsigned long long)h);
  return why && strstr (why, t) != NULL;
}

/* Step 7 of the payload data source (#1619, docs/design/frames.md):
   the record carries what each data source SENT -- frames, fill, idle
   frames, the bits read and a file's hash -- and a replay identifies a
   file by that content. A changed file, same length or not, is refused
   naming both hashes; a record of stdin replays only from a file given
   again, checked the same way. */
static int
test_a_record_replays_its_data_by_hash (void)
{
  uint8_t want[48], got[48];
  six_bits (want);
  float _Complex out[200];

  /* A Field: the truth, and no hash -- nothing was read from a file. */
  {
    dp_wfm_source_t src       = data_line ();
    src.data                  = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                                .bits = want,
                                                .len  = 48 };
    dp_wfm_segment_t seg      = { .sources = &src, .n_sources = 1, .fs = 1e6 };
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE (c != NULL);
    char *before = record_of (c);
    DP_CHECK_MSG (before && !strstr (before, "data_sent"),
                  "a record written before the run is the scene alone");
    free (before);
    DP_REQUIRE (run_out (c, out, 200) == 48);
    const dp_wfm_data_stats_t *st
        = &dp_wfm_compose_segments (c, NULL, NULL, NULL)[0]
               .sources[0]
               .data_sent;
    DP_CHECK_MSG (st->frames == 3 && st->pad_bits == 0 && st->idle_frames == 0
                      && st->bits == 48 && !st->hashed,
                  "a Field's truth: 3 frames, no fill, no idle, no hash");
    char *rec = record_of (c);
    DP_CHECK_MSG (rec && strstr (rec, "\"data_sent\"")
                      && strstr (rec, "\"frames\":\t3")
                      && !strstr (rec, "\"hash\""),
                  "and the record carries it after the run");
    dp_wfm_compose_destroy (c);
    const char *why = NULL;
    c = rec ? dp_wfm_compose_from_json_at (rec, NULL, &why) : NULL;
    DP_CHECK_MSG (c != NULL, why ? why : "the record replays");
    if (c)
      {
        DP_CHECK_MSG (run_out (c, out, 200) == 48
                          && as_bits (out, 48, got) == 0
                          && memcmp (got, want, 48) == 0,
                      "the same frames");
        dp_wfm_compose_destroy (c);
      }
    free (rec);
  }

  char      dir[512], data[600], other[600];
  const int pid = (int)getpid ();
  snprintf (dir, sizeof dir, "%s", dp_test_tmpdir ());
  snprintf (data, sizeof data, "%s/dp_wfm_f7_%d.bin", dir, pid);
  snprintf (other, sizeof other, "%s/dp_wfm_f7_%d_b.bin", dir, pid);
  const uint64_t h6 = dp_hash64 (DP_HASH64_INIT, SIX, 6);

  /* A file: the record names it, its length in bits and its hash. */
  DP_REQUIRE (write_file (data, SIX, 6) == 0);
  dp_wfm_source_t src         = data_line ();
  src.data_from_file          = data;
  dp_wfm_segment_t        seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (run_out (c, out, 200) == 48);
  char *rec = record_of (c);
  dp_wfm_compose_destroy (c);
  char ht[19];
  snprintf (ht, sizeof ht, "0x%016llx", (unsigned long long)h6);
  DP_REQUIRE_MSG (rec && strstr (rec, ht) && strstr (rec, "\"bits\":\t48"),
                  "a file's record carries its 48 bits and its dp_hash64");

  const char *why = NULL;
  c               = dp_wfm_compose_from_json_at (rec, NULL, &why);
  DP_CHECK_MSG (c != NULL, why ? why : "the unchanged file replays");
  if (c)
    {
      DP_CHECK_MSG (run_out (c, out, 200) == 48 && as_bits (out, 48, got) == 0
                        && memcmp (got, want, 48) == 0,
                    "the same frames");
      dp_wfm_compose_destroy (c);
    }

  /* The record names the file by an absolute path, so the scene's own
     directory is not joined to it: replayed from a base where nothing
     exists, the same file is read (#3823). */
  why = NULL;
  c   = dp_wfm_compose_from_json_at (rec, "dp_no_such_scene_dir", &why);
  DP_CHECK_MSG (c != NULL,
                why ? why : "an absolute data path ignores the base");
  dp_wfm_compose_destroy (c);

  /* The same length, one bit changed: a length check alone would pass. */
  static const uint8_t EDIT[6] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAA };
  DP_REQUIRE (write_file (data, EDIT, 6) == 0);
  why = NULL;
  c   = dp_wfm_compose_from_json_at (rec, NULL, &why);
  DP_CHECK_MSG (c == NULL, "a file edited in place is refused");
  dp_wfm_compose_destroy (c);
  DP_CHECK_MSG (names_hash (why, h6)
                    && names_hash (why, dp_hash64 (DP_HASH64_INIT, EDIT, 6))
                    && strstr (why, data),
                "naming the file, the record's hash and the file's");

  /* Longer, with the record's octets as its prefix. */
  static const uint8_t LONGER[7] = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0 };
  DP_REQUIRE (write_file (data, LONGER, 7) == 0);
  why = NULL;
  c   = dp_wfm_compose_from_json_at (rec, NULL, &why);
  DP_CHECK_MSG (c == NULL && why && strstr (why, "56 bits"),
                "a file that grew is refused, naming its length");
  dp_wfm_compose_destroy (c);
  free (rec);

  /* A "data_sent" that is not what --record writes is refused, whatever
     is wrong with it: not an object, no hash, a hash that is not hex. */
  {
    static const char *const BAD[] = {
      "[1]",
      "{\"bits\": 48}",
      "{\"bits\": 48, \"hash\": \"0xZZ\"}",
      "{\"bits\": 48, \"hash\": \"85944171f73967e8\"}",
      "{\"bits\": -1, \"hash\": \"0x85944171f73967e8\"}",
    };
    /* The path goes into a JSON string, and a Windows temp dir is
       full of backslashes: escape them, or the scene fails to parse
       for a reason that never mentions "data_sent". */
    char jpath[1300];
    {
      size_t n = 0;
      for (const char *q = data; *q; q++)
        {
          if (*q == '\\' || *q == '"')
            jpath[n++] = '\\';
          jpath[n++] = *q;
        }
      jpath[n] = '\0';
    }
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++)
      {
        char scene[2048];
        snprintf (scene, sizeof scene,
                  "{\"segments\":[{\"type\":\"bits\",\"data_len\":16,"
                  "\"data_from_file\":\"%s\",\"data_sent\":%s}]}",
                  jpath, BAD[i]);
        why = NULL;
        c   = dp_wfm_compose_from_json_at (scene, NULL, &why);
        DP_CHECK_MSG (c == NULL && why && strstr (why, "\"data_sent\""),
                      BAD[i]);
        dp_wfm_compose_destroy (c);
      }
  }

  /* A record whose file is gone cannot be checked, so it is refused,
     naming the file -- never replayed unchecked. */
  {
    DP_REQUIRE (write_file (data, SIX, 6) == 0);
    c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE (c != NULL);
    DP_REQUIRE (run_out (c, out, 200) == 48);
    char *gone = record_of (c);
    dp_wfm_compose_destroy (c);
    DP_REQUIRE (gone != NULL && remove (data) == 0);
    why = NULL;
    c   = dp_wfm_compose_from_json_at (gone, NULL, &why);
    DP_CHECK_MSG (c == NULL && why && strstr (why, data)
                      && strstr (why, "cannot be read"),
                  "a recorded file that is gone is refused, naming it");
    dp_wfm_compose_destroy (c);
    free (gone);
  }

  /* stdin: recorded as "-" with the hash of what was read. */
  DP_REQUIRE (write_file (data, SIX, 6) == 0);
  int p[2];
  DP_REQUIRE (t_pipe (p) == 0);
  DP_REQUIRE (t_write (p[1], SIX, 6) == 6);
  t_close (p[1]);
  const int saved = t_dup (0);
  DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
  t_close (p[0]);
  static const uint8_t zero[1] = { 0 };
  src.data_from_file           = "-";
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  c = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE (c != NULL);
  DP_REQUIRE (run_out (c, out, 200) == 48);
  rec = record_of (c);
  dp_wfm_compose_destroy (c);
  t_dup2 (saved, 0);
  t_close (saved);
  DP_REQUIRE_MSG (rec && strstr (rec, "\"data_from_file\":\t\"-\"")
                      && strstr (rec, ht),
                  "a stdin run records \"-\" and the hash of what it read");

  why = NULL;
  c   = dp_wfm_compose_from_json_at (rec, NULL, &why);
  DP_CHECK_MSG (c == NULL && why && strstr (why, "--data-from-file"),
                "a record of stdin is refused with no file given again, "
                "naming --data-from-file");
  dp_wfm_compose_destroy (c);
  why = NULL;
  c   = dp_wfm_compose_from_json_data (rec, NULL, "-", &why);
  DP_CHECK_MSG (c == NULL && why, "and from a pipe given again, which could "
                                  "only be checked after it was sent");
  dp_wfm_compose_destroy (c);
  why = NULL;
  c   = dp_wfm_compose_from_json_data (rec, NULL, data, &why);
  DP_CHECK_MSG (c != NULL, why ? why
                               : "it replays from the file that held "
                                 "stdin's octets");
  if (c)
    {
      DP_CHECK_MSG (run_out (c, out, 200) == 48 && as_bits (out, 48, got) == 0
                        && memcmp (got, want, 48) == 0,
                    "sending what stdin sent");
      dp_wfm_compose_destroy (c);
    }
  DP_REQUIRE (write_file (other, EDIT, 6) == 0);
  why = NULL;
  c   = dp_wfm_compose_from_json_data (rec, NULL, other, &why);
  DP_CHECK_MSG (c == NULL && names_hash (why, h6)
                    && names_hash (why, dp_hash64 (DP_HASH64_INIT, EDIT, 6)),
                "a file that is not what stdin held is refused, naming both "
                "hashes");
  dp_wfm_compose_destroy (c);
  free (rec);

  /* A file given for a scene with no stdin source names data it does not
     read. */
  why = NULL;
  c   = dp_wfm_compose_from_json_data (
      "{\"segments\":[{\"type\":\"tone\",\"num_samples\":8}]}", NULL, data,
      &why);
  DP_CHECK_MSG (c == NULL && why,
                "a file for stdin, given to a scene with none, is refused");
  dp_wfm_compose_destroy (c);

  DP_CHECK (remove (data) == 0 && remove (other) == 0);
  return 0;
}

/* What only the scene can say about a stream, and the pair's refusal on the
   object face -- both decided before anything is built. */
static int
test_a_scene_refuses_what_a_stream_cannot_do (void)
{
  static const uint8_t zero[1] = { 0 };
  dp_wfm_source_t      src     = data_line ();
  src.data_from_file           = "-";
  src.fill
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
  const char      *why = dp_wfm_scene_error (&seg, 1, 1, 0);
  DP_CHECK_MSG (why && strstr (why, "--repeat"),
                "a stream has no end to repeat: --repeat refused by name");
  why = dp_wfm_scene_error (&seg, 1, 0, 1);
  DP_CHECK_MSG (why && strstr (why, "--continuous"), "nor --continuous");
  seg.repeats = 2;
  why         = dp_wfm_scene_error (&seg, 1, 0, 0);
  DP_CHECK_MSG (why && strstr (why, "--repeats"),
                "nor a segment played twice");
  seg.repeats            = 0;
  dp_wfm_source_t two[2] = { src, src };
  seg.sources            = two;
  seg.n_sources          = 2;
  why                    = dp_wfm_scene_error (&seg, 1, 0, 0);
  DP_CHECK_MSG (why && strstr (why, "stdin"), "stdin feeds one source");
  seg.sources   = &src;
  seg.n_sources = 1;
  DP_CHECK_MSG (dp_wfm_scene_error (&seg, 1, 0, 0) == NULL,
                "once, unrepeated, it is a scene");

  /* The exclusive pair, on the object face: ONE declaration in the
     manifest, refused here from the row it generates. */
  uint8_t b[16] = { 1 };
  src.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .bits = b, .len = 16 };
  why = dp_wfm_source_error (&src);
  DP_CHECK_MSG (why && strstr (why, "data_from_file"),
                "data and data_from_file are refused together, by name");
  return 0;
}

/* Every refusal a data source declares, each asserting its sentence: a
   refusal is a claim, and its words are what a user reads. */
static int
test_every_data_refusal_names_its_fix (void)
{
  uint8_t bits[48];
  six_bits (bits);
  static const uint8_t zero[1] = { 0 };
  const dp_wfm_seq_t   data
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = 48 };
  const dp_wfm_seq_t fill
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = zero, .len = 1 };
  dp_wfm_source_t s;
  const char     *why;
#define REFUSED(words, what)                                                  \
  do                                                                          \
    {                                                                         \
      why = dp_wfm_source_error (&s);                                         \
      DP_CHECK_MSG (why && strstr (why, words), what);                        \
    }                                                                         \
  while (0)

  s      = data_line ();
  s.data = data;
  s.type = 0; /* a tone frames nothing */
  REFUSED ("--type bits", "a type that cannot frame: names the types");
  s      = data_line ();
  s.data = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 8 };
  REFUSED ("no bits of its own", "data:LEN as the data itself");

  /* A carried frame: it must have a data field, and --data-len agrees. */
  dp_wfm_frame_desc_t  plain, df;
  static const uint8_t two[2] = { 1, 0 };
  const dp_wfm_seq_t   lit2
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = two, .len = 2 };
  const dp_wfm_seq_t data16 = { .kind = DP_WFM_SEQ_DATA, .len = 16 };
  DP_REQUIRE (dp_wfm_frame_fixed (&plain, NULL, 0, &lit2, &lit2, 0) == 0);
  DP_REQUIRE (dp_wfm_frame_fixed (&df, NULL, 0, NULL, &data16, 0) == 0);
  s       = data_line ();
  s.data  = data;
  s.frame = &plain;
  REFUSED ("has none", "a carried frame with no data:LEN field");
  s.frame    = &df;
  s.data_len = 8;
  REFUSED ("--data-len must be 0", "--data-len against the frame's LEN");

  /* stdin and files: what each needs before a byte is read. */
  s                = data_line ();
  s.data_from_file = "-";
  s.fill           = fill;
  s.data_len       = 0;
  REFUSED ("give --data-len", "stdin has no length to take whole");
  s.data_from_file = "/no/such/dp_wfm_data_file.bin";
  REFUSED ("cannot be opened", "a missing file, taken whole");
  s.data_len = 8;
  REFUSED ("cannot be opened", "a missing file, in frames");

  /* data_len 0 takes a finite source whole, as ONE frame. */
  s                           = data_line ();
  s.data                      = data;
  s.data_len                  = 0;
  dp_wfm_segment_t        seg = { .sources = &s, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
  DP_REQUIRE (c != NULL);
  float _Complex out[100];
  DP_CHECK_MSG (dp_wfm_compose_execute (c, out, 100) == 48,
                "data_len 0: the whole 48-bit source is one frame");
  dp_wfm_compose_destroy (c);

  /* A C caller that skips dp_wfm_source_error: the attach and the length
     helpers refuse rather than build over nothing. */
  dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
      DP_WFM_SYNTH_BITS, 1e6, 0.0, 200.0, 0, 1, 1, 7, 0, 0, 0.0);
  DP_REQUIRE (syn != NULL);
  s       = data_line ();
  s.data  = data;
  s.frame = &plain;
  DP_CHECK_MSG (dp_wfm_source_attach_frame (syn, &s) == -1,
                "attach: a frame with no data field is not built");
  DP_CHECK_MSG (dp_wfm_source_data_frames (&s) == 0, "nor counted in frames");
  s.frame    = NULL;
  s.data_len = 40; /* 48 bits leave 8 over, and there is no fill */
  DP_CHECK_MSG (dp_wfm_source_attach_frame (syn, &s) == -1,
                "attach: a source create refuses is not attached");
  dp_wfm_synth_destroy (syn);
  dp_wfm_frame_desc_t bad = { 0 };
  DP_REQUIRE (dp_wfm_frame_add_field (&bad, "payload", &data16, 0) == 0);
  bad.field[bad.n_fields].bits = 16u; /* a derived field with no producer */
  bad.n_fields++;
  s.frame = &bad;
  DP_CHECK_MSG (dp_wfm_source_data_samples (&s, 1e6, 1) == 0,
                "a frame that does not lay out has no samples per frame");

  /* The scene reader: a "data_from_file" is a non-empty path, and a count
     beside a FINITE source is refused. */
  why = NULL;
  DP_CHECK_MSG (
      dp_wfm_compose_from_json_why (
          "{\"segments\":[{\"type\":\"bpsk\",\"data_from_file\":5}]}", &why)
              == NULL
          && why && strstr (why, "path of a file"),
      "a non-string data_from_file is refused by name");
  why = NULL;
  DP_CHECK_MSG (
      dp_wfm_compose_from_json_why (
          "{\"segments\":[{\"type\":\"bpsk\",\"data_from_file\":\"\"}]}", &why)
              == NULL
          && why && strstr (why, "path of a file"),
      "and so is an empty one");
  why = NULL;
  DP_CHECK_MSG (dp_wfm_compose_from_json_why (
                    "{\"segments\":[{\"type\":\"bpsk\",\"data\":\"0xABCD\","
                    "\"data_len\":8,\"num_samples\":64}]}",
                    &why)
                        == NULL
                    && why && strstr (why, "num_samples"),
                "a scene's count beside a finite source is refused by name");

  /* doppler#1153: a key no level takes is refused by name and place, at
     each of the seven objects a scene is made of. Before, every level
     dropped it in silence -- a top-level "fs" left every segment at 1.0. */
  {
    static const struct
    {
      const char *json, *says;
    } UNKNOWN[] = {
      { "{\"bogus\":1,\"segments\":[{\"type\":\"tone\"}]}",
        "the scene: unknown key \"bogus\"" },
      { "{\"segments\":[{\"type\":\"tone\",\"bogus\":1}]}",
        "segments[0]: unknown key \"bogus\"" },
      { "{\"segments\":[{\"type\":\"tone\"},{\"bogus\":1,"
        "\"sum\":[{\"type\":\"tone\"}]}]}",
        "segments[1]: unknown key \"bogus\"" },
      { "{\"segments\":[{\"sum\":[{\"type\":\"tone\"},"
        "{\"type\":\"tone\",\"bogus\":1}]}]}",
        "segments[0].sum[1]: unknown key \"bogus\"" },
      { "{\"segments\":[{\"type\":\"bits\",\"frame\":{\"bogus\":1,"
        "\"fields\":[{\"spec\":\"0x5\"}]}}]}",
        "segments[0].frame: unknown key \"bogus\"" },
      { "{\"segments\":[{\"type\":\"bits\",\"frame\":{\"fields\":"
        "[{\"spec\":\"0x5\"},{\"spec\":\"0x3\",\"bogus\":1}]}}]}",
        "segments[0].frame.fields[1]: unknown key \"bogus\"" },
      { "{\"segments\":[{\"sum\":[{\"type\":\"bits\",\"frame\":{\"fields\":"
        "[{\"spec\":\"0x5\"}],\"stages\":[{\"kind\":\"crc16\","
        "\"first_field\":0,\"n_fields\":1,\"bogus\":1}]}}]}]}",
        "segments[0].sum[0].frame.stages[0]: unknown key \"bogus\"" },
    };
    for (size_t k = 0; k < sizeof UNKNOWN / sizeof *UNKNOWN; k++)
      {
        why = NULL;
        dp_wfm_compose_state_t *c
            = dp_wfm_compose_from_json_why (UNKNOWN[k].json, &why);
        DP_CHECK_MSG (c == NULL && why && strstr (why, UNKNOWN[k].says),
                      UNKNOWN[k].says);
        dp_wfm_compose_destroy (c);
      }
    /* The same reader under `--frame FILE`: the frame is its root. */
    dp_wfm_frame_desc_t *fd = dp_wfm_frame_from_json (
        "{\"fields\":[{\"spec\":\"0x5\"}],\"bogus\":1}", &why);
    DP_CHECK_MSG (fd == NULL && why
                      && strstr (why, "the frame: unknown key \"bogus\""),
                  "a frame file's unknown key is refused by name");
    dp_wfm_frame_free (fd);

    /* The one #1153 was: a top-level "fs" names where fs goes. */
    why = NULL;
    DP_CHECK_MSG (dp_wfm_compose_from_json_why (
                      "{\"fs\":1e6,\"segments\":[{\"type\":\"tone\"}]}", &why)
                          == NULL
                      && why && strstr (why, "set segments[].fs"),
                  "a top-level fs is refused, naming segments[].fs");
  }

  /* An integer row is range-checked before the double cJSON read is
     converted: a value it cannot hold is undefined behaviour to convert,
     and a forged num_samples past a size_t used to size a buffer whose
     byte count wrapped. Each is refused, naming the key and its place.
     NaN cannot be spelled in JSON (cJSON refuses the text), and 1e400
     reads as +inf. */
  {
    static const struct
    {
      const char *json, *says;
    } BADNUM[] = {
      /* size_t: 2^64, negative, non-whole, huge, infinite. */
      { "{\"segments\":[{\"type\":\"tone\","
        "\"num_samples\":18446744073709551616}]}",
        "segments[0]: \"num_samples\" takes a whole, non-negative count" },
      { "{\"segments\":[{\"type\":\"tone\",\"num_samples\":-1}]}",
        "segments[0]: \"num_samples\" takes a whole" },
      { "{\"segments\":[{\"type\":\"tone\",\"num_samples\":1.5}]}",
        "segments[0]: \"num_samples\" takes a whole" },
      { "{\"segments\":[{\"type\":\"tone\",\"num_samples\":1e300}]}",
        "segments[0]: \"num_samples\" takes a whole" },
      { "{\"segments\":[{\"type\":\"tone\",\"num_samples\":1e400}]}",
        "segments[0]: \"num_samples\" takes a whole" },
      /* The hi end of a ranged count is a count too. */
      { "{\"segments\":[{\"type\":\"tone\",\"num_samples\":100,"
        "\"off_samples\":[0,1e300]}]}",
        "segments[0]: \"off_samples\" takes a whole" },
      /* In a sum, the source's place is named. */
      { "{\"segments\":[{\"sum\":[{\"type\":\"tone\"},"
        "{\"type\":\"qpsk\",\"sps\":3e9}]}]}",
        "segments[0].sum[1]: \"sps\" takes a number that fits an int" },
      { "{\"segments\":[{\"type\":\"tone\",\"seed\":4294967296}]}",
        "segments[0]: \"seed\" takes a number from 0 to 4294967295" },
      { "{\"segments\":[{\"type\":\"tone\",\"seed\":-1}]}",
        "segments[0]: \"seed\" takes a number from 0 to 4294967295" },
      /* int: the first value past INT_MAX, 2^31. */
      { "{\"segments\":[{\"type\":\"tone\",\"rrc_span\":2147483648}]}",
        "segments[0]: \"rrc_span\" takes a number that fits an int" },
      /* uint64_t: 2^64 itself, which (double)UINT64_MAX would admit. */
      { "{\"segments\":[{\"type\":\"tone\","
        "\"pn_poly\":18446744073709551616}]}",
        "segments[0]: \"pn_poly\" takes a number from 0 to "
        "18446744073709551615" },
    };
    for (size_t k = 0; k < sizeof BADNUM / sizeof *BADNUM; k++)
      {
        why = NULL;
        dp_wfm_compose_state_t *c
            = dp_wfm_compose_from_json_why (BADNUM[k].json, &why);
        DP_CHECK_MSG (c == NULL && why && strstr (why, BADNUM[k].says),
                      BADNUM[k].says);
        dp_wfm_compose_destroy (c);
      }
    /* The edges that still fit are read, not refused. */
    why                        = NULL;
    dp_wfm_compose_state_t *ok = dp_wfm_compose_from_json_why (
        "{\"segments\":[{\"type\":\"tone\",\"num_samples\":64,"
        "\"seed\":4294967295}]}",
        &why);
    DP_CHECK_MSG (ok != NULL, "in-range counts and seeds are read");
    dp_wfm_compose_destroy (ok);
    /* INT_MAX, and the largest double below 2^64 for a uint64_t row. */
    why = NULL;
    ok  = dp_wfm_compose_from_json_why (
        "{\"segments\":[{\"type\":\"tone\",\"num_samples\":64,"
        "\"rrc_span\":2147483647,\"pn_poly\":18446744073709549568}]}",
        &why);
    DP_CHECK_MSG (ok != NULL, "INT_MAX and 2^64 - 2048 are read");
    dp_wfm_compose_destroy (ok);
  }
#undef REFUSED
  return 0;
}

/* A relative "data_from_file" is the SCENE's: read from the scene's own
   directory, wherever the scene is read from. */
static int
test_a_scene_data_file_is_relative_to_the_scene (void)
{
  char      dir[512], data[600], scene[600];
  const int pid = (int)getpid ();
  snprintf (dir, sizeof dir, "%s", dp_test_tmpdir ());
  snprintf (data, sizeof data, "%s/dp_wfm_f6a_%d.bin", dir, pid);
  snprintf (scene, sizeof scene, "%s/dp_wfm_f6a_%d.json", dir, pid);
  FILE *f = fopen (data, "wb");
  DP_REQUIRE (f != NULL);
  DP_REQUIRE (fwrite (SIX, 1, 6, f) == 6);
  fclose (f);
  f = fopen (scene, "wb");
  DP_REQUIRE (f != NULL);
  fprintf (f,
           "{\"segments\":[{\"type\":\"bits\",\"modulation\":\"none\","
           "\"sps\":1,\"snr\":200,\"data_len\":16,"
           "\"data_from_file\":\"dp_wfm_f6a_%d.bin\"}]}",
           pid);
  fclose (f);
  const char             *why = NULL;
  dp_wfm_compose_state_t *c   = dp_wfm_compose_from_file_why (scene, &why);
  DP_CHECK_MSG (c != NULL, why ? why : "a scene beside its data composes");
  if (c)
    {
      float _Complex out[100];
      uint8_t got[48], want[48];
      six_bits (want);
      DP_CHECK_MSG (dp_wfm_compose_execute (c, out, 100) == 48
                        && as_bits (out, 48, got) == 0
                        && memcmp (got, want, 48) == 0,
                    "the relative path read the scene's file: its 3 frames");
      dp_wfm_compose_destroy (c);
    }
  DP_CHECK (remove (scene) == 0 && remove (data) == 0);
  return 0;
}

/* doppler#1733: a scene whose segments differ in fs, read by rate. Every
   block is at one rate and says which; together the blocks are the same
   samples, byte for byte, as dp_wfm_compose_execute()'s; a run of
   segments that SHARE a rate (here a repeated one, then the loop back to
   segment 0 with --repeat) is never cut; and dp_wfm_scene_fs() answers 0.0
   for the scene and the shared rate for one that agrees. */
static int
test_a_mixed_rate_scene_reads_one_rate_a_block (void)
{
  dp_wfm_source_t src
      = { .type = DP_WFM_SYNTH_TONE, .freq = 1e3, .snr = 100.0 };
  dp_wfm_segment_t segs[3] = {
    { .sources     = &src,
      .n_sources   = 1,
      .fs          = 6e6,
      .num_samples = 300,
      .repeats     = 2,
      .off_samples = 7 },
    { .sources = &src, .n_sources = 1, .fs = 2e6, .num_samples = 200 },
    { .sources = &src, .n_sources = 1, .fs = 2e6, .num_samples = 100 },
  };
  DP_CHECK_MSG (dp_wfm_scene_fs (segs, 3) == 0.0, "a mixed scene: no fs");
  DP_CHECK_MSG (dp_wfm_scene_fs (segs + 1, 2) == 2e6, "an agreeing one: it");

  /* two passes (repeat): 2 x 307 at 6e6, then 300 at 2e6, then again */
  const size_t    n = 2 * (2 * 307 + 300);
  float _Complex *a = malloc (n * sizeof *a), *b = malloc (n * sizeof *b);
  dp_wfm_compose_state_t *ca = dp_wfm_compose_create (segs, 3, 1, 0);
  dp_wfm_compose_state_t *cb = dp_wfm_compose_create (segs, 3, 1, 0);
  DP_REQUIRE (a && b && ca && cb);
  DP_CHECK (dp_wfm_compose_execute (ca, a, n) == n);

  static const struct
  {
    size_t n;
    double fs;
  } want[]   = { { 614, 6e6 }, { 300, 2e6 }, { 614, 6e6 }, { 300, 2e6 } };
  size_t got = 0, k = 0;
  int    blocks_ok = 1;
  while (got < n)
    {
      double fs = -1.0;
      size_t m  = dp_wfm_compose_execute_rate (cb, b + got, n - got, &fs);
      if (m == 0 || k >= 4 || m != want[k].n || fs != want[k].fs)
        blocks_ok = 0;
      if (m == 0)
        break;
      got += m;
      k++;
    }
  DP_CHECK_MSG (blocks_ok && k == 4,
                "one rate a block, cut only where the rate changes");
  DP_CHECK_MSG (got == n && memcmp (a, b, n * sizeof *a) == 0,
                "the same samples as execute(), byte for byte");
  free (a);
  free (b);
  dp_wfm_compose_destroy (ca);
  dp_wfm_compose_destroy (cb);
  return 0;
}

/* The early end, consumed a few samples at a time: the run stops on the
   frame boundary however the reads are chunked, and with an RRC shaper --
   which pulls symbols ahead of the output -- it still stops there. */
static int
test_a_stream_ends_on_its_frame_however_it_is_read (void)
{
  for (int shaped = 0; shaped < 2; shaped++)
    {
      int p[2];
      DP_REQUIRE (t_pipe (p) == 0);
      DP_REQUIRE (t_write (p[1], SIX, 6) == 6);
      t_close (p[1]);
      const int saved = t_dup (0);
      DP_REQUIRE (saved >= 0 && t_dup2 (p[0], 0) == 0);
      t_close (p[0]);

      static const uint8_t zero[1] = { 0 };
      dp_wfm_source_t      src     = data_line ();
      src.data_from_file           = "-";
      src.fill = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                 .bits = zero,
                                 .len  = 1 };
      src.sps  = 4;
      if (shaped)
        {
          src.pulse    = 1; /* rrc */
          src.rrc_beta = 0.35;
          src.rrc_span = 2;
        }
      dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1e6 };
      dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
      DP_REQUIRE (c != NULL);
      float _Complex out[8];
      size_t total = 0, n;
      while ((n = dp_wfm_compose_execute (c, out, 3)) > 0)
        total += n;
      DP_CHECK_MSG (total == 3u * 16u * 4u,
                    shaped ? "rrc, read 3 at a time: 3 frames, then the end"
                           : "read 3 at a time: 3 frames, then the end");
      dp_wfm_compose_destroy (c);
      t_dup2 (saved, 0);
      t_close (saved);
    }
  return 0;
}

/* Samples a composer emits, run to its end. */
static size_t
drain (dp_wfm_compose_state_t *c)
{
  float _Complex out[256];
  size_t total = 0, n;
  while ((n = dp_wfm_compose_execute (c, out, 256)) > 0)
    total += n;
  return total;
}

/* doppler#1729: num_samples is 0 by default, "derive it". Sources that set
   the segment's length -- a finite data source, a lone dsss burst -- REFUSE
   a count given beside them, on every face, from ONE rule
   (dp_wfm_scene_error); before, the object face dropped it in silence. A
   plain segment derives DP_WFM_NUM_SAMPLES_PLAIN and keeps a count it is
   given. */
static int
test_num_samples_derives_or_is_refused (void)
{
  static const uint8_t bits32[32] = { 1, 0, 1, 1, 0, 1 };
  static const uint8_t acq[8]     = { 1, 0, 1, 1, 0, 0, 1, 0 };
  dp_wfm_source_t      data       = data_line (); /* 16-bit frames */
  data.data                       = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                                    .bits = bits32,
                                                    .len  = 32 };
  dp_wfm_source_t burst
      = { .type      = DP_WFM_SYNTH_DSSS,
          .snr       = 200.0,
          .seed      = 1,
          .sps       = 2,
          .pn_length = 7,
          .acq_reps  = 2,
          .acq_code
          = { .kind = DP_WFM_SEQ_LITERAL, .bits = acq, .len = sizeof acq } };
  dp_wfm_source_t plain = { .type = 0, .snr = 200.0, .seed = 1, .sps = 1 };

  const struct
  {
    const char      *name;
    dp_wfm_source_t *src;
    int              sets; /* dp_wfm_segment_sets_length */
    size_t           on;   /* what 0 derives */
  } cases[] = {
    { "a finite data source", &data, 1,
      (size_t)dp_wfm_source_data_samples (&data, 1e6, 2) },
    { "a lone dsss burst", &burst, 1,
      dp_wfm_source_dsss_nchips (&burst) * 2u },
    { "a plain segment", &plain, 0, DP_WFM_NUM_SAMPLES_PLAIN },
  };
  DP_REQUIRE_MSG (cases[0].on == 32 && cases[1].on == 8 * 2 * 2,
                  "the derived on-times are what the sources say");
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    {
      dp_wfm_segment_t g
          = { .sources = cases[k].src, .n_sources = 1, .fs = 1e6 };
      DP_CHECK_MSG (dp_wfm_segment_sets_length (&g) == cases[k].sets,
                    cases[k].name);

      /* 0 derives it, and the run is exactly that long. */
      dp_wfm_compose_state_t *c = dp_wfm_compose_create (&g, 1, 0, 0);
      DP_REQUIRE_MSG (c, cases[k].name);
      size_t                  ns = 0;
      const dp_wfm_segment_t *rs
          = dp_wfm_compose_segments (c, &ns, NULL, NULL);
      DP_CHECK_MSG (rs[0].num_samples == cases[k].on, cases[k].name);
      DP_CHECK_MSG (drain (c) == cases[k].on, cases[k].name);
      dp_wfm_compose_destroy (c);

      /* A count given, plain or ranged: refused beside sources that set
         the length, with the one reason; kept by a plain segment. */
      for (int ranged = 0; ranged < 2; ranged++)
        {
          g.num_samples    = ranged ? 0 : 100;
          g.num_samples_hi = ranged ? 100 : 0;
          g.ranged         = ranged ? DP_WFM_RANGE_NUM_SAMPLES : 0u;
          const char *why  = "untouched";
          c                = dp_wfm_compose_create_why (&g, 1, 0, 0, &why);
          if (cases[k].sets)
            {
              DP_CHECK_MSG (c == NULL && why == dp_wfm_why_count_derived,
                            cases[k].name);
              DP_CHECK_MSG (dp_wfm_scene_error (&g, 1, 0, 0)
                                == dp_wfm_why_count_derived,
                            cases[k].name);
            }
          else
            {
              DP_CHECK_MSG (c != NULL, cases[k].name);
              if (c && !ranged)
                DP_CHECK_MSG (drain (c) == 100, "a plain count is kept");
            }
          dp_wfm_compose_destroy (c);
        }
    }

  /* A scene lands on the same rule, with the same reason. */
  const char *why = NULL;
  DP_CHECK_MSG (dp_wfm_compose_from_json_why (
                    "{\"segments\":[{\"type\":\"bits\",\"data\":\"0xABCD\","
                    "\"data_len\":8,\"num_samples\":64}]}",
                    &why)
                        == NULL
                    && why == dp_wfm_why_count_derived,
                "a scene's count beside a finite source: the one reason");

  /* A record of a burst omits its derived count, so it replays. */
  dp_wfm_segment_t        g = { .sources = &burst, .n_sources = 1, .fs = 1e6 };
  dp_wfm_compose_state_t *c = dp_wfm_compose_create (&g, 1, 0, 0);
  DP_REQUIRE (c != NULL);
  size_t                  ns = 0;
  const dp_wfm_segment_t *rs = dp_wfm_compose_segments (c, &ns, NULL, NULL);
  char                   *js = dp_wfm_spec_to_json (rs, ns, 0, 0, 0, 0.0);
  DP_REQUIRE (js != NULL);
  DP_CHECK_MSG (strstr (js, "num_samples") == NULL,
                "a burst's record omits the count it derives");
  dp_wfm_compose_state_t *r = dp_wfm_compose_from_json (js);
  DP_CHECK_MSG (r != NULL && drain (r) == cases[1].on,
                "and the record replays to the same run");
  dp_wfm_compose_destroy (r);
  free (js);
  dp_wfm_compose_destroy (c);
  return 0;
}

/* The scene reader's field sizes (#3321). "bits" is a JSON number, and a
   JSON double holds a whole number exactly only below 2^53: a larger one, a
   fraction or a negative is refused by name, before any cast to size_t. The
   2^64 - 2048 that wrapped the layout on main is refused here.

   Prediction (written before the sabotage runs): with this check removed
   and the layout's checked sums kept, the scene is refused by the layout
   instead, so the scene stays refused; with both removed, the wrapped frame
   assembles out of bounds and the scene goes red under test-asan. */
static int
test_scene_field_bits (void)
{
  const char *why = NULL;
  DP_CHECK_MSG (
      dp_wfm_compose_from_json_why (
          "{\"version\":1,\"segments\":[{\"type\":\"bits\",\"fs\":1e6,"
          "\"sps\":4,\"modulation\":\"bpsk\",\"snr\":100.0,\"snr_mode\":"
          "\"fs\","
          "\"frame\":{\"fields\":["
          "{\"name\":\"hdr\",\"spec\":\"0101110001011100\"},"
          "{\"name\":\"payload\",\"spec\":\"pn:4000:5\"},"
          "{\"name\":\"crc\",\"bits\":18446744073709549568,"
          "\"derived_by\":1}],"
          "\"stages\":[{\"kind\":\"crc16\",\"first_field\":1,"
          "\"n_fields\":2}]}}]}",
          &why)
              == NULL
          && why != NULL,
      "the scene's 2^64 - 2048-bit crc is refused (#3321)");
  DP_CHECK_MSG (why && strstr (why, "below 2^53"),
                "the wrap scene's refusal names the bound it broke (#3321)");
  why = NULL;
  DP_CHECK_MSG (
      dp_wfm_compose_from_json_why (
          "{\"version\":1,\"segments\":[{\"type\":\"bits\",\"fs\":1e6,"
          "\"sps\":4,\"modulation\":\"bpsk\",\"snr\":100.0,\"snr_mode\":"
          "\"fs\","
          "\"frame\":{\"fields\":["
          "{\"name\":\"payload\",\"spec\":\"pn:4000:5\"},"
          "{\"name\":\"crc\",\"bits\":16.5,\"derived_by\":1}],"
          "\"stages\":[{\"kind\":\"crc16\",\"first_field\":0,"
          "\"n_fields\":2}]}}]}",
          &why)
              == NULL
          && why && strstr (why, "whole number"),
      "a fractional \"bits\" is refused by name");
  /* An emitting stage that shrinks the frame (12 bits from 24): refused by the
     layout before any assembly, so no write lands below the buffer (#3328). */
  DP_CHECK_MSG (
      dp_wfm_compose_from_json_why (
          "{\"version\":1,\"segments\":[{\"type\":\"bits\",\"fs\":1e6,"
          "\"sps\":4,\"modulation\":\"bpsk\",\"snr\":100.0,"
          "\"snr_mode\":\"fs\",\"frame\":{\"fields\":["
          "{\"name\":\"a\",\"spec\":\"01010101\"},"
          "{\"name\":\"b\",\"spec\":\"01010101\"},"
          "{\"name\":\"c\",\"spec\":\"01010101\"}],"
          "\"stages\":[{\"kind\":3,\"first_field\":0,\"n_fields\":3,"
          "\"emit_num\":1,\"emit_den\":2}]}}]}",
          &why)
          == NULL,
      "an emitting stage that shrinks the frame is refused (#3328)");
  DP_CHECK_MSG (why && strstr (why, "must not shrink it"),
                "the shrink scene's refusal names the shrink (#3328)");
  return 0;
}

/* A frequency past half the rate is refused by the one validator, for a
   source on its own and in a scene (#3592). Each row is one side of one
   edge, so dropping any single comparison turns a row red: the sign, each
   end of a range, a chirp's end. Exactly half is accepted. */
static int
test_a_frequency_past_half_the_rate_is_refused (void)
{
  const double past = 0.5000001;
  const struct
  {
    int         type;
    unsigned    ranged;
    double      f, f_hi, e, e_hi, fs;
    const char *field; /* NULL: accepted */
  } row[] = {
    { DP_WFM_SYNTH_TONE, 0, 0.5, 0, 0, 0, 1.0, NULL },
    { DP_WFM_SYNTH_TONE, 0, -0.5, 0, 0, 0, 1.0, NULL },
    { DP_WFM_SYNTH_TONE, 0, past, 0, 0, 0, 1.0, "freq" },
    { DP_WFM_SYNTH_TONE, 0, -past, 0, 0, 0, 1.0, "freq" },
    { DP_WFM_SYNTH_TONE, 0, 2e5, 0, 0, 0, 1e6, NULL },
    { DP_WFM_SYNTH_TONE, 0, 6e5, 0, 0, 0, 1e6, "freq" },
    { DP_WFM_SYNTH_TONE, 0, (double)NAN, 0, 0, 0, 1.0, "freq" },
    { DP_WFM_SYNTH_QPSK, 0, past, 0, 0, 0, 1.0, "freq" },
    { DP_WFM_SYNTH_TONE, DP_WFM_RANGE_FREQ, -0.5, 0.5, 0, 0, 1.0, NULL },
    { DP_WFM_SYNTH_TONE, DP_WFM_RANGE_FREQ, 0, past, 0, 0, 1.0, "freq" },
    { DP_WFM_SYNTH_TONE, DP_WFM_RANGE_FREQ, -past, 0, 0, 0, 1.0, "freq" },
    /* freq_hi and f_end_hi are read only when their range is set */
    { DP_WFM_SYNTH_CHIRP, 0, 0, 9, 0.1, 9, 1.0, NULL },
    { DP_WFM_SYNTH_CHIRP, 0, -0.5, 0, 0.5, 0, 1.0, NULL },
    { DP_WFM_SYNTH_CHIRP, 0, 0, 0, past, 0, 1.0, "f_end" },
    { DP_WFM_SYNTH_CHIRP, 0, 0, 0, -past, 0, 1.0, "f_end" },
    { DP_WFM_SYNTH_CHIRP, DP_WFM_RANGE_FEND, 0, 0, 0, past, 1.0, "f_end" },
    { DP_WFM_SYNTH_CHIRP, DP_WFM_RANGE_FEND, 0, 0, -past, 0, 1.0, "f_end" },
    /* f_end is a chirp's, and a noise source has no carrier */
    { DP_WFM_SYNTH_TONE, 0, 0, 0, 9, 0, 1.0, NULL },
    { DP_WFM_SYNTH_NOISE, 0, 9, 0, 0, 0, 1.0, NULL },
  };
  for (size_t i = 0; i < sizeof row / sizeof *row; i++)
    {
      dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
      s.type            = row[i].type;
      s.ranged          = row[i].ranged;
      s.freq            = row[i].f;
      s.freq_hi         = row[i].f_hi;
      s.f_end           = row[i].e;
      s.f_end_hi        = row[i].e_hi;
      s.span            = 64;
      char at[32];
      (void)snprintf (at, sizeof at, "row %zu", i);
      const char *why = dp_wfm_source_to_synth_error (&s, row[i].fs);
      DP_CHECK_MSG ((why != NULL) == (row[i].field != NULL), at);
      /* on its own, the sentence starts at the field */
      if (why && row[i].field)
        DP_CHECK_MSG (strncmp (why, row[i].field, strlen (row[i].field)) == 0,
                      at);
      dp_wfm_synth_state_t *y = dp_wfm_source_to_synth (&s, row[i].fs);
      DP_CHECK_MSG ((y == NULL) == (row[i].field != NULL), at);
      dp_wfm_synth_destroy (y);
    }

  /* in a scene the sentence starts at the source's place, spelled as the
     scene file spells it, and a composer refuses with the same one */
  dp_wfm_source_t good = DP_WFM_SOURCE_DEFAULTS, bad = DP_WFM_SOURCE_DEFAULTS;
  bad.freq                 = 2e5;
  dp_wfm_source_t  pair[2] = { good, bad };
  dp_wfm_segment_t scene[2]
      = { DP_WFM_SEGMENT_DEFAULTS, DP_WFM_SEGMENT_DEFAULTS };
  scene[0].sources     = &good;
  scene[0].n_sources   = 1;
  scene[0].num_samples = 8;
  scene[1].sources     = &bad;
  scene[1].n_sources   = 1;
  scene[1].num_samples = 8;
  const char *why      = dp_wfm_scene_error (scene, 2, 0, 0);
  DP_CHECK (why && strstr (why, "segments[1]: freq 200000 ") == why);
  DP_CHECK (why && strstr (why, "give fs"));
  scene[1].sources   = pair;
  scene[1].n_sources = 2;
  why                = NULL;
  DP_CHECK (dp_wfm_compose_create_why (scene, 2, 0, 0, &why) == NULL);
  DP_CHECK (why && strstr (why, "segments[1].sum[1]: freq 200000 ") == why);
  scene[1].fs = 1e6;
  DP_CHECK (dp_wfm_scene_error (scene, 2, 0, 0) == NULL);
  return 0;
}

/* A scene that opens faster and faster needs more room per refill as it goes.
   The renderer has to give the channel's own output, sample for sample, and
   not lose the end of a refill (doppler#4271). -50,000 ppm/s for 4 s is no
   flight: it moves the scale from 1 to 0.8, so that a refill of 4,096 samples
   needs 5,121 places where it began with 4,098.
   Sabotage: do not grow the holdover in render_pull(). */
static int
test_ramp_outgrows_the_holdover (void)
{
  const double    fs = 1.0e5, rate = -5.0e4;
  const size_t    n_in = 400000u;
  dp_wfm_source_t src  = DP_WFM_SOURCE_DEFAULTS;
  src.type             = DP_WFM_SYNTH_PN;
  src.sps              = 4;
  dp_wfm_synth_state_t *syn
      = dp_wfm_compose_build_synth (&src, fs, n_in, 0.0, 100.0, 0.0, 0, 0, 0);
  dp_doppler_channel_state_t *ch
      = dp_doppler_channel_create (fs, src.carrier_hz, 0.0, rate);
  DP_REQUIRE (syn && ch);
  const size_t    cap  = dp_doppler_channel_execute_max_out (ch, n_in);
  float _Complex *in   = malloc (n_in * sizeof *in);
  float _Complex *want = malloc (cap * sizeof *want);
  float _Complex *got  = malloc (cap * sizeof *got);
  DP_REQUIRE (in && want && got);
  dp_wfm_synth_steps (syn, in, n_in);
  const size_t n = dp_doppler_channel_execute (ch, in, n_in, want, cap);
  DP_REQUIRE (n > n_in);

  dp_wfm_render_t *r = dp_wfm_compose_build_render (
      &src, fs, n_in, 0.0, 100.0, 0.0, 0.0, rate, 0, 0, 0, NULL);
  DP_REQUIRE (r != NULL);
  dp_wfm_render_steps (r, got, n);
  DP_CHECK (memcmp (got, want, n * sizeof *got) == 0);

  dp_wfm_render_destroy (r);
  dp_doppler_channel_destroy (ch);
  dp_wfm_synth_destroy (syn);
  free (got);
  free (want);
  free (in);
  return 0;
}

int
main (void)
{
  DP_CHECK (test_ramp_outgrows_the_holdover () == 0);

  test_scene_field_bits ();
  test_a_frequency_past_half_the_rate_is_refused ();
  /* tone @100kHz (1000 on, 500 off), then qpsk (4096 on, 0 off). */
  dp_wfm_source_t  src0    = { .type      = 0,
                               .freq      = 1e5,
                               .snr       = 100.0,
                               .snr_mode  = 0,
                               .seed      = 1,
                               .sps       = 8,
                               .pn_length = 7,
                               .pn_poly   = 0 };
  dp_wfm_source_t  src1    = { .type      = 4,
                               .freq      = 0,
                               .snr       = 100.0,
                               .snr_mode  = 0,
                               .seed      = 5,
                               .sps       = 8,
                               .pn_length = 7,
                               .pn_poly   = 0 };
  dp_wfm_segment_t segs[2] = {
    { .sources     = &src0,
      .n_sources   = 1,
      .fs          = 1e6,
      .num_samples = 1000,
      .off_samples = 500 },
    { .sources     = &src1,
      .n_sources   = 1,
      .fs          = 1e6,
      .num_samples = 4096,
      .off_samples = 0 },
  };

  /* ── NULL composer: every entry point is NULL-safe (#2647) ── */
  {
    float _Complex nb[4];
    double fs  = -1.0;
    size_t nn  = 7;
    int    rep = 7, cont = 7;
    DP_CHECK (dp_wfm_compose_execute (NULL, nb, 4) == 0);
    DP_CHECK (dp_wfm_compose_execute_rate (NULL, nb, 4, &fs) == 0);
    DP_CHECK (fs == -1.0); /* left untouched when no samples are written */
    DP_CHECK (dp_wfm_compose_segments (NULL, &nn, &rep, &cont) == NULL);
    DP_CHECK (nn == 0 && rep == 0 && cont == 0);
  }

  /* ── once-through: collect the whole stream in odd-sized chunks ── */
  dp_wfm_compose_state_t *c = dp_wfm_compose_create (segs, 2, 0, 0);
  DP_REQUIRE_MSG (c, "create");
  static float _Complex all[8192];
  size_t total = 0, n;
  float _Complex buf[777];
  while ((n = dp_wfm_compose_execute (c, buf, 777)) > 0)
    {
      DP_REQUIRE_MSG (total + n <= 8192, "overflow");
      for (size_t i = 0; i < n; i++)
        all[total + i] = buf[i];
      total += n;
    }
  DP_REQUIRE_MSG (total == 1000 + 500 + 4096, "total sample count");

  /* tone region non-zero; off region exactly zero; qpsk region non-zero */
  for (size_t i = 0; i < 1000; i++)
    DP_REQUIRE_MSG (all[i] != 0.0f, "tone region should be non-zero");
  for (size_t i = 1000; i < 1500; i++)
    DP_REQUIRE_MSG (all[i] == 0.0f, "off-time gap should be zero");
  for (size_t i = 1500; i < 1500 + 4096; i++)
    DP_REQUIRE_MSG (all[i] != 0.0f, "qpsk region should be non-zero");

  /* tone sits at +0.1 cyc/sample (100kHz / 1MHz): correlation ≈ 1 */
  double re = 0, im = 0;
  for (int k = 0; k < 1000; k++)
    {
      double ph = -2.0 * M_PI * 0.1 * k;
      re += creal (all[k]) * cos (ph) - cimag (all[k]) * sin (ph);
      im += creal (all[k]) * sin (ph) + cimag (all[k]) * cos (ph);
    }
  DP_REQUIRE_MSG (sqrt (re * re + im * im) / 1000.0 > 0.95,
                  "tone freq/correlation");
  dp_wfm_compose_destroy (c);

  /* ── repeat: the sequence loops, execute never returns short ── */
  dp_wfm_compose_state_t *r = dp_wfm_compose_create (segs, 2, 1, 0);
  DP_REQUIRE_MSG (r, "create repeat");
  for (int it = 0; it < 8; it++)
    DP_REQUIRE_MSG (dp_wfm_compose_execute (r, all, 8192) == 8192,
                    "repeat loops full");
  dp_wfm_compose_destroy (r);

  /* ── JSON round-trip: spec → JSON → spec produces identical output ── */
  char *json = dp_wfm_spec_to_json (segs, 2, 0, 0, 0, 0.0);
  DP_REQUIRE_MSG (json, "to_json");
  DP_REQUIRE_MSG (strstr (json, "\"tone\"") && strstr (json, "\"qpsk\""),
                  "type names");
  DP_REQUIRE_MSG (strstr (json, "\"version\""), "version tag");
  dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (json);
  DP_REQUIRE_MSG (jc, "from_json");
  static float _Complex jall[8192];
  size_t jtotal = 0;
  while ((n = dp_wfm_compose_execute (jc, buf, 777)) > 0)
    {
      for (size_t i = 0; i < n; i++)
        jall[jtotal + i] = buf[i];
      jtotal += n;
    }
  DP_REQUIRE_MSG (jtotal == total, "round-trip sample count");
  /* re-collect the direct stream for a byte comparison */
  dp_wfm_compose_state_t *d      = dp_wfm_compose_create (segs, 2, 0, 0);
  size_t                  dtotal = 0;
  while ((n = dp_wfm_compose_execute (d, buf, 777)) > 0)
    {
      for (size_t i = 0; i < n; i++)
        all[dtotal + i] = buf[i];
      dtotal += n;
    }
  for (size_t i = 0; i < total; i++)
    DP_REQUIRE_MSG (jall[i] == all[i],
                    "JSON round-trip must be sample-identical");
  dp_wfm_compose_destroy (jc);
  dp_wfm_compose_destroy (d);

  /* bad spec → NULL (unknown type, empty segments) */
  DP_REQUIRE_MSG (
      !dp_wfm_compose_from_json ("{\"segments\":[{\"type\":\"bogus\"}]}"),
      "unknown type rejected");
  DP_REQUIRE_MSG (!dp_wfm_compose_from_json ("{\"segments\":[]}"),
                  "empty rejected");

  free (json);

  /* ── json-template: the dumped example must parse and compose ── */
  {
    char *tpl = dp_wfm_spec_template_json ();
    DP_REQUIRE_MSG (tpl, "template built");
    DP_REQUIRE_MSG (strstr (tpl, "\"version\""), "template version tag");
    DP_REQUIRE_MSG (strstr (tpl, "\"sum\""),
                    "template shows a multi-source segment");
    dp_wfm_compose_state_t *tc = dp_wfm_compose_from_json (tpl);
    DP_REQUIRE_MSG (tc, "template round-trips through from_json");
    size_t tt = 0;
    while ((n = dp_wfm_compose_execute (tc, buf, 777)) > 0)
      tt += n;
    /* 10000 tone + (8000 on + 2000 off gap) bits + 10000 mix */
    DP_REQUIRE_MSG (tt == 30000, "template sample count");
    dp_wfm_compose_destroy (tc);
    free (tpl);
  }

  /* ── symbols JSON round-trip (gh #331): a type="symbols" source carries an
   *    explicit complex constellation array that must survive to_json →
   *    from_json. Both the 1-source inline serializer and the multi-source
   *    "sum" serializer are exercised; each must compose sample-identically.
   * ──
   */
  {
    float _Complex c0[8] = { 1 + 1 * I, -1 + 1 * I, 1 - 1 * I,  -1 - 1 * I,
                             1 + 1 * I, 1 - 1 * I,  -1 + 1 * I, -1 - 1 * I };
    float _Complex c1[8] = { 1 - 1 * I,  1 + 1 * I, -1 - 1 * I, -1 + 1 * I,
                             -1 - 1 * I, 1 + 1 * I, 1 - 1 * I,  -1 + 1 * I };
    dp_wfm_source_t a0   = { .type      = DP_WFM_SYNTH_SYMBOLS,
                             .snr       = 100.0,
                             .seed      = 1,
                             .sps       = 4,
                             .symbols   = c0,
                             .n_symbols = 8 };
    dp_wfm_source_t a1   = { .type      = DP_WFM_SYNTH_SYMBOLS,
                             .snr       = 100.0,
                             .seed      = 2,
                             .sps       = 4,
                             .level     = -3.0,
                             .symbols   = c1,
                             .n_symbols = 8 };
    /* both the inline (1-source) and "sum" (2-source) serializer paths */
    dp_wfm_source_t  one[1]   = { a0 };
    dp_wfm_source_t  both[2]  = { a0, a1 };
    dp_wfm_segment_t segs2[2] = {
      { .sources = one, .n_sources = 1, .fs = 1e6, .num_samples = 256 },
      { .sources = both, .n_sources = 2, .fs = 1e6, .num_samples = 256 }
    };
    char *js = dp_wfm_spec_to_json (segs2, 2, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (js, "symbols to_json");
    DP_REQUIRE_MSG (strstr (js, "\"symbols\""),
                    "symbols type + array serialized");
    dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (js);
    DP_REQUIRE_MSG (jc, "symbols from_json");
    dp_wfm_compose_state_t *dc = dp_wfm_compose_create (segs2, 2, 0, 0);
    DP_REQUIRE_MSG (jc && dc, "symbols states built");
    float _Complex ja[600], da[600];
    size_t jt = 0, dt = 0;
    while ((n = dp_wfm_compose_execute (jc, buf, 333)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          ja[jt + i] = buf[i];
        jt += n;
      }
    while ((n = dp_wfm_compose_execute (dc, buf, 333)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          da[dt + i] = buf[i];
        dt += n;
      }
    DP_REQUIRE_MSG (jt == dt && jt == 512, "symbols round-trip sample count");
    int ok = 1;
    for (size_t i = 0; i < jt; i++)
      if (ja[i] != da[i])
        ok = 0;
    DP_REQUIRE_MSG (
        ok, "symbols JSON round-trip must be sample-identical (gh #331)");
    dp_wfm_compose_destroy (jc);
    dp_wfm_compose_destroy (dc);
    free (js);
  }

  /* ── level: a segment at -6.0206 dBFS is the level-0 stream × 0.5 ── */
  {
    dp_wfm_source_t src0
        = { .type = 0, .snr = 100.0, .seed = 1, .sps = 8, .pn_length = 7 };
    dp_wfm_source_t src6 = src0;
    src6.level           = -6.020599913; /* gain 0.5 */
    dp_wfm_segment_t s0
        = { .sources = &src0, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
    dp_wfm_segment_t s6
        = { .sources = &src6, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
    float _Complex a[64], b[64];
    dp_wfm_compose_state_t *ca = dp_wfm_compose_create (&s0, 1, 0, 0);
    dp_wfm_compose_state_t *cb = dp_wfm_compose_create (&s6, 1, 0, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (ca, a, 64) == 64, "level a");
    DP_REQUIRE_MSG (dp_wfm_compose_execute (cb, b, 64) == 64, "level b");
    int ok = 1;
    for (int i = 0; i < 64; i++)
      if (cabsf (b[i] - a[i] * 0.5f) > 1e-6f)
        ok = 0;
    DP_REQUIRE_MSG (ok, "level -6 dBFS == 0.5 * level-0 stream");
    dp_wfm_compose_destroy (ca);
    dp_wfm_compose_destroy (cb);
  }

  /* ── 1 source ≡ bundled: a noisy single source == direct dp_wfm_synth_steps
   * ──
   */
  {
    dp_wfm_source_t  src = { .type      = 4, /* qpsk */
                             .snr       = 9.0,
                             .snr_mode  = 3,
                             .seed      = 7,
                             .sps       = 4,
                             .pn_length = 7 };
    dp_wfm_segment_t seg
        = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 200 };
    float _Complex viac[200], direct[200];
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c, viac, 200) == 200,
                    "1src execute");
    dp_wfm_compose_destroy (c);
    dp_wfm_synth_state_t *s
        = dp_wfm_synth_create (4, 1e6, 0.0, 9.0, 3, 7, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_steps (s, direct, 200);
    dp_wfm_synth_destroy (s);
    int ok = 1;
    for (int i = 0; i < 200; i++)
      if (viac[i]
          != direct[i]) /* same dp_wfm_synth_steps call → bit-identical */
        ok = 0;
    DP_REQUIRE_MSG (
        ok, "1-source segment == bundled dp_wfm_synth_steps (bit-exact)");
  }

  /* ── 2-source accumulate: segment sum == g0*synth0 + g1*synth1 ── */
  {
    dp_wfm_source_t srcs[2] = {
      { .type = 0, .freq = 0.0, .snr = 100.0, .seed = 1 }, /* tone */
      { .type  = 0,
        .freq  = 2e5,
        .snr   = 100.0,
        .seed  = 2,
        .level = -6.020599913 }, /* tone -6 dB */
    };
    dp_wfm_segment_t seg
        = { .sources = srcs, .n_sources = 2, .fs = 1e6, .num_samples = 100 };
    float _Complex sum[100];
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c, sum, 100) == 100,
                    "2src execute");
    dp_wfm_compose_destroy (c);
    /* reference: render each source and add with the same gains + order. */
    dp_wfm_synth_state_t *sa
        = dp_wfm_synth_create (0, 1e6, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *sb
        = dp_wfm_synth_create (0, 1e6, 2e5, 100.0, 0, 2, 1, 7, 0, 0, 0.0);
    float _Complex ba[100], bb[100];
    dp_wfm_synth_steps (sa, ba, 100);
    dp_wfm_synth_steps (sb, bb, 100);
    dp_wfm_synth_destroy (sa);
    dp_wfm_synth_destroy (sb);
    float gb = (float)pow (10.0, -6.020599913 / 20.0);
    int   ok = 1;
    for (int i = 0; i < 100; i++)
      {
        float _Complex ref = ba[i] + gb * bb[i];
        if (cabsf (sum[i] - ref) > 1e-5f)
          ok = 0;
      }
    DP_REQUIRE_MSG (ok, "2-source sum == s0 + 0.5*s1");
  }

  /* ── noise resolve: snr on a source → a DP_WFM_SYNTH_NOISE source at the
   * floor ──
   */
  {
    dp_wfm_source_t srcs[2] = {
      { .type = 0, .snr = 10.0, .snr_mode = 1, .level = 0.0 }, /* anchor, fs */
      { .type  = 0,
        .freq  = 2e5,
        .snr   = 100.0,
        .level = -20.0 }, /* interferer */
    };
    dp_wfm_segment_t seg
        = { .sources = srcs, .n_sources = 2, .fs = 1e6, .num_samples = 16 };
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (c, "resolve create");
    size_t                  nseg;
    const dp_wfm_segment_t *rs
        = dp_wfm_compose_segments (c, &nseg, NULL, NULL);
    DP_REQUIRE_MSG (rs[0].n_sources == 3, "noise source appended (2 → 3)");
    DP_REQUIRE_MSG (rs[0].sources[0].snr >= DP_WFM_SYNTH_SNR_CLEAN,
                    "anchor cleaned");
    DP_REQUIRE_MSG (rs[0].sources[2].type == DP_WFM_SYNTH_NOISE,
                    "appended is DP_WFM_SYNTH_NOISE");
    DP_REQUIRE_MSG (fabs (rs[0].sources[2].level - (-10.0)) < 1e-9,
                    "floor = level - snr_fs = -10 dBFS");
    dp_wfm_compose_destroy (c);
  }

  /* ── resolve is idempotent: a clean+explicit-noise spec is a fixed point ──
   */
  {
    dp_wfm_source_t resolved[3] = {
      { .type = 0, .snr = 100.0, .level = 0.0 },
      { .type = 0, .freq = 2e5, .snr = 100.0, .level = -20.0 },
      { .type = DP_WFM_SYNTH_NOISE, .level = -10.0 }, /* explicit floor */
    };
    dp_wfm_segment_t seg = {
      .sources = resolved, .n_sources = 3, .fs = 1e6, .num_samples = 16
    };
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (c, "idempotent create");
    size_t                  nseg;
    const dp_wfm_segment_t *rs
        = dp_wfm_compose_segments (c, &nseg, NULL, NULL);
    DP_REQUIRE_MSG (rs[0].n_sources == 3,
                    "idempotent: no second noise source");
    DP_REQUIRE_MSG (fabs (rs[0].sources[2].level - (-10.0)) < 1e-9,
                    "floor preserved");
    dp_wfm_compose_destroy (c);
  }

  /* ── reject: a non-anchor source over-specifying snr AND level ── */
  {
    dp_wfm_source_t bad[2] = {
      { .type = 0, .snr = 10.0, .level = 0.0 }, /* anchor */
      { .type = 0, .snr = 5.0, .level = -3.0 }, /* non-anchor: snr + level */
    };
    dp_wfm_segment_t seg
        = { .sources = bad, .n_sources = 2, .fs = 1e6, .num_samples = 16 };
    DP_REQUIRE_MSG (!dp_wfm_compose_create (&seg, 1, 0, 0),
                    "reject non-anchor snr + level");
    /* ...and it says so (doppler#2834): the composer used to refuse it
     * with no reason at all, which Python showed as "create_why failed". */
    const char *why = NULL;
    DP_REQUIRE_MSG (!dp_wfm_compose_create_why (&seg, 1, 0, 0, &why)
                        && why == dp_wfm_why_snr_and_level,
                    "the refusal carries dp_wfm_why_snr_and_level");
    DP_REQUIRE_MSG (dp_wfm_scene_error (&seg, 1, 0, 0)
                        == dp_wfm_why_snr_and_level,
                    "the scene rule every face asks says it too");
    DP_REQUIRE_MSG (dp_wfm_segment_snr_and_level (&seg) == 1,
                    "the offender is source 1, the non-anchor");
  }

  /* ── doppler#2834, the report's own scene (a tone here, a bpsk there: the
   * rule never looks at the type): an EXPLICIT noise source makes
   * every snr-bearing signal a non-anchor, so a signal with snr AND level is
   * refused -- and either one alone composes. */
  {
    dp_wfm_source_t srcs[2] = {
      { .type  = DP_WFM_SYNTH_TONE,
        .sps   = 8,
        .snr   = 20.0,
        .level = -6.0,
        .seed  = 1 },
      { .type = DP_WFM_SYNTH_NOISE, .level = -40.0 },
    };
    dp_wfm_segment_t seg
        = { .sources = srcs, .n_sources = 2, .fs = 2e6, .num_samples = 5000 };
    const char *why = NULL;
    DP_REQUIRE_MSG (dp_wfm_segment_snr_and_level (&seg) == 0,
                    "explicit noise: the signal (source 0) is the offender");
    DP_REQUIRE_MSG (!dp_wfm_compose_create_why (&seg, 1, 0, 0, &why)
                        && why == dp_wfm_why_snr_and_level,
                    "the reported scene is refused WITH the reason");
    /* The reason is the rule, in words a caller can act on. */
    DP_REQUIRE_MSG (strstr (why, "not both") && strstr (why, "noise floor"),
                    "the reason names the rule and the floor");

    /* Resolve and the predicate agree on this scene. */
    dp_wfm_source_t  copy[2] = { srcs[0], srcs[1] };
    dp_wfm_segment_t rseg    = seg;
    rseg.sources             = copy;
    DP_REQUIRE_MSG (dp_wfm_resolve_noise (&rseg, 1) != 0,
                    "dp_wfm_resolve_noise refuses what the predicate names");

    srcs[0].level = 0.0; /* snr alone */
    why           = NULL;
    dp_wfm_compose_state_t *c
        = dp_wfm_compose_create_why (&seg, 1, 0, 0, &why);
    DP_REQUIRE_MSG (c && !why, "snr alone composes");
    dp_wfm_compose_destroy (c);
    DP_REQUIRE_MSG (dp_wfm_segment_snr_and_level (&seg) == -1,
                    "...and names no offender");

    srcs[0].level = -6.0;
    srcs[0].snr   = (double)DP_WFM_SYNTH_SNR_CLEAN; /* level alone */
    c             = dp_wfm_compose_create_why (&seg, 1, 0, 0, &why);
    DP_REQUIRE_MSG (c && !why, "level alone composes");
    dp_wfm_compose_destroy (c);
  }

  /* ── what the rule must NOT refuse: a lone source with both (the bundled
   * path places nothing), and a segment with no floor at all. */
  {
    dp_wfm_source_t one
        = { .type = DP_WFM_SYNTH_TONE, .snr = 5.0, .level = -3.0 };
    dp_wfm_segment_t g1 = { .sources = &one, .n_sources = 1, .fs = 1e6 };
    DP_REQUIRE_MSG (dp_wfm_segment_snr_and_level (&g1) == -1,
                    "a lone source is never over-specified");
    dp_wfm_source_t clean[2] = {
      { .type  = DP_WFM_SYNTH_TONE,
        .snr   = (double)DP_WFM_SYNTH_SNR_CLEAN,
        .level = -3.0 },
      { .type  = DP_WFM_SYNTH_TONE,
        .snr   = (double)DP_WFM_SYNTH_SNR_CLEAN,
        .level = -9.0 },
    };
    dp_wfm_segment_t g2 = { .sources = clean, .n_sources = 2, .fs = 1e6 };
    DP_REQUIRE_MSG (dp_wfm_segment_snr_and_level (&g2) == -1,
                    "all clean, no explicit noise: no floor, nothing to say");
  }

  /* ── JSON "sum" round-trip: a multi-source segment serialises + reparses ──
   */
  {
    dp_wfm_source_t srcs[2] = {
      { .type      = 4, /* qpsk */
        .snr       = 12.0,
        .snr_mode  = 3,
        .seed      = 3,
        .sps       = 4,
        .pn_length = 7 },
      { .type = 0, .freq = 1.5e5, .snr = 100.0, .level = -10.0 }, /* tone */
    };
    dp_wfm_segment_t seg
        = { .sources = srcs, .n_sources = 2, .fs = 1e6, .num_samples = 4096 };
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (c, "sum-json create");
    size_t                  ns;
    int                     rp, ct;
    const dp_wfm_segment_t *rs = dp_wfm_compose_segments (c, &ns, &rp, &ct);
    char *json                 = dp_wfm_spec_to_json (rs, ns, rp, ct, 0, 0.0);
    DP_REQUIRE_MSG (json && strstr (json, "\"sum\""), "sum array emitted");
    /* reparse and compare sample-for-sample. */
    dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (json);
    DP_REQUIRE_MSG (jc, "sum from_json");
    float _Complex a[4096], b[4096];
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c, a, 4096) == 4096, "sum direct");
    DP_REQUIRE_MSG (dp_wfm_compose_execute (jc, b, 4096) == 4096,
                    "sum reparsed");
    int ok = 1;
    for (int i = 0; i < 4096; i++)
      if (a[i] != b[i])
        ok = 0;
    DP_REQUIRE_MSG (ok, "JSON sum round-trip sample-identical");
    free (json);
    dp_wfm_compose_destroy (c);
    dp_wfm_compose_destroy (jc);
  }

  /* ── headroom rides in the record: emitted when set, extracted back ── */
  {
    dp_wfm_source_t src
        = { .type = 0, .snr = 100.0, .sps = 8, .pn_length = 7 };
    dp_wfm_segment_t seg
        = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 16 };
    char *j6 = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 6.0);
    DP_REQUIRE_MSG (j6 && strstr (j6, "\"headroom\""),
                    "headroom emitted when set");
    DP_REQUIRE_MSG (fabs (dp_wfm_spec_headroom (j6) - 6.0) < 1e-9,
                    "headroom extracted");
    free (j6);
    char *j0 = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (j0 && !strstr (j0, "\"headroom\""),
                    "headroom omitted at 0 dB");
    DP_REQUIRE_MSG (dp_wfm_spec_headroom (j0) == 0.0, "absent headroom → 0");
    free (j0);
  }

  /* ── seed_advance rides in the record too (doppler#978) ──
   *
   * Its twin above is not decoration: the key was PARSED and never emitted,
   * so a recorded run replayed with the mode reset to NONE and every loop
   * after the first came out identical. The composer is the SSOT here --
   * `--from-file` sets the mode from the spec and the flag path sets it from
   * `--seed-advance`, so a serialiser reads it back with
   * dp_wfm_compose_seed_advance() rather than from whichever half supplied it.
   */
  {
    dp_wfm_source_t src
        = { .type = 0, .snr = 100.0, .sps = 8, .pn_length = 7 };
    dp_wfm_segment_t seg
        = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 16 };
    dp_wfm_compose_state_t *c
        = dp_wfm_compose_create (&seg, 1, /*repeat=*/1, 0);
    DP_REQUIRE_MSG (c, "seed_advance create");
    DP_REQUIRE_MSG (dp_wfm_compose_seed_advance (c)
                        == DP_WFM_SEED_ADVANCE_NONE,
                    "seed_advance defaults to NONE");
    dp_wfm_compose_set_seed_advance (c, DP_WFM_SEED_ADVANCE_NOISE);
    DP_REQUIRE_MSG (dp_wfm_compose_seed_advance (c)
                        == DP_WFM_SEED_ADVANCE_NOISE,
                    "the getter reads back what the setter wrote");
    /* Out of range is ignored by the setter — so the getter must still show
     * the last good value, not whatever was passed. */
    dp_wfm_compose_set_seed_advance (c, 99);
    DP_REQUIRE_MSG (dp_wfm_compose_seed_advance (c)
                        == DP_WFM_SEED_ADVANCE_NOISE,
                    "an out-of-range mode leaves the getter untouched");

    size_t                  ns;
    int                     rp, ct;
    const dp_wfm_segment_t *rs = dp_wfm_compose_segments (c, &ns, &rp, &ct);
    char *jn = dp_wfm_spec_to_json (rs, ns, rp, ct,
                                    dp_wfm_compose_seed_advance (c), 0.0);
    /* Presence only — the VALUE is checked by the round trip below, so this
     * assertion must not encode cJSON's whitespace. */
    DP_REQUIRE_MSG (jn && strstr (jn, "\"seed_advance\""),
                    "seed_advance emitted when set");
    /* The round trip that matters: parse it back and the mode survives. */
    dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (jn);
    DP_REQUIRE_MSG (jc, "seed_advance from_json");
    DP_REQUIRE_MSG (dp_wfm_compose_seed_advance (jc)
                        == DP_WFM_SEED_ADVANCE_NOISE,
                    "seed_advance survives emit → parse");
    free (jn);
    dp_wfm_compose_destroy (jc);
    dp_wfm_compose_destroy (c);

    /* Omitted at the default, exactly as headroom is at 0 dB: the inline
     * form's field order is frozen for byte-identity, so an always-present
     * key would churn every capture ever recorded to say "none". */
    char *j0
        = dp_wfm_spec_to_json (&seg, 1, 0, 0, DP_WFM_SEED_ADVANCE_NONE, 0.0);
    DP_REQUIRE_MSG (j0 && !strstr (j0, "\"seed_advance\""),
                    "seed_advance omitted at NONE");
    dp_wfm_compose_state_t *j0c = dp_wfm_compose_from_json (j0);
    DP_REQUIRE_MSG (
        j0c && dp_wfm_compose_seed_advance (j0c) == DP_WFM_SEED_ADVANCE_NONE,
        "absent seed_advance → NONE");
    free (j0);
    dp_wfm_compose_destroy (j0c);
  }

  /* ── seed_advance: none = byte-identical repeat; all = whole seed advances
   *    (PN code changes) with the first pass unchanged ── */
  {
    dp_wfm_source_t  pn = { .type      = 2, /* pn, no noise (snr 100) */
                            .snr       = 100.0,
                            .snr_mode  = 0,
                            .seed      = 1,
                            .sps       = 1,
                            .pn_length = 7 };
    dp_wfm_segment_t seg
        = { .sources = &pn, .n_sources = 1, .fs = 1e6, .num_samples = 127 };
    float _Complex none[254], all[254];

    dp_wfm_compose_state_t *cn = dp_wfm_compose_create (&seg, 1, 1, 0);
    dp_wfm_compose_set_seed_advance (cn, DP_WFM_SEED_ADVANCE_NONE);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (cn, none, 254) == 254,
                    "seedadv none exec");

    dp_wfm_compose_state_t *ca = dp_wfm_compose_create (&seg, 1, 1, 0);
    dp_wfm_compose_set_seed_advance (ca, DP_WFM_SEED_ADVANCE_ALL);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (ca, all, 254) == 254,
                    "seedadv all exec");

    int none_same = 1, all_diff = 0, first_same = 1;
    for (int i = 0; i < 127; i++)
      {
        if (none[i] != none[127 + i])
          none_same = 0; /* none: repeat byte-identical */
        if (all[i] != all[127 + i])
          all_diff = 1; /* all: code changes on repeat */
        if (none[i] != all[i])
          first_same = 0; /* first pass is the unmodified seed */
      }
    DP_REQUIRE_MSG (none_same, "seed_advance none → byte-identical repeat");
    DP_REQUIRE_MSG (all_diff,
                    "seed_advance all → signal/code changes on repeat");
    DP_REQUIRE_MSG (first_same, "seed_advance all → first pass unchanged");
    dp_wfm_compose_destroy (cn);
    dp_wfm_compose_destroy (ca);
  }

  /* ── seed_advance noise: a noisy source's repeat is a fresh realization ──
   */
  {
    dp_wfm_source_t  noisy = { .type     = 0, /* tone @ DC + AWGN */
                               .freq     = 0,
                               .snr      = 3.0,
                               .snr_mode = 1,
                               .seed     = 1,
                               .sps      = 1 };
    dp_wfm_segment_t seg
        = { .sources = &noisy, .n_sources = 1, .fs = 1e6, .num_samples = 128 };
    float _Complex z[256];
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 1, 0);
    dp_wfm_compose_set_seed_advance (c, DP_WFM_SEED_ADVANCE_NOISE);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c, z, 256) == 256,
                    "seedadv noise exec");
    int diff = 0;
    for (int i = 0; i < 128; i++)
      if (z[i] != z[128 + i])
        diff = 1;
    DP_REQUIRE_MSG (diff, "seed_advance noise → fresh noise on repeat");
    dp_wfm_compose_destroy (c);
  }

  /* ── ranged field: freq drawn uniformly per repeat, reproducibly ── */
  {
    /* A near-noiseless tone whose freq is a [lo, hi] draw. The noise stream is
     * deterministic per epoch, so any epoch-to-epoch sample difference is the
     * freq draw alone; a second composer must reproduce it bit-for-bit (the
     * draw hashes seed+epoch, it carries no RNG state). */
    dp_wfm_source_t  rsrc = { .type     = 0,
                              .freq     = 0.05,
                              .freq_hi  = 0.45,
                              .ranged   = DP_WFM_RANGE_FREQ,
                              .snr      = 100.0,
                              .snr_mode = 1,
                              .seed     = 7,
                              .sps      = 1 };
    dp_wfm_segment_t rseg
        = { .sources = &rsrc, .n_sources = 1, .fs = 1e6, .num_samples = 128 };
    float _Complex a[256], b[256];
    dp_wfm_compose_state_t *c1 = dp_wfm_compose_create (&rseg, 1, 1, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c1, a, 256) == 256,
                    "ranged freq exec");
    int diff = 0;
    for (int i = 0; i < 128; i++)
      if (a[i] != a[128 + i])
        diff = 1;
    DP_REQUIRE_MSG (diff, "ranged freq → fresh draw each repeat");
    dp_wfm_compose_state_t *c2 = dp_wfm_compose_create (&rseg, 1, 1, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c2, b, 256) == 256,
                    "ranged freq exec 2");
    for (int i = 0; i < 256; i++)
      DP_REQUIRE_MSG (a[i] == b[i],
                      "ranged draw reproducible across composers");
    dp_wfm_compose_destroy (c1);
    dp_wfm_compose_destroy (c2);
  }

  /* ── ranged fields round-trip through JSON as [lo, hi] arrays ── */
  {
    dp_wfm_source_t  s  = { .type     = 0,
                            .freq     = 100.0,
                            .freq_hi  = 200.0,
                            .ranged   = DP_WFM_RANGE_FREQ,
                            .snr      = 10.0,
                            .snr_mode = 1,
                            .seed     = 1,
                            .sps      = 1 };
    dp_wfm_segment_t g  = { .sources        = &s,
                            .n_sources      = 1,
                            .fs             = 1e6,
                            .num_samples    = 64,
                            .off_samples    = 10,
                            .off_samples_hi = 30,
                            .ranged         = DP_WFM_RANGE_OFF_SAMPLES };
    char            *js = dp_wfm_spec_to_json (&g, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (js, "ranged spec to json");
    DP_REQUIRE_MSG (strstr (js, "200") && strstr (js, "30"),
                    "ranges emitted as arrays");
    dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (js);
    DP_REQUIRE_MSG (c, "ranged spec parse");
    size_t                  nseg = 0;
    const dp_wfm_segment_t *gg
        = dp_wfm_compose_segments (c, &nseg, NULL, NULL);
    DP_REQUIRE_MSG (nseg == 1, "ranged round-trip seg count");
    DP_REQUIRE_MSG (gg[0].ranged & DP_WFM_RANGE_OFF_SAMPLES,
                    "off range bit survives");
    DP_REQUIRE_MSG (gg[0].off_samples == 10 && gg[0].off_samples_hi == 30,
                    "off range bounds survive");
    DP_REQUIRE_MSG (gg[0].sources[0].ranged & DP_WFM_RANGE_FREQ,
                    "freq range bit survives");
    DP_REQUIRE_MSG (gg[0].sources[0].freq == 100.0
                        && gg[0].sources[0].freq_hi == 200.0,
                    "freq range bounds survive");
    free (js);
    dp_wfm_compose_destroy (c);
  }

  /* ── ranged snr/level/f_end + ranged num/off all drawn on execute ── */
  {
    /* A chirp with every per-source ranged field set, in a segment whose on-
     * and off-times are themselves ranged. Executing forces start_segment to
     * draw each one — the freq path is covered above; this exercises the snr,
     * level, f_end and sample-count draws. Two repeats so the draws refire. */
    dp_wfm_source_t rsrc = { .type     = DP_WFM_SYNTH_CHIRP,
                             .freq     = 0.01,
                             .freq_hi  = 0.02,
                             .f_end    = 0.03,
                             .f_end_hi = 0.04,
                             .snr      = 20.0,
                             .snr_hi   = 40.0,
                             .level    = -6.0,
                             .level_hi = -1.0,
                             .ranged = DP_WFM_RANGE_FREQ | DP_WFM_RANGE_FEND
                                       | DP_WFM_RANGE_SNR | DP_WFM_RANGE_LEVEL,
                             .snr_mode = 1,
                             .seed     = 3,
                             .sps      = 1 };
    dp_wfm_segment_t rseg
        = { .sources        = &rsrc,
            .n_sources      = 1,
            .fs             = 1e6,
            .num_samples    = 32,
            .num_samples_hi = 64,
            .off_samples    = 8,
            .off_samples_hi = 16,
            .ranged = DP_WFM_RANGE_NUM_SAMPLES | DP_WFM_RANGE_OFF_SAMPLES };
    float _Complex buf[512];
    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&rseg, 1, 1, 0);
    DP_REQUIRE_MSG (dp_wfm_compose_execute (c, buf, 512) == 512,
                    "ranged snr/level/f_end/num/off exec");
    dp_wfm_compose_destroy (c);
  }

  /* ── empty on-time with a trailing gap: the off-only segment branch ── */
  {
    /* An on-time of 0 → no synth started → straight to the PHASE_OFF gap.
       A plain 0 now DERIVES the on-time (doppler#1729), so the empty one is
       a ranged draw of (0, 0): a count given, and given as nothing. */
    dp_wfm_source_t  src = { .type = 0, .snr = 100.0, .seed = 1, .sps = 1 };
    dp_wfm_segment_t g   = { .sources     = &src,
                             .n_sources   = 1,
                             .fs          = 1e6,
                             .off_samples = 8,
                             .ranged      = DP_WFM_RANGE_NUM_SAMPLES };
    float _Complex buf[8];
    dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&g, 1, 0, 0);
    size_t                  got = dp_wfm_compose_execute (c, buf, 8);
    DP_REQUIRE_MSG (got == 8, "off-only segment emits the gap");
    for (size_t i = 0; i < got; i++)
      DP_REQUIRE_MSG (buf[i] == 0.0f, "off-only gap is zeros");
    dp_wfm_compose_destroy (c);
  }

  /* ── chirp f_end range emits + round-trips through JSON ── */
  {
    dp_wfm_source_t  s = { .type     = DP_WFM_SYNTH_CHIRP,
                           .freq     = 1e5,
                           .f_end    = 2e5,
                           .f_end_hi = 3e5,
                           .ranged   = DP_WFM_RANGE_FEND,
                           .snr      = 100.0,
                           .seed     = 1,
                           .sps      = 1 };
    dp_wfm_segment_t g
        = { .sources = &s, .n_sources = 1, .fs = 1e6, .num_samples = 32 };
    char *js = dp_wfm_spec_to_json (&g, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (js && strstr (js, "f_end"), "chirp f_end present");
    DP_REQUIRE_MSG (strstr (js, "300000") != NULL, "f_end hi bound emitted");
    dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (js);
    DP_REQUIRE_MSG (c, "chirp f_end json parse");
    size_t                  nseg = 0;
    const dp_wfm_segment_t *gg
        = dp_wfm_compose_segments (c, &nseg, NULL, NULL);
    DP_REQUIRE_MSG (gg[0].sources[0].ranged & DP_WFM_RANGE_FEND,
                    "f_end range bit survives");
    DP_REQUIRE_MSG (gg[0].sources[0].f_end == 2e5
                        && gg[0].sources[0].f_end_hi == 3e5,
                    "f_end range bounds survive");
    free (js);
    dp_wfm_compose_destroy (c);
  }

  /* ── dsss: a two-code burst source, byte-identical to the pre-spread
   * bits path it replaces, with intrinsic on-time and a JSON round-trip ── */
  {
    /* small geometry: 8-chip acq ×3, 4-chip data code, 5 payload bits,
     * 2-bit sync, crc16 — sps 2, data-symbol Es/N0 6 dB. */
    uint8_t acq[8]   = { 1, 0, 1, 1, 0, 0, 1, 0 };
    uint8_t dcode[4] = { 0, 1, 1, 0 };
    uint8_t sync[2]  = { 1, 0 };
    uint8_t pay[5]   = { 1, 0, 0, 1, 1 };

    dp_wfm_source_t dsss = { .type      = DP_WFM_SYNTH_DSSS,
                             .snr       = 6.0,
                             .snr_mode  = 3, /* esno: outer data symbol */
                             .seed      = 7,
                             .sps       = 2,
                             .pn_length = 7,
                             .acq_code  = { .bits = acq, .len = 8 },
                             .acq_reps  = 3,
                             .data_code = { .bits = dcode, .len = 4 },
                             .data.bits = pay, /* payload */
                             .data.len  = 5 };
    /* The frame: 2-bit sync | data:5 | CRC-16, a description (a source
       carries neither a sync word nor a CRC of its own). */
    const dp_wfm_seq_t ssync
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = 2 };
    dp_wfm_frame_desc_t sfd;
    DP_REQUIRE (dp_wfm_source_common_frame (&dsss, &ssync, 1, &sfd) == 0);
    dsss.frame = &sfd;
    /* A count beside it is refused, not dropped (doppler#1729): its data
       sets the on-time. 0 derives it. */
    dp_wfm_segment_t g = { .sources     = &dsss,
                           .n_sources   = 1,
                           .fs          = 1e6,
                           .num_samples = 17,
                           .off_samples = 10 };
    DP_REQUIRE_MSG (dp_wfm_scene_error (&g, 1, 0, 0)
                        == dp_wfm_why_count_derived,
                    "a count beside the burst's data is refused");
    g.num_samples = 0;

    /* The burst the source should produce, through the description pair:
       the common frame over the same sync/payload/CRC, spread. */
    const dp_wfm_seq_t hsyn
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = 2 };
    const dp_wfm_seq_t hpay
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = pay, .len = 5 };
    dp_wfm_frame_desc_t hd;
    DP_REQUIRE (dp_wfm_frame_fixed (&hd, NULL, 0, &hsyn, &hpay, 1) == 0);
    size_t nchips = dp_wfm_dsss_desc_nchips (&hd, 8, 3, 4);
    DP_REQUIRE_MSG (nchips == 8 * 3 + (2 + 5 + 16) * 4, "burst chip count");
    size_t on = nchips * 2;

    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&g, 1, 0, 0);
    DP_REQUIRE_MSG (c, "dsss create");
    size_t                  nseg = 0;
    const dp_wfm_segment_t *gg
        = dp_wfm_compose_segments (c, &nseg, NULL, NULL);
    DP_REQUIRE_MSG (gg[0].num_samples == on, "dsss on-time is intrinsic");
    static float _Complex dall[1024];
    size_t dt = 0;
    while ((n = dp_wfm_compose_execute (c, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          dall[dt + i] = buf[i];
        dt += n;
      }
    DP_REQUIRE_MSG (dt == on + 10, "dsss burst + gap length");
    /* (c stays alive: gg borrows its segments for the JSON emit below.) */

    /* equivalent hand-spread bits segment at the hand-converted fs SNR (the
     * exact conversion the demo used: esno − 10log10(sf·sps), mode fs). */
    static uint8_t chips[512];
    DP_REQUIRE_MSG (dp_wfm_dsss_desc_chips (&hd, NULL, acq, 8, 3, dcode, 4,
                                            chips, sizeof chips)
                        == nchips,
                    "hand chips");
    dp_wfm_source_t bits = { .type       = DP_WFM_SYNTH_BITS,
                             .snr        = 6.0 - 10.0 * log10 (4.0 * 2.0),
                             .snr_mode   = 1, /* fs */
                             .seed       = 7,
                             .sps        = 2,
                             .pn_length  = 7,
                             .data.bits  = chips,
                             .data.len   = nchips,
                             .modulation = 1 };
    /* Its data sets the on-time (on), so no count is given. */
    dp_wfm_segment_t gb
        = { .sources = &bits, .n_sources = 1, .fs = 1e6, .off_samples = 10 };
    dp_wfm_compose_state_t *cb = dp_wfm_compose_create (&gb, 1, 0, 0);
    DP_REQUIRE_MSG (cb, "bits create");
    static float _Complex ball[1024];
    size_t bt = 0;
    while ((n = dp_wfm_compose_execute (cb, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          ball[bt + i] = buf[i];
        bt += n;
      }
    dp_wfm_compose_destroy (cb);
    DP_REQUIRE_MSG (bt == dt, "dsss vs bits length");
    DP_REQUIRE_MSG (
        memcmp (dall, ball, dt * sizeof (float _Complex)) == 0,
        "dsss segment byte-identical to pre-spread bits at converted snr");

    /* JSON round-trip: geometry keys emitted, parse back, same bytes, and
     * the recorded num_samples is the resolved intrinsic on-time. */
    char *js = dp_wfm_spec_to_json (gg, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (c); /* json built; the borrow ends here */
    DP_REQUIRE_MSG (js && strstr (js, "\"dsss\""), "dsss type name");
    DP_REQUIRE_MSG (strstr (js, "acq_code") && strstr (js, "data_code")
                        && strstr (js, "\"data\"") && strstr (js, "\"frame\"")
                        && !strstr (js, "\"crc\":")
                        && !strstr (js, "\"sync\":"),
                    "dsss geometry keys, the frame as a description and no "
                    "sync or crc key");
    dp_wfm_compose_state_t *jc2 = dp_wfm_compose_from_json (js);
    DP_REQUIRE_MSG (jc2, "dsss from_json");
    static float _Complex j2[1024];
    size_t jt = 0;
    while ((n = dp_wfm_compose_execute (jc2, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          j2[jt + i] = buf[i];
        jt += n;
      }
    DP_REQUIRE_MSG (
        jt == dt && memcmp (dall, j2, dt * sizeof (float _Complex)) == 0,
        "dsss json round-trip byte-identical");
    dp_wfm_compose_destroy (jc2);

    /* "payload", and "pattern" before it, are retired: a payload is a data
     * source, "data" (doppler#1718). Each is refused by name, pointing at
     * its replacement -- never read as an alias (docs/design/frames.md).
     */
    static const char *const old[2] = { "payload", "pattern" };
    for (size_t k = 0; k < 2; k++)
      {
        char scene[96];
        (void)snprintf (scene, sizeof scene,
                        "{\"segments\":[{\"type\":\"bits\",\"%s\":"
                        "\"0101\"}]}",
                        old[k]);
        const char             *why = NULL;
        dp_wfm_compose_state_t *jp
            = dp_wfm_compose_from_json_why (scene, &why);
        DP_CHECK_MSG (jp == NULL, "a retired payload key is refused");
        DP_CHECK_MSG (why && strstr (why, old[k]) && strstr (why, "\"data\""),
                      "naming the key it refused, and \"data\"");
        dp_wfm_compose_destroy (jp);
      }
    free (js);

    /* "sync" and "crc" are retired too (doppler#1617): the sync word is a
     * field and the CRC a stage of the "frame" description. A scene carrying
     * either -- whatever its value, "none" included -- is refused naming
     * "frame", which is also what an old --record is told on replay. */
    static const struct
    {
      const char *key, *value;
    } gone[] = { { "sync", "\"0101\"" },
                 { "crc", "\"crc16\"" },
                 { "crc", "\"none\"" } };
    for (size_t k = 0; k < sizeof gone / sizeof *gone; k++)
      {
        char scene[128];
        (void)snprintf (scene, sizeof scene,
                        "{\"segments\":[{\"type\":\"bits\",\"%s\":%s}]}",
                        gone[k].key, gone[k].value);
        const char             *why = NULL;
        dp_wfm_compose_state_t *jp
            = dp_wfm_compose_from_json_why (scene, &why);
        DP_CHECK_MSG (jp == NULL, "a retired sync/crc key is refused");
        DP_CHECK_MSG (why && strstr (why, gone[k].key)
                          && strstr (why, "\"frame\""),
                      "naming the key it refused, and \"frame\"");
        dp_wfm_compose_destroy (jp);
      }

    /* ebno on a dsss burst is esno (BPSK payload, 1 bit/symbol): same
     * bytes as the esno render above. */
    dp_wfm_source_t  eb        = dsss;
    dp_wfm_segment_t ge        = g;
    ge.sources                 = &eb;
    eb.snr_mode                = 2; /* ebno */
    dp_wfm_compose_state_t *ce = dp_wfm_compose_create (&ge, 1, 0, 0);
    DP_REQUIRE_MSG (ce, "ebno dsss create");
    static float _Complex eall[1024];
    size_t et = 0;
    while ((n = dp_wfm_compose_execute (ce, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          eall[et + i] = buf[i];
        et += n;
      }
    dp_wfm_compose_destroy (ce);
    DP_REQUIRE_MSG (
        et == dt && memcmp (dall, eall, dt * sizeof (float _Complex)) == 0,
        "dsss ebno == esno (BPSK payload)");

    /* an absent optional code is simply not emitted (no empty "" keys) */
    dp_wfm_source_t  nos       = dsss;
    dp_wfm_segment_t gnos      = g;
    gnos.sources               = &nos;
    nos.frame                  = NULL; /* no frame, so no sync word */
    dp_wfm_compose_state_t *cn = dp_wfm_compose_create (&gnos, 1, 0, 0);
    DP_REQUIRE_MSG (cn, "no-sync dsss create");
    size_t                  nn = 0;
    const dp_wfm_segment_t *ggn
        = dp_wfm_compose_segments (cn, &nn, NULL, NULL);
    char *jn = dp_wfm_spec_to_json (ggn, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (cn);
    DP_REQUIRE_MSG (jn && !strstr (jn, "\"sync\""),
                    "absent sync key not emitted");
    free (jn);

    /* ── a coding stage reaches a DSSS burst ──────────────────────────
     *
     * A coding stage once reached a DSSS burst in name only: the retired
     * `--conv` flag on a dsss source produced a byte-identical waveform to
     * no `--conv` at all, because the burst was assembled by a private
     * four-field builder that had never heard of a stage (doppler#1017).
     * The burst is now the same
     * description every other source's frame is, so a rate-1/2 inner code
     * doubles the frame -- and leaves the preamble alone, because the
     * preamble is not IN the description.
     *
     * The coded burst CARRIES its description: the common frame over the
     * same sync, payload and CRC, plus an inner code over all of it. The
     * source's own sync goes into the description, since a carried frame
     * is the whole frame; the unspread preamble stays on the source.
     */
    {
      dp_wfm_frame_desc_t cvd;
      DP_REQUIRE (dp_wfm_frame_fixed (&cvd, NULL, 0, &ssync, &dsss.data, 1)
                  == 0);
      const int cst
          = dp_wfm_frame_add_stage (&cvd, DP_WFM_STAGE_CONV, "sync", "crc");
      DP_REQUIRE (cst >= 0);
      cvd.stage[cst].emit_num = 2u; /* rate 1/2 */
      cvd.stage[cst].emit_den = 1u;
      dp_wfm_source_t cv      = dsss;
      /* The payload is a field of the description too (doppler#1683). */
      memset (&cv.data, 0, sizeof cv.data);
      cv.frame = &cvd;
      /* A crc on the source is the retired spelling of the description's CRC
         stage, refused by name on the object face as the CLI and a scene do
         (doppler#1700, #1617). The frame alone is not. */
      dp_wfm_source_t      cvcrc       = cv;
      static const uint8_t one_byte[1] = { 1 };
      cvcrc.retired_crc = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                          .bits = one_byte,
                                          .len  = 1 };
      DP_CHECK_MSG (dp_wfm_source_error (&cvcrc) == dp_wfm_why_retired_crc,
                    "a crc beside a carried frame is refused");
      DP_CHECK_MSG (dp_wfm_source_error (&cv) == NULL,
                    "...and the frame alone is not");
      dp_wfm_segment_t gcv
          = { .sources = &cv, .n_sources = 1, .fs = 1e6, .off_samples = 0 };
      dp_wfm_segment_t gpl
          = { .sources = &dsss, .n_sources = 1, .fs = 1e6, .off_samples = 0 };

      const size_t pre   = 8u * 3u; /* acq_code x acq_reps */
      const size_t frame = (2u + 5u + DP_WFM_FRAME_CRC_BITS) * 4u;
      DP_REQUIRE_MSG (dp_wfm_source_dsss_nchips (&dsss) == pre + frame,
                      "plain burst: preamble + spread frame");
      DP_REQUIRE_MSG (dp_wfm_source_dsss_nchips (&cv) == pre + 2u * frame,
                      "a rate-1/2 inner code doubles the SPREAD part only");

      dp_wfm_compose_state_t *cp = dp_wfm_compose_create (&gpl, 1, 0, 0);
      dp_wfm_compose_state_t *cc = dp_wfm_compose_create (&gcv, 1, 0, 0);
      DP_REQUIRE_MSG (cp && cc, "both bursts compose");
      static float _Complex pbuf[4096], cbuf[4096];
      size_t pn2 = dp_wfm_compose_execute (cp, pbuf, 4096);
      size_t cn2 = dp_wfm_compose_execute (cc, cbuf, 4096);
      dp_wfm_compose_destroy (cp);
      dp_wfm_compose_destroy (cc);
      DP_REQUIRE_MSG (pn2 == (pre + frame) * 2u
                          && cn2 == (pre + 2u * frame) * 2u,
                      "the segment's on-time follows its own description");
      /* The preamble is the coherent pull-in target: a code over "the whole
         frame" must not touch it, or every receiver's acquisition breaks. */
      DP_REQUIRE_MSG (
          memcmp (pbuf, cbuf, pre * 2u * sizeof (float _Complex)) == 0,
          "the unspread preamble is identical with and without the "
          "inner code");
      /* ...and the spread part is NOT identical, or the stage did nothing. */
      DP_REQUIRE_MSG (memcmp (pbuf + pre * 2u, cbuf + pre * 2u,
                              frame * 2u * sizeof (float _Complex))
                          != 0,
                      "the inner code changed the frame it covers");

      /* A record that omits a stage is a capture nobody can rebuild. The
         SUM path writes its sources through a different function than the
         lone-source path (which keeps its own field order for byte
         identity), so both are checked -- the Python face covers the lone
         one, this covers the sum. */
      dp_wfm_source_t mix2[2]
          = { { .type = DP_WFM_SYNTH_TONE, .freq = 0.1 }, cv };
      dp_wfm_segment_t        gmix = { .sources     = mix2,
                                       .n_sources   = 2,
                                       .fs          = 1e6,
                                       .num_samples = 64,
                                       .off_samples = 0 };
      dp_wfm_compose_state_t *cm   = dp_wfm_compose_create (&gmix, 1, 0, 0);
      DP_REQUIRE_MSG (cm, "a sum carrying a coded dsss source composes");
      size_t                  nm = 0;
      const dp_wfm_segment_t *gm
          = dp_wfm_compose_segments (cm, &nm, NULL, NULL);
      char *jm2 = dp_wfm_spec_to_json (gm, 1, 0, 0, 0, 0.0);
      dp_wfm_compose_destroy (cm);
      DP_REQUIRE_MSG (jm2, "sum spec serialises");
      DP_REQUIRE_MSG (strstr (jm2, "\"frame\"") != NULL
                          && strstr (jm2, "\"conv\"") != NULL,
                      "a summed source's record must carry its description, "
                      "inner code and all");
      free (jm2);
    }

    /* Invalid geometry (frame bits but no spreading code) is REFUSED at
     * create, on every face, and that is a deliberate change of answer. It
     * used to build and degrade the segment to a silent gap -- the same
     * "accepted and dropped" shape this file's own create-time check exists
     * to stop, and on the CLI it read as a zero-length capture with exit 0.
     * A DSSS burst spreads its frame, so a frame with nothing to spread it
     * by is a geometry no caller can have meant (doppler#1017). */
    dp_wfm_source_t bad = dsss;
    bad.data_code.bits  = NULL;
    bad.data_code.len   = 0;
    dp_wfm_segment_t gbad
        = { .sources = &bad, .n_sources = 1, .fs = 1e6, .off_samples = 4 };
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&bad) != NULL,
                    "a spread frame with no data code is named as an error");
    DP_REQUIRE_MSG (dp_wfm_compose_create (&gbad, 1, 0, 0) == NULL,
                    "bad dsss is refused at create, not silently gapped");

    /* The same rule for EVERY source the synth cannot build, not only a bad
     * frame (doppler#1590). A PN register with no m-sequence polynomial
     * (length 1, or past 64) made dp_wfm_synth_create return NULL, which the
     * streaming path turned into a silent gap: `wfmgen --pn-length 65` wrote
     * zero bytes and exited 0. Asked of the builder itself, so no second
     * copy of the synth's rules exists here. */
    for (int len = 0; len < 2; len++)
      {
        dp_wfm_source_t pn
            = { .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = len ? 65 : 1 };
        dp_wfm_segment_t gpn
            = { .sources = &pn, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
        DP_REQUIRE_MSG (dp_wfm_compose_create (&gpn, 1, 0, 0) == NULL,
                        "a PN length with no m-sequence is refused at create");
      }

    /* A POLY wider than its register is masked by the generator, silently:
     * 0x40 on a 5-bit register has no tap inside it, so it emits the seed
     * and then zeros -- a constant waveform that still looks like a PN
     * source, which `wfmgen --pn-poly 0x40 --pn-length 5` wrote at exit 0
     * (doppler#1636; the Field twin was #1624). Refused at create, and the
     * rule every face asks names it. */
    {
      dp_wfm_source_t pn = {
        .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5, .pn_poly = 0x40
      };
      dp_wfm_segment_t gpn
          = { .sources = &pn, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
      DP_REQUIRE_MSG (dp_wfm_compose_create (&gpn, 1, 0, 0) == NULL,
                      "a pn_poly wider than pn_length is refused at create");
      const char *why = dp_wfm_source_error (&pn);
      DP_CHECK_MSG (why && strstr (why, "pn_poly")
                        && strstr (why, "pn_length"),
                    "...and the source rule names pn_poly and pn_length");
      pn.pn_poly = 0x12; /* x^5 + x^2 + 1: inside the register */
      DP_CHECK_MSG (dp_wfm_source_error (&pn) == NULL,
                    "a pn_poly inside its register is not refused");
      dp_wfm_compose_state_t *ok = dp_wfm_compose_create (&gpn, 1, 0, 0);
      DP_CHECK_MSG (ok != NULL, "...and composes");
      dp_wfm_compose_destroy (ok);

      /* The seed's twin (doppler#1640) is NOT refused: a source's seed
       * also seeds its noise, so `1000 + k` over a scene is ordinary, and
       * 1 in 2^pn_length of those used to empty the register -- a CONSTANT
       * emitter in a gallery scene, silently. A seed whose low pn_length
       * bits are zero starts the register at 1, as seed 0 does; the source
       * rule has nothing to say about it. */
      pn.pn_poly   = 0;
      pn.pn_length = 7;
      pn.seed      = 128;
      DP_CHECK_MSG (dp_wfm_source_error (&pn) == NULL,
                    "a seed that masks to zero is not a source error");
    }

    /* doppler#1696: a dsss source missing a code. The composer refused
     * these with a bare NULL -- "dp_wfm_compose_create failed", naming no
     * field -- and each now has its own reason, reported by
     * dp_wfm_compose_create_why() and every face that asks
     * dp_wfm_scene_error(). Compared by IDENTITY with the exported arrays,
     * so a test cannot pass on another sentence that shares a word, and
     * each new sentence is pinned word for word. A preamble alone is the
     * documented valid edge, and must still compose. */
    {
      DP_CHECK_MSG (strcmp (dp_wfm_why_dsss_empty,
                            "a dsss burst has nothing to send: give "
                            "acq_code, the preamble a receiver acquires on, "
                            "or a payload spread by data_code, or both")
                        == 0,
                    "the empty-burst sentence");
      DP_CHECK_MSG (strcmp (dp_wfm_why_dsss_frame_no_data_code,
                            "a dsss burst spreads its frame (sync, payload, "
                            "crc) with data_code, and none is given: give "
                            "data_code, a spreading code such as pn:31:5 -- "
                            "or no sync and no payload, for a preamble-only "
                            "burst")
                        == 0,
                    "the frame-no-data_code sentence");
      DP_CHECK_MSG (strcmp (dp_wfm_why_dsss_cont_no_data_code,
                            "a continuous dsss stream (symbol_rate > 0) is "
                            "its spreading code, and no data_code is given: "
                            "give data_code, a code such as pn:31:5")
                        == 0,
                    "the continuous-no-data_code sentence");
      static const uint8_t acq[7] = { 1, 1, 1, 0, 0, 1, 0 };
      static const uint8_t dat[3] = { 1, 0, 1 };
      static const uint8_t pay[4] = { 1, 0, 1, 1 };
      const dp_wfm_seq_t   A
          = { .kind = DP_WFM_SEQ_LITERAL, .bits = acq, .len = sizeof acq };
      const dp_wfm_seq_t D
          = { .kind = DP_WFM_SEQ_LITERAL, .bits = dat, .len = sizeof dat };
      const dp_wfm_seq_t P
          = { .kind = DP_WFM_SEQ_LITERAL, .bits = pay, .len = sizeof pay };
      const dp_wfm_seq_t Z = { 0 };
      struct
      {
        const char  *name;
        dp_wfm_seq_t acq, data, payload;
        double       symbol_rate;
        const char  *want; /* NULL: composes */
      } cases[] = {
        { "no codes, no frame", Z, Z, Z, 0.0, dp_wfm_why_dsss_empty },
        { "data_code, no frame", Z, D, Z, 0.0, dp_wfm_why_dsss_empty },
        { "a preamble and a payload, no data_code", A, Z, P, 0.0,
          dp_wfm_why_dsss_frame_no_data_code },
        { "a payload alone, no data_code", Z, Z, P, 0.0,
          dp_wfm_why_dsss_frame_no_data_code },
        { "continuous, no data_code", Z, Z, Z, 1e3,
          dp_wfm_why_dsss_cont_no_data_code },
        { "a preamble alone", A, Z, Z, 0.0, NULL },
        { "a payload, no preamble", Z, D, P, 0.0, NULL },
        { "the whole burst", A, D, P, 0.0, NULL },
      };
      for (size_t c = 0; c < sizeof cases / sizeof *cases; c++)
        {
          dp_wfm_source_t src = { .type        = DP_WFM_SYNTH_DSSS,
                                  .sps         = 2,
                                  .acq_reps    = 2,
                                  .acq_code    = cases[c].acq,
                                  .data_code   = cases[c].data,
                                  .data        = cases[c].payload,
                                  .symbol_rate = cases[c].symbol_rate };
          /* A burst sets its own on-time, so only continuous takes a
             count (doppler#1729). */
          dp_wfm_segment_t g
              = { .sources     = &src,
                  .n_sources   = 1,
                  .fs          = 1e6,
                  .num_samples = cases[c].symbol_rate > 0.0 ? 64 : 0 };
          const char             *why = "untouched";
          dp_wfm_compose_state_t *st
              = dp_wfm_compose_create_why (&g, 1, 0, 0, &why);
          if (cases[c].want)
            {
              DP_CHECK_MSG (st == NULL, cases[c].name);
              DP_CHECK_MSG (why == cases[c].want, cases[c].name);
              DP_CHECK_MSG (dp_wfm_source_error (&src) == cases[c].want,
                            cases[c].name);
              DP_CHECK_MSG (dp_wfm_source_to_synth_error (&src, 1e6)
                                == cases[c].want,
                            cases[c].name);
            }
          else
            {
              DP_CHECK_MSG (st != NULL, cases[c].name);
              DP_CHECK_MSG (strcmp (why, "untouched") == 0, cases[c].name);
            }
          dp_wfm_compose_destroy (st);
        }
    }

    /* doppler#1706: a continuous dsss stream needs at least one chip per
     * data symbol, fs / sps >= symbol_rate. At the default fs = 1.0 a
     * symbol_rate in Hz was refused by the synth with a bare NULL. The rule
     * needs the segment's fs, so it is dp_wfm_scene_error()'s, not the
     * source's; the edge (exactly one chip per symbol) is allowed, and the
     * same source at a real fs composes. */
    {
      DP_CHECK_MSG (strcmp (dp_wfm_why_dsss_cont_rate,
                            "a continuous dsss stream sends at least one "
                            "chip per data symbol, and its chip rate fs / "
                            "sps is below symbol_rate: give fs in Hz (a "
                            "segment's default 1.0 is a normalised rate), "
                            "lower sps, or lower symbol_rate")
                        == 0,
                    "the chip-rate sentence");
      static const uint8_t code[3] = { 1, 0, 1 };
      dp_wfm_source_t      cs = { .type        = DP_WFM_SYNTH_DSSS,
                                  .sps         = 2,
                                  .symbol_rate = 1000.0,
                                  .pn_length   = 15, /* PRBS data */
                                  .data_code   = { .kind = DP_WFM_SEQ_LITERAL,
                                                   .bits = code,
                                                   .len  = sizeof code } };
      dp_wfm_segment_t     gc
          = { .sources = &cs, .n_sources = 1, .fs = 1.0, .num_samples = 64 };
      DP_CHECK_MSG (dp_wfm_source_error (&cs) == NULL,
                    "the rate rule is not a source-only rule");
      DP_CHECK_MSG (dp_wfm_scene_error (&gc, 1, 0, 0)
                        == dp_wfm_why_dsss_cont_rate,
                    "fs 1.0, sps 2, symbol_rate 1000: the rate reason");
      const char *why = NULL;
      DP_CHECK_MSG (dp_wfm_compose_create_why (&gc, 1, 0, 0, &why) == NULL
                        && why == dp_wfm_why_dsss_cont_rate,
                    "...and the composer refuses it, saying so");
      DP_CHECK_MSG (dp_wfm_source_to_synth_error (&cs, 1.0)
                        == dp_wfm_why_dsss_cont_rate,
                    "...and so does the standalone bridge");
      DP_CHECK_MSG (dp_wfm_source_to_synth (&cs, 1.0) == NULL,
                    "...which refuses to build it");
      gc.fs = 1999.0;
      DP_CHECK_MSG (dp_wfm_scene_error (&gc, 1, 0, 0)
                        == dp_wfm_why_dsss_cont_rate,
                    "just under one chip per symbol is refused");
      gc.fs = 2000.0;
      DP_CHECK_MSG (dp_wfm_scene_error (&gc, 1, 0, 0) == NULL,
                    "exactly one chip per symbol is allowed");
      gc.fs                     = 1e6;
      dp_wfm_compose_state_t *c = dp_wfm_compose_create (&gc, 1, 0, 0);
      DP_CHECK_MSG (c != NULL, "the same source at fs 1e6 composes");
      dp_wfm_compose_destroy (c);
    }

    /* create_why carries ANY scene refusal through unchanged, not only the
     * dsss ones: it is the scene validator's sentence, whichever rule. */
    {
      dp_wfm_source_t pn = {
        .type = DP_WFM_SYNTH_PN, .sps = 1, .pn_length = 5, .pn_poly = 0x40
      };
      dp_wfm_segment_t gpn
          = { .sources = &pn, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
      const char *why = NULL;
      DP_CHECK_MSG (dp_wfm_compose_create_why (&gpn, 1, 0, 0, &why) == NULL
                        && why == dp_wfm_why_pn_poly,
                    "create_why passes the pn_poly reason through");
      DP_CHECK_MSG (dp_wfm_compose_create_why (NULL, 0, 0, 0, &why) == NULL
                        && why == dp_wfm_why_pn_poly,
                    "bad arguments leave why as it was");
    }

    /* Same answer inside a multi-source sum: one source that cannot be built
     * refuses the whole composition rather than summing the others and
     * quietly leaving this one out. */
    dp_wfm_source_t mix[2]
        = { { .type = DP_WFM_SYNTH_TONE, .freq = 0.1 }, bad };
    dp_wfm_segment_t gsum = { .sources     = mix,
                              .n_sources   = 2,
                              .fs          = 1e6,
                              .num_samples = 16,
                              .off_samples = 4 };
    DP_REQUIRE_MSG (dp_wfm_compose_create (&gsum, 1, 0, 0) == NULL,
                    "a sum carrying a bad dsss source is refused too");
  }

  /* ── repeats: bounded per-segment instancing — N instances back-to-back,
   * instance 0 byte-compatible, fresh AWGN + fresh ranged draws per
   * instance, fixed signal, JSON round-trip ── */
  {
    dp_wfm_source_t bpsk = { .type      = DP_WFM_SYNTH_BPSK,
                             .snr       = 3.0,
                             .snr_mode  = 3,
                             .seed      = 11,
                             .sps       = 2,
                             .pn_length = 7 };

    /* fixed durations: total = repeats * (on + off), and the clean signal
     * repeats byte-identically while a noisy one gets fresh AWGN. */
    dp_wfm_segment_t g3 = { .sources     = &bpsk,
                            .n_sources   = 1,
                            .fs          = 1e6,
                            .num_samples = 100,
                            .off_samples = 20,
                            .repeats     = 3 };

    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&g3, 1, 0, 0);
    DP_REQUIRE_MSG (c, "repeats create");
    static float _Complex rall[512];
    size_t rt = 0;
    while ((n = dp_wfm_compose_execute (c, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          rall[rt + i] = buf[i];
        rt += n;
      }
    dp_wfm_compose_destroy (c);
    DP_REQUIRE_MSG (rt == 3 * (100 + 20), "repeats=3 total = 3*(on+off)");

    /* instance 0 == a repeats-less segment (byte-compat). */
    dp_wfm_segment_t g1        = g3;
    g1.repeats                 = 0; /* 0 and 1 both mean one instance */
    dp_wfm_compose_state_t *c1 = dp_wfm_compose_create (&g1, 1, 0, 0);
    DP_REQUIRE_MSG (c1, "repeats-less create");
    static float _Complex r1[256];
    size_t t1 = 0;
    while ((n = dp_wfm_compose_execute (c1, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          r1[t1 + i] = buf[i];
        t1 += n;
      }
    dp_wfm_compose_destroy (c1);
    DP_REQUIRE_MSG (t1 == 120, "repeats-less length");
    DP_REQUIRE_MSG (memcmp (rall, r1, 120 * sizeof (float _Complex)) == 0,
                    "instance 0 byte-identical to a repeats-less segment");

    /* noisy instances never share an AWGN realization ... */
    DP_REQUIRE_MSG (memcmp (rall, rall + 120, 100 * sizeof (float _Complex))
                        != 0,
                    "fresh noise per instance");
    /* ... while the underlying signal is fixed: clean instances repeat
     * byte-identically. */
    dp_wfm_source_t cb         = bpsk;
    cb.snr                     = 100.0; /* clean: no AWGN at all */
    dp_wfm_segment_t gc        = g3;
    gc.sources                 = &cb;
    dp_wfm_compose_state_t *cc = dp_wfm_compose_create (&gc, 1, 0, 0);
    DP_REQUIRE_MSG (cc, "clean repeats create");
    static float _Complex rc[512];
    size_t tc = 0;
    while ((n = dp_wfm_compose_execute (cc, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          rc[tc + i] = buf[i];
        tc += n;
      }
    dp_wfm_compose_destroy (cc);
    DP_REQUIRE_MSG (
        tc == 360 && memcmp (rc, rc + 120, 120 * sizeof (float _Complex)) == 0
            && memcmp (rc, rc + 240, 120 * sizeof (float _Complex)) == 0,
        "signal fixed: clean instances byte-identical");

    /* ranged off_samples re-draws per instance (a jittered burst train)
     * and the instance-0 draw matches the repeats-less draw. */
    dp_wfm_segment_t gr        = g3;
    gr.off_samples             = 10;
    gr.off_samples_hi          = 200;
    gr.ranged                  = DP_WFM_RANGE_OFF_SAMPLES;
    dp_wfm_compose_state_t *cr = dp_wfm_compose_create (&gr, 1, 0, 0);
    DP_REQUIRE_MSG (cr, "ranged repeats create");
    size_t rtot = 0;
    while ((n = dp_wfm_compose_execute (cr, buf, 777)) > 0)
      rtot += n;
    dp_wfm_compose_destroy (cr);
    DP_REQUIRE_MSG (rtot >= 3 * 110 && rtot <= 3 * 300,
                    "ranged gaps within bounds");
    dp_wfm_segment_t gr1         = gr;
    gr1.repeats                  = 1;
    dp_wfm_compose_state_t *cs   = dp_wfm_compose_create (&gr1, 1, 0, 0);
    size_t                  stot = 0;
    while ((n = dp_wfm_compose_execute (cs, buf, 777)) > 0)
      stot += n;
    dp_wfm_compose_destroy (cs);
    DP_REQUIRE_MSG (rtot != 3 * stot,
                    "per-instance gap draws are distinct (not 3x the first)");

    /* ── gap noise (gh-409): a noisy segment's trailing gap carries its
     * noise floor — the same AWGN stream, continued — while gap_noise=off
     * and clean scenes keep exact-zero gaps ── */
    dp_wfm_source_t  nsy = { .type     = DP_WFM_SYNTH_BPSK,
                             .snr      = 0.0, /* esno 0 dB, sps 2 → −3 dB fs */
                             .snr_mode = 3,
                             .seed     = 21,
                             .sps      = 2,
                             .pn_length = 7 };
    dp_wfm_segment_t gn  = { .sources     = &nsy,
                             .n_sources   = 1,
                             .fs          = 1e6,
                             .num_samples = 200,
                             .off_samples = 300 };
    dp_wfm_compose_state_t *cgn = dp_wfm_compose_create (&gn, 1, 0, 0);
    DP_REQUIRE_MSG (cgn, "gap-noise create");
    static float _Complex gna[512];
    size_t gt = 0;
    while ((n = dp_wfm_compose_execute (cgn, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          gna[gt + i] = buf[i];
        gt += n;
      }
    dp_wfm_compose_destroy (cgn);
    DP_REQUIRE_MSG (gt == 500, "gap-noise length");
    int gap_nz = 0;
    for (size_t i = 200; i < 500; i++)
      gap_nz += (gna[i] != 0.0f);
    DP_REQUIRE_MSG (gap_nz > 250, "noisy gap carries noise");
    double gp = 0;
    for (size_t i = 200; i < 500; i++)
      gp += creal (gna[i]) * creal (gna[i]) + cimag (gna[i]) * cimag (gna[i]);
    gp /= 300.0;
    double floor_p = pow (10.0, -(0.0 - 10.0 * log10 (2.0)) / 10.0);
    DP_REQUIRE_MSG (fabs (gp - floor_p) / floor_p < 0.35,
                    "gap noise power is the resolved floor");
    /* continuity: the gap is the seamless continuation of the on-time
     * stream — byte-identical to hand-driving the same synth. */
    dp_wfm_synth_state_t *ref = dp_wfm_compose_build_synth (
        &nsy, 1e6, 200, nsy.freq, nsy.snr, nsy.f_end, 0, 0, 0);
    DP_REQUIRE_MSG (ref, "reference synth");
    static float _Complex rr[512];
    dp_wfm_synth_steps (ref, rr, 200);
    dp_wfm_synth_noise_steps (ref, rr + 200, 300);
    dp_wfm_synth_destroy (ref);
    DP_REQUIRE_MSG (memcmp (gna, rr, 500 * sizeof (float _Complex)) == 0,
                    "gap is the byte-exact continuation of the on-time noise");
    /* the escape hatch restores hard zeros */
    dp_wfm_segment_t goff       = gn;
    goff.gap_noise              = 1;
    dp_wfm_compose_state_t *cof = dp_wfm_compose_create (&goff, 1, 0, 0);
    DP_REQUIRE_MSG (cof, "gap-noise off create");
    size_t ot = 0, zeros = 1;
    while ((n = dp_wfm_compose_execute (cof, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          if (ot + i >= 200 && buf[i] != 0.0f)
            zeros = 0;
        ot += n;
      }
    dp_wfm_compose_destroy (cof);
    DP_REQUIRE_MSG (ot == 500 && zeros, "gap_noise=off gap is exact zeros");

    /* ── delay_samples: a leading gap — clean prefix is zeros and shifts
     * the burst; a ranged delay re-draws per instance; the span replayer
     * reports the rendered timeline exactly ── */
    dp_wfm_source_t cln
        = { .type = DP_WFM_SYNTH_TONE, .freq = 1e5, .snr = 100.0 };
    dp_wfm_segment_t        gd = { .sources       = &cln,
                                   .n_sources     = 1,
                                   .fs            = 1e6,
                                   .num_samples   = 100,
                                   .off_samples   = 40,
                                   .delay_samples = 60 };
    dp_wfm_compose_state_t *cd = dp_wfm_compose_create (&gd, 1, 0, 0);
    DP_REQUIRE_MSG (cd, "delay create");
    static float _Complex da[256];
    size_t dt2 = 0;
    while ((n = dp_wfm_compose_execute (cd, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          da[dt2 + i] = buf[i];
        dt2 += n;
      }
    dp_wfm_compose_destroy (cd);
    DP_REQUIRE_MSG (dt2 == 200, "delay + on + off length");
    for (size_t i = 0; i < 60; i++)
      DP_REQUIRE_MSG (da[i] == 0.0f, "clean delay is zeros");
    DP_REQUIRE_MSG (da[60] != 0.0f && da[159] != 0.0f,
                    "burst placed after delay");
    for (size_t i = 160; i < 200; i++)
      DP_REQUIRE_MSG (da[i] == 0.0f, "clean trailing gap is zeros");
    /* delay=0 byte-compat: same segment without delay == da shifted */
    dp_wfm_segment_t g0        = gd;
    g0.delay_samples           = 0;
    dp_wfm_compose_state_t *c0 = dp_wfm_compose_create (&g0, 1, 0, 0);
    static float _Complex z0[256];
    size_t zt = 0;
    while ((n = dp_wfm_compose_execute (c0, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          z0[zt + i] = buf[i];
        zt += n;
      }
    dp_wfm_compose_destroy (c0);
    DP_REQUIRE_MSG (
        zt == 140 && memcmp (da + 60, z0, 140 * sizeof (float _Complex)) == 0,
        "delayed burst is the delay-less render, shifted");
    /* ranged delay × repeats: spans replay the rendered instance timeline */
    dp_wfm_segment_t gr2 = gd;
    gr2.delay_samples    = 10;
    gr2.delay_samples_hi = 90;
    gr2.ranged           = DP_WFM_RANGE_DELAY_SAMPLES;
    gr2.repeats          = 3;
    dp_wfm_span_t spans[8];
    size_t        nsp = dp_wfm_compose_spans (&gr2, 1, spans, 8);
    DP_REQUIRE_MSG (nsp == 3, "three instances replayed");
    DP_REQUIRE_MSG (spans[0].delay != spans[1].delay
                        || spans[1].delay != spans[2].delay,
                    "per-instance delay draws are distinct");

    /* ── the DRAWN values, not just the timing ──────────────────────────
     *
     * dp_wfm_compose_draws() answers "when AND what". The sidecar used to take
     * its timing from spans and its frequency/SNR from the source struct --
     * which for a ranged field holds `lo` -- so a row was exact about when
     * and wrong about what, and the exact half hid the other (doppler#1086).
     * These assert the two halves come from ONE walk: identical timing to
     * spans, one row per source, and values that actually vary. */
    {
      dp_wfm_source_t rsrc = *gr2.sources;
      rsrc.freq            = 1e5;
      rsrc.freq_hi         = 2e5;
      rsrc.snr             = 8.0;
      rsrc.snr_hi          = 14.0;
      rsrc.ranged          = DP_WFM_RANGE_FREQ | DP_WFM_RANGE_SNR;
      dp_wfm_segment_t gdw = gr2;
      gdw.sources          = &rsrc;
      gdw.n_sources        = 1;

      DP_REQUIRE_MSG (dp_wfm_compose_draws (&gdw, 1, NULL, 0) == 3,
                      "size-then-fill: one row per source per instance");
      dp_wfm_draw_t dr[8];
      size_t        ndr = dp_wfm_compose_draws (&gdw, 1, dr, 8);
      DP_REQUIRE_MSG (ndr == 3, "three rows for three instances");

      dp_wfm_span_t sp2[8];
      DP_REQUIRE_MSG (dp_wfm_compose_spans (&gdw, 1, sp2, 8) == 3, "3 spans");
      for (size_t i = 0; i < 3; i++)
        DP_REQUIRE_MSG (
            dr[i].start == sp2[i].start && dr[i].delay == sp2[i].delay
                && dr[i].on == sp2[i].on && dr[i].off == sp2[i].off,
            "draws and spans report ONE timeline -- they walk "
            "the same draw, so they cannot disagree");

      for (size_t i = 0; i < 3; i++)
        {
          DP_REQUIRE_MSG (dr[i].seg == 0 && dr[i].instance == i
                              && dr[i].src == 0,
                          "each row names its own (segment, instance, src)");
          DP_REQUIRE_MSG (dr[i].freq >= 1e5 && dr[i].freq <= 2e5,
                          "a drawn freq lies inside its range");
          DP_REQUIRE_MSG (dr[i].snr >= 8.0 && dr[i].snr <= 14.0,
                          "a drawn snr lies inside its range");
        }
      /* The defect's signature: reading `lo` gives three identical rows
         sitting exactly on the bound. Both are refused. */
      DP_REQUIRE_MSG (dr[0].freq != dr[1].freq || dr[1].freq != dr[2].freq,
                      "per-instance freq draws are distinct -- three equal "
                      "values is what reading the range's lo looks like");
      DP_REQUIRE_MSG (dr[0].freq != 1e5 || dr[1].freq != 1e5,
                      "a drawn freq is not the range's lo");

      /* An UN-ranged field reports its scalar, so a consumer never has to
         branch on the `ranged` bitmask to know what it is looking at. */
      dp_wfm_source_t fsrc = rsrc;
      fsrc.ranged          = 0;
      fsrc.freq            = 1234.0;
      fsrc.snr             = 5.5;
      fsrc.level           = -3.25;
      dp_wfm_segment_t gfx = gdw;
      gfx.sources          = &fsrc;
      dp_wfm_draw_t fx[8];
      DP_REQUIRE_MSG (dp_wfm_compose_draws (&gfx, 1, fx, 8) == 3, "3 fixed");
      DP_REQUIRE_MSG (fx[0].freq == 1234.0 && fx[2].freq == 1234.0
                          && fx[1].snr == 5.5 && fx[1].level == -3.25,
                      "an un-ranged field reports its own scalar");
    }
    dp_wfm_compose_state_t *cr2      = dp_wfm_compose_create (&gr2, 1, 0, 0);
    size_t                  rtot2    = 0;
    size_t                  first_on = 0, seen = 0;
    while ((n = dp_wfm_compose_execute (cr2, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          if (!seen && buf[i] != 0.0f)
            {
              first_on = rtot2 + i;
              seen     = 1;
            }
        rtot2 += n;
      }
    dp_wfm_compose_destroy (cr2);
    size_t expect = 0;
    for (size_t q = 0; q < 3; q++)
      expect += spans[q].delay + spans[q].on + spans[q].off;
    DP_REQUIRE_MSG (rtot2 == expect, "rendered length == replayed span total");
    DP_REQUIRE_MSG (first_on == spans[0].delay,
                    "first burst lands where the span replay says");

    /* multi-source sum: the gap accumulates every source's noise term (the
     * resolved floor source keeps running while the cleaned signal sources
     * contribute zero) — long gap so the SCRATCH_CAP chunking path runs. */
    dp_wfm_source_t mix2[2]
        = { { .type = DP_WFM_SYNTH_TONE, .freq = 0.05, .snr = 3.0, .seed = 5 },
            { .type  = DP_WFM_SYNTH_TONE,
              .freq  = -0.1,
              .level = -6.0,
              .snr   = 100.0,
              .seed  = 6 } };
    dp_wfm_segment_t        gsum2 = { .sources     = mix2,
                                      .n_sources   = 2,
                                      .fs          = 1e6,
                                      .num_samples = 100,
                                      .off_samples = 6000, /* > SCRATCH_CAP */
                                      .delay_samples = 50 };
    dp_wfm_compose_state_t *cs2   = dp_wfm_compose_create (&gsum2, 1, 0, 0);
    DP_REQUIRE_MSG (cs2, "sum gap-noise create");
    size_t st2 = 0, nz2 = 0;
    double sp2 = 0;
    while ((n = dp_wfm_compose_execute (cs2, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          {
            size_t pos = st2 + i;
            if (pos >= 150 && pos < 6150)
              {
                nz2 += (buf[i] != 0.0f);
                sp2 += creal (buf[i]) * creal (buf[i])
                       + cimag (buf[i]) * cimag (buf[i]);
              }
          }
        st2 += n;
      }
    dp_wfm_compose_destroy (cs2);
    DP_REQUIRE_MSG (st2 == 50 + 100 + 6000, "sum delay+on+off length");
    DP_REQUIRE_MSG (nz2 > 5000, "sum gap carries the resolved floor");
    sp2 /= 6000.0;
    /* anchor: tone at 3 dB over fs → floor power 10^(-3/10) ≈ 0.501 */
    DP_REQUIRE_MSG (fabs (sp2 - 0.501) / 0.501 < 0.35,
                    "sum gap power ≈ floor");

    /* the span replayer's ranged num_samples branch */
    dp_wfm_segment_t gsp = gd;
    gsp.num_samples      = 80;
    gsp.num_samples_hi   = 120;
    gsp.ranged           = DP_WFM_RANGE_NUM_SAMPLES;
    dp_wfm_span_t sp1[1];
    DP_REQUIRE_MSG (dp_wfm_compose_spans (&gsp, 1, sp1, 1) == 1
                        && sp1[0].on >= 80 && sp1[0].on <= 120,
                    "spans replay a ranged on-time");

    /* noise_steps guards: NULL state / zero n are no-ops */
    dp_wfm_synth_noise_steps (NULL, buf, 4);
    dp_wfm_synth_state_t *g1s = dp_wfm_compose_build_synth (
        &cln, 1e6, 100, cln.freq, cln.snr, cln.f_end, 0, 0, 0);
    DP_REQUIRE_MSG (g1s, "guard synth");
    dp_wfm_synth_noise_steps (g1s, buf, 0);
    buf[0] = 1.0f;
    dp_wfm_synth_noise_steps (g1s, buf, 1); /* clean → writes exact zeros */
    DP_REQUIRE_MSG (buf[0] == 0.0f, "clean noise_steps writes zeros");
    dp_wfm_synth_destroy (g1s);

    /* sum form emits delay/gap_noise keys too */
    dp_wfm_segment_t gse        = gsum2;
    gse.gap_noise               = 1;
    dp_wfm_compose_state_t *cse = dp_wfm_compose_create (&gse, 1, 0, 0);
    DP_REQUIRE_MSG (cse, "sum emit create");
    size_t                  nse = 0;
    const dp_wfm_segment_t *gge
        = dp_wfm_compose_segments (cse, &nse, NULL, NULL);
    char *jse = dp_wfm_spec_to_json (gge, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (cse);
    DP_REQUIRE_MSG (jse && strstr (jse, "\"sum\"")
                        && strstr (jse, "\"delay_samples\"")
                        && strstr (jse, "\"gap_noise\""),
                    "sum form emits delay + gap_noise");
    dp_wfm_compose_state_t *cre2 = dp_wfm_compose_from_json (jse);
    free (jse);
    DP_REQUIRE_MSG (cre2, "sum delay/gap_noise json parses");
    dp_wfm_compose_destroy (cre2);

    /* JSON: delay + gap_noise round-trip; omitted at defaults */
    dp_wfm_segment_t gjd        = gd;
    gjd.gap_noise               = 1;
    dp_wfm_compose_state_t *cj2 = dp_wfm_compose_create (&gjd, 1, 0, 0);
    size_t                  nj2 = 0;
    const dp_wfm_segment_t *gg2
        = dp_wfm_compose_segments (cj2, &nj2, NULL, NULL);
    char *jd = dp_wfm_spec_to_json (gg2, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (cj2);
    DP_REQUIRE_MSG (jd && strstr (jd, "\"delay_samples\"")
                        && strstr (jd, "\"gap_noise\""),
                    "delay + gap_noise keys emitted");
    dp_wfm_compose_state_t *jr2 = dp_wfm_compose_from_json (jd);
    free (jd);
    DP_REQUIRE_MSG (jr2, "delay json parses");
    static float _Complex jda[256];
    size_t jdt = 0;
    while ((n = dp_wfm_compose_execute (jr2, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          jda[jdt + i] = buf[i];
        jdt += n;
      }
    dp_wfm_compose_destroy (jr2);
    DP_REQUIRE_MSG (
        jdt == 200 && memcmp (da, jda, 200 * sizeof (float _Complex)) == 0,
        "delay json round-trip byte-identical");
    dp_wfm_compose_state_t *cjd = dp_wfm_compose_create (&g0, 1, 0, 0);
    size_t                  njd = 0;
    const dp_wfm_segment_t *ggd
        = dp_wfm_compose_segments (cjd, &njd, NULL, NULL);
    char *j0 = dp_wfm_spec_to_json (ggd, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (cjd);
    DP_REQUIRE_MSG (j0 && !strstr (j0, "\"delay_samples\"")
                        && !strstr (j0, "\"gap_noise\""),
                    "delay + gap_noise omitted at defaults");
    free (j0);

    /* JSON: repeats emitted (and only when > 1), round-trip byte-identical */
    dp_wfm_compose_state_t *cj = dp_wfm_compose_create (&g3, 1, 0, 0);
    size_t                  nj = 0;
    const dp_wfm_segment_t *gj = dp_wfm_compose_segments (cj, &nj, NULL, NULL);
    char                   *js = dp_wfm_spec_to_json (gj, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (cj);
    DP_REQUIRE_MSG (js && strstr (js, "\"repeats\""), "repeats key emitted");
    dp_wfm_compose_state_t *jr = dp_wfm_compose_from_json (js);
    free (js);
    DP_REQUIRE_MSG (jr, "repeats from_json");
    static float _Complex jall2[512];
    size_t jt2 = 0;
    while ((n = dp_wfm_compose_execute (jr, buf, 777)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          jall2[jt2 + i] = buf[i];
        jt2 += n;
      }
    dp_wfm_compose_destroy (jr);
    DP_REQUIRE_MSG (
        jt2 == rt && memcmp (rall, jall2, rt * sizeof (float _Complex)) == 0,
        "repeats json round-trip byte-identical");
    dp_wfm_compose_state_t *c1j = dp_wfm_compose_create (&g1, 1, 0, 0);
    size_t                  n1j = 0;
    const dp_wfm_segment_t *g1j
        = dp_wfm_compose_segments (c1j, &n1j, NULL, NULL);
    char *j1 = dp_wfm_spec_to_json (g1j, 1, 0, 0, 0, 0.0);
    dp_wfm_compose_destroy (c1j);
    DP_REQUIRE_MSG (j1 && !strstr (j1, "\"repeats\""),
                    "repeats omitted at 1 (old specs unchanged)");
    free (j1);
  }

  /* ── the resolved floor reproduces the bundled noise power ──────────────
   *
   * dp_wfm_snr_over_fs() decides where a multi-source segment's shared noise
   * floor sits; dp_wfm_synth_create() decides how much noise a single bundled
   * source makes. If those two disagree, the same requested SNR means two
   * different things depending on how many sources happen to share a segment
   * — and nothing else in the tree would say so, because each is internally
   * consistent. That claim used to be a comment ("mirrors the conversion in
   * wfm_synth_core.c"), over a second copy of the formula.
   *
   * The expected noise powers below are LITERALS, derived by hand, and that
   * is the whole point of the test. The first version of it computed the
   * expectation by calling dp_wfm_snr_over_fs() and compared that against the
   * noise the generator made — but both now route through one shared
   * conversion, so the two sides moved together: dropping the bits-per-symbol
   * term from the Eb/No branch left the test green. A known answer cannot
   * follow the code it checks.
   */
  {
    /* Unit-power sources, so P_total - 1 IS the noise power. N = 10^(-snr_fs
       /10) with snr_fs = snr - 10log10(span) for Es/No, plus 10log10(bps)
       first for Eb/No, and snr itself over fs. At snr = 9 dB:

         tone  fs    sps=8    snr_fs = +9.0000   N = 0.125893
         bpsk  Es/No sps=8    snr_fs = -0.0309   N = 1.007140
         bpsk  Eb/No sps=8    snr_fs = -0.0309   N = 1.007140  (bps=1)
         qpsk  Es/No sps=4    snr_fs = +2.9794   N = 0.503570
         qpsk  Eb/No sps=4    snr_fs = +5.9897   N = 0.251785  (bps=2)
         bpsk  auto  sps=16   snr_fs = -3.0412   N = 2.014281  (auto->Es/No)
         tone  auto  sps=16   snr_fs = +9.0000   N = 0.125893  (auto->fs) */
    const struct
    {
      int    type, mode, sps;
      double expect;
    } cases[] = {
      { 0, 1, 8, 0.125893 },  { 3, 3, 8, 1.007140 }, { 3, 2, 8, 1.007140 },
      { 4, 3, 4, 0.503570 },  { 4, 2, 4, 0.251785 }, { 3, 0, 16, 2.014281 },
      { 0, 0, 16, 0.125893 },
    };
    const double snr_db = 9.0;
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++)
      {
        dp_wfm_source_t         s  = { .type      = cases[k].type,
                                       .freq      = 0.0,
                                       .snr       = snr_db,
                                       .snr_mode  = cases[k].mode,
                                       .seed      = 11,
                                       .sps       = cases[k].sps,
                                       .pn_length = 9,
                                       .pn_poly   = 0 };
        dp_wfm_segment_t        g  = { .sources     = &s,
                                       .n_sources   = 1,
                                       .fs          = 1e6,
                                       .num_samples = 200000,
                                       .off_samples = 0 };
        dp_wfm_compose_state_t *cc = dp_wfm_compose_create (&g, 1, 0, 0);
        DP_REQUIRE_MSG (cc, "floor/bundled: create");
        double p   = 0.0;
        size_t got = 0, nn;
        float _Complex b[4096];
        while ((nn = dp_wfm_compose_execute (cc, b, 4096)) > 0)
          {
            for (size_t i = 0; i < nn; i++)
              p += (double)(crealf (b[i]) * crealf (b[i])
                            + cimagf (b[i]) * cimagf (b[i]));
            got += nn;
          }
        dp_wfm_compose_destroy (cc);
        DP_REQUIRE_MSG (got == 200000, "floor/bundled: sample count");
        double measured = p / (double)got - 1.0; /* minus the unit signal */
        char   msg[160];
        snprintf (msg, sizeof msg,
                  "type=%d mode=%d sps=%d: carries noise %.4f, the requested "
                  "%.0f dB means %.4f",
                  cases[k].type, cases[k].mode, cases[k].sps, measured, snr_db,
                  cases[k].expect);
        /* 3% covers the statistical spread at 200k samples; the errors this
           catches are factors (a missing 10log10(sps) is 9 dB at sps=8, and a
           dropped bits-per-symbol term is 3 dB at QPSK). */
        DP_REQUIRE_MSG (
            fabs (measured - cases[k].expect) < 0.03 * cases[k].expect, msg);
      }
  }

  /* ── an UNSPREAD frame: the descriptor is the waveform ──────────────────
   *
   * These fields were accepted, stored, readable back, and applied on no
   * unspread face at all: `dp_wfm_source_attach_dsss` returned early for every
   * non-dsss type and nothing else consumed them, so a caller who asked for a
   * framed BPSK waveform got an unframed one and no way to find out. What made
   * that survivable is that no test asserted the frame CHANGES anything — so
   * that is what these assert, at the layer both the CLI and Python cross.  */
  {
    static const uint8_t sync_bits[13]
        = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1 }; /* Barker-13 */
    static const uint8_t acq_bits[8] = { 1, 0, 1, 0, 1, 0, 1, 0 };
    static const uint8_t payload[16]
        = { 0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 0, 1, 1, 0 };
    dp_wfm_source_t plain  = { .type       = DP_WFM_SYNTH_BITS,
                               .snr        = 100.0,
                               .sps        = 1,
                               .pn_length  = 7,
                               .data.bits  = (uint8_t *)payload,
                               .data.len   = sizeof payload,
                               .modulation = 1 /* bpsk */ };
    dp_wfm_source_t framed = plain;
    framed.acq_code.bits   = acq_bits;
    framed.acq_code.len    = sizeof acq_bits;
    framed.acq_reps        = 4;
    /* [preamble x 4 | Barker-13 | data | CRC-16] as a DESCRIPTION: a source
       carries neither a sync word nor a CRC of its own, and a carried frame
       is the whole frame, so the unspread preamble moves into it. */
    const dp_wfm_seq_t  framed_sync = { .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = sync_bits,
                                        .len  = sizeof sync_bits };
    dp_wfm_frame_desc_t framed_fd;
    DP_REQUIRE (
        dp_wfm_source_common_frame (&framed, &framed_sync, 1, &framed_fd)
        == 0);
    framed.frame    = &framed_fd;
    framed.acq_code = (dp_wfm_seq_t){ 0 };

    /* A data source IS a frame's payload: [data:LEN | crc] at the least,
       so a source with one is framed (doppler#1718 retired the unframed
       pattern it replaces). */
    DP_REQUIRE_MSG (dp_wfm_source_has_frame (&plain),
                    "a data source frames its source");
    DP_REQUIRE_MSG (dp_wfm_source_has_frame (&framed), "and so does this");
    /* The frame is honoured where the payload is explicit, and refused with a
       reason where it is not — never accepted and dropped. */
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&framed) == NULL,
                    "bits is fine");

    /* A PN-sourced waveform CAN be framed now, given a payload. #755 refused
       --type bpsk outright because the synth's LFSR is endless and nothing
       said where the payload stopped; a payload length is that bound, so the
       question is the one BITS always answered -- is there a payload at all
       (gh-762). */
    dp_wfm_source_t framed_pn = framed;
    framed_pn.type = DP_WFM_SYNTH_BPSK; /* symbols from the PN LFSR */
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&framed_pn) == NULL,
                    "a bounded payload is what a framed PN-sourced waveform "
                    "was ever missing");
    dp_wfm_synth_state_t *psy = dp_wfm_source_to_synth (&framed_pn, 1e6);
    DP_REQUIRE_MSG (psy, "and it BUILDS on the standalone face");
    dp_wfm_synth_destroy (psy);

    /* The same source with a GENERATED payload -- the shape `--bits pn:N:REG`
       resolves to, and what makes a 100k-bit frame six numbers in a record. */
    dp_wfm_source_t framed_gen = framed_pn;
    framed_gen.data
        = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_PN, .len = 64, .reg_bits = 7 };
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&framed_gen) == NULL,
                    "a generated payload is a payload -- tested on LENGTH, "
                    "never on the array a generated kind does not have");
    dp_wfm_synth_state_t *gsy = dp_wfm_source_to_synth (&framed_gen, 1e6);
    DP_REQUIRE_MSG (gsy, "a framed waveform whose payload is GENERATED "
                         "builds -- the last place gh-762's flattening "
                         "survived was this descriptor's payload field");
    dp_wfm_synth_destroy (gsy);

    /* doppler#1592: the two paths that still read the POINTER. A generated
       payload has no array, so an unframed `bits` source refused it and a
       continuous dsss source silently swapped it for the PRBS default. Each is
       held to the same bits given LITERALLY, and the continuous one also to
       the diverging default, so a path that ignored the payload cannot pass
       by emitting something plausible. */
    {
      const dp_wfm_seq_t gen
          = { .kind = DP_WFM_SEQ_PN, .len = 64, .reg_bits = 7 };
      uint8_t lit[64];
      DP_REQUIRE_MSG (dp_wfm_seq_bits (&gen, lit, 64) == 64,
                      "the generated payload materialises");
      const dp_wfm_seq_t litq
          = { .kind = DP_WFM_SEQ_LITERAL, .len = 64, .bits = lit };
      /* 8192 samples: ~100 data symbols at 80 samples each on the
         continuous leg. Fewer, and the first bits of two PN streams seeded
         alike can coincide, so the fixture stops telling them apart. */
      enum
      {
        N = 8192
      };
      static float _Complex a[N], b[N];

      dp_wfm_source_t ub       = DP_WFM_SOURCE_DEFAULTS;
      ub.type                  = DP_WFM_SYNTH_BITS;
      ub.data                  = gen;
      dp_wfm_synth_state_t *ga = dp_wfm_source_to_synth (&ub, 1e6);
      ub.data                  = litq;
      dp_wfm_synth_state_t *la = dp_wfm_source_to_synth (&ub, 1e6);
      DP_REQUIRE_MSG (ga && la, "an unframed bits source builds from a "
                                "GENERATED payload, not only a literal one");
      dp_wfm_synth_steps (ga, a, N);
      dp_wfm_synth_steps (la, b, N);
      DP_CHECK_MSG (memcmp (a, b, sizeof a) == 0,
                    "unframed bits: generated == the same bits literally");
      dp_wfm_synth_destroy (ga);
      dp_wfm_synth_destroy (la);

      uint8_t         dcode[4] = { 1, 0, 1, 1 };
      dp_wfm_source_t cd       = DP_WFM_SOURCE_DEFAULTS;
      cd.type                  = DP_WFM_SYNTH_DSSS;
      cd.sps                   = 2;
      cd.symbol_rate           = 12500.0;
      /* Unframed: a frame would make the payload ride attach_frame instead
         of the data path under test -- which is exactly how the first
         version of this pin passed with the defect put back. */
      cd.data_code             = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                                 .len  = 4,
                                                 .bits = dcode };
      cd.data                  = gen;
      dp_wfm_synth_state_t *gc = dp_wfm_source_to_synth (&cd, 1e6);
      cd.data                  = litq;
      dp_wfm_synth_state_t *lc = dp_wfm_source_to_synth (&cd, 1e6);
      cd.data                  = (dp_wfm_seq_t){ 0 };
      dp_wfm_synth_state_t *pc = dp_wfm_source_to_synth (&cd, 1e6);
      static float _Complex c[N];
      DP_REQUIRE_MSG (gc && lc && pc, "continuous dsss builds all three");
      dp_wfm_synth_steps (gc, a, N);
      dp_wfm_synth_steps (lc, b, N);
      dp_wfm_synth_steps (pc, c, N);
      DP_CHECK_MSG (memcmp (a, c, sizeof a) != 0,
                    "precondition: the payload and the PRBS default differ");
      DP_CHECK_MSG (memcmp (a, b, sizeof a) == 0,
                    "continuous dsss: a generated payload is SENT, not "
                    "silently replaced by the PRBS default");
      dp_wfm_synth_destroy (gc);
      dp_wfm_synth_destroy (lc);
      dp_wfm_synth_destroy (pc);
    }

    dp_wfm_source_t framed_empty = framed;
    framed_empty.data.bits       = NULL;
    framed_empty.data.len        = 0;
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&framed_empty) != NULL,
                    "a frame with no payload is refused");

    /* A type that carries no bit stream at all still cannot be framed, and
       the refusal REACHES the caller on both faces. Asserting only that the
       predicate returns a message would leave the two construction paths free
       to ignore it — which is precisely the shape of the bug: the fields were
       validated nowhere and dropped silently. */
    dp_wfm_source_t framed_chirp = framed;
    framed_chirp.type            = DP_WFM_SYNTH_CHIRP;
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&framed_chirp) != NULL,
                    "a chirp has no bit stream to frame, payload or not");
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&framed_chirp, 1.0),
                    "the standalone face refuses a frame the waveform type "
                    "cannot carry");
    dp_wfm_segment_t bad_seg = { .sources     = &framed_chirp,
                                 .n_sources   = 1,
                                 .fs          = 1e6,
                                 .num_samples = 64,
                                 .off_samples = 0 };
    DP_REQUIRE_MSG (!dp_wfm_compose_create (&bad_seg, 1, 0, 0),
                    "and the composer refuses the same segment, before it "
                    "builds anything");

    /* THE assertion whose absence was the bug. */
    size_t nb = 32 + 13 + 16 + 16; /* preamble + sync + payload + crc */
    float _Complex *a = malloc (nb * sizeof *a);
    float _Complex *b = malloc (nb * sizeof *b);
    DP_REQUIRE_MSG (a && b, "alloc");
    /* dp_wfm_compose_build_synth is THE single synth-construction path (the
       standalone Synth reaches the same attach through the shared bridge —
       covered from Python, where that face actually lives). */
    dp_wfm_synth_state_t *sp = dp_wfm_compose_build_synth (
        &plain, 1.0, nb, 0.0, 100.0, 0.0, 0, 0, 0);
    dp_wfm_synth_state_t *sf = dp_wfm_compose_build_synth (
        &framed, 1.0, nb, 0.0, 100.0, 0.0, 0, 0, 0);
    DP_REQUIRE_MSG (sp && sf, "both sources build");
    dp_wfm_synth_steps (sp, a, nb);
    dp_wfm_synth_steps (sf, b, nb);
    DP_REQUIRE_MSG (memcmp (a, b, nb * sizeof *a) != 0,
                    "a framed source must not emit the unframed waveform");

    /* And it is not merely DIFFERENT — it is the descriptor's own bits, so
       the layout, the CRC's position and its bit order come from the one
       place the receiver reads them from too. */
    const dp_wfm_seq_t         fpre = { .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = acq_bits,
                                        .len  = sizeof acq_bits };
    const dp_wfm_seq_t         fsyn = { .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = sync_bits,
                                        .len  = sizeof sync_bits };
    const dp_wfm_seq_t         fpay = { .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = payload,
                                        .len  = sizeof payload };
    dp_wfm_frame_desc_t        f;
    dp_wfm_frame_desc_layout_t fl;
    DP_REQUIRE (dp_wfm_frame_fixed (&f, &fpre, 4, &fsyn, &fpay, 1) == 0);
    DP_REQUIRE_MSG (dp_wfm_frame_desc_layout (&f, &fl) == 0
                        && fl.frame_bits == nb,
                    "the frame is nb bits");
    uint8_t *want = malloc (nb);
    DP_REQUIRE_MSG (want && dp_wfm_frame_assemble (&f, NULL, want, nb) == nb,
                    "frame bits");
    for (size_t i = 0; i < nb; i++)
      {
        /* bpsk: bit 0 -> +1, bit 1 -> -1 (wfm_synth's mapping, sps == 1). */
        float expect = want[i] ? -1.0f : 1.0f;
        DP_REQUIRE_MSG (fabsf (crealf (b[i]) - expect) < 1e-6f,
                        "the framed stream IS the assembly of its own "
                        "description, symbol for symbol");
      }
    /* One frame -- the data is one chunk -- and then SILENCE: the frame is
       not cycled (doppler#1718). More frames are more data, each pulled
       from the source; a frame sent again is a line nobody sent. */
    float _Complex       *c2 = malloc (2 * nb * sizeof *c2);
    dp_wfm_synth_state_t *sc = dp_wfm_compose_build_synth (
        &framed, 1.0, 2 * nb, 0.0, 100.0, 0.0, 0, 0, 0);
    DP_REQUIRE_MSG (c2 && sc, "two-frame alloc");
    dp_wfm_synth_steps (sc, c2, 2 * nb);
    int silent = 1;
    for (size_t i = nb; i < 2 * nb; i++)
      if (cabsf (c2[i]) != 0.0f)
        silent = 0;
    DP_REQUIRE_MSG (memcmp (c2, b, nb * sizeof *c2) == 0 && silent,
                    "the frame once, then silence: no cycle");

    /* ── an UNBUILDABLE frame must FAIL the build, on both paths ──────────
     *
     * dp_wfm_frame_assemble() refuses a description it cannot materialise
     * rather than half-writing one, and the two construction paths have to
     * turn that into a NULL synth. Without that they would fall through to an
     * unframed waveform — the very failure the rest of this section exists to
     * pin, one layer down and this time silent even to a byte comparison,
     * because there would be nothing to compare against.
     *
     * A preamble LENGTH with no preamble ARRAY is that state. No face can
     * currently spell it — the CLI and wfm_json.c both derive the length FROM
     * the array — so it is a C-level guard and it is asserted in C. The
     * user-facing rule now catches it FIRST, with a sentence: the source's
     * frame is asked whether it assembles, and a field that cannot be built
     * is a frame that does not. The build paths still refuse on their own,
     * because a caller may build without asking. */
    dp_wfm_source_t broken = framed;
    broken.frame           = NULL; /* the common frame, from the preamble: */
    broken.acq_code = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                      .bits = NULL, /* a LENGTH, no array */
                                      .len  = sizeof acq_bits };
    broken.acq_reps = 4;
    DP_REQUIRE_MSG (dp_wfm_source_has_frame (&broken),
                    "still reads as framed");
    const char *bwhy = dp_wfm_source_frame_error (&broken);
    DP_REQUIRE_MSG (bwhy && strstr (bwhy, "does not assemble"),
                    "and is refused as a frame that does not assemble");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_build_synth (&broken, 1.0, nb, 0.0, 100.0, 0.0, 0, 0,
                                     0),
        "the composer's build fails rather than emitting an unframed "
        "waveform");
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&broken, 1.0),
                    "and the standalone bridge agrees — they share the attach "
                    "for exactly this reason");

    /* `data:LEN` as the data source ITSELF has no bits: it is the frame's
       field a data source fills, so it is refused by name, framed or not,
       and nothing is built from it. */
    dp_wfm_source_t dsrc = framed;
    dsrc.data        = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 64 };
    const char *dwhy = dp_wfm_source_error (&dsrc);
    DP_REQUIRE_MSG (dwhy && strstr (dwhy, "no bits of its own"),
                    "data:LEN as a source's data is refused by name");
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&dsrc, 1.0),
                    "and nothing is built from it");
    dp_wfm_source_t bare = { 0 };
    bare.type            = DP_WFM_SYNTH_BITS;
    bare.data        = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 64 };
    const char *pwhy = dp_wfm_source_error (&bare);
    DP_REQUIRE_MSG (pwhy && strstr (pwhy, "no bits of its own"),
                    "and with no frame around it");
    dp_wfm_source_t pre = framed;
    pre.frame           = NULL;
    pre.acq_code        = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 16 };
    const char *swhy    = dp_wfm_source_error (&pre);
    DP_REQUIRE_MSG (swhy && strstr (swhy, "only a frame's payload"),
                    "a data:LEN preamble is refused: only a payload draws "
                    "from a data source");

    dp_wfm_synth_destroy (sp);
    dp_wfm_synth_destroy (sf);
    dp_wfm_synth_destroy (sc);
    free (a);
    free (b);
    free (c2);
    free (want);
  }

  /* ── the interleaver's span INCLUDES the outer code's check symbols ──
   *
   * The interleave stage covers the whole data group -- payload, its CRC,
   * and the outer code's check symbols -- and the
   * flag guard validated payload + CRC only. So the check ran against a
   * DIFFERENT span from the one the stage permutes, and refused the
   * canonical CCSDS arrangement: 223 octets under RS(255,223) interleaved 5
   * deep at unit 8. 1784 bits does not divide by 40; the 2040 the stage
   * actually covers divides exactly 51 times.
   *
   * That refusal was pinned in the flag-matrix golden as an expected exit 2,
   * which is how a guard rejecting valid input survives: the evidence for
   * the flag was the failure it caused. */
  {
    static uint8_t frame[223 * 8]; /* 223 octets, the RS(255,223) message */
    for (size_t i = 0; i < sizeof frame; i++)
      frame[i] = (uint8_t)(i & 1u);

    const dp_wfm_seq_t pl
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = frame, .len = sizeof frame };
    dp_wfm_frame_desc_t d5;
    const coded_t       c5 = { .payload = &pl, .rs = 1, .ilv = 5, .unit = 8 };
    DP_REQUIRE (coded_frame (&c5, &d5) == 0);
    dp_wfm_source_t cadu = { .type       = DP_WFM_SYNTH_BITS,
                             .snr        = 100.0,
                             .sps        = 1,
                             .pn_length  = 7,
                             .modulation = 1,
                             .data       = pl,
                             .frame      = &d5 };
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&cadu) == NULL,
                    "223 octets + RS parity is 2040 bits, which 5 x 8 "
                    "divides 51 times -- the arrangement CCSDS specifies");

    /* The refusal still bites, or losing it would have passed the case
       above just as well. It is provoked WITHOUT disturbing the outer code's
       own geometry, so the interleaver is what refuses: keep the 223 octets
       and change the depth -- 2040 divides by 5*8 and does not divide by
       2*8, because 255 is odd. A bad kernel geometry no longer lays out
       cleanly and assembles to NOTHING: the source refuses it, with a
       sentence, before anything is generated. */
    dp_wfm_frame_desc_t d2    = d5;
    d2.stage[1].depth         = 2;
    dp_wfm_source_t odd_depth = cadu;
    odd_depth.frame           = &d2;
    const char *why           = dp_wfm_source_frame_error (&odd_depth);
    DP_REQUIRE_MSG (why != NULL,
                    "a data group that is not a whole number of units is "
                    "still refused");
    DP_REQUIRE_MSG (strstr (why, "does not assemble") != NULL,
                    "and refused as a frame that does not ASSEMBLE -- the "
                    "kernel's own rule, asked by running it");

    /* The outer code's rule, by the same question: a short payload is
       refused rather than padded (virtual fill is not implemented). */
    static const uint8_t sixteen[16] = { 0 };
    const dp_wfm_seq_t   s16         = { .kind = DP_WFM_SEQ_LITERAL,
                                         .bits = sixteen,
                                         .len  = sizeof sixteen };
    dp_wfm_frame_desc_t  dshort;
    const coded_t        cshort = { .payload = &s16, .rs = 1 };
    DP_REQUIRE (coded_frame (&cshort, &dshort) == 0);
    dp_wfm_source_t short_rs = cadu;
    short_rs.frame           = &dshort;
    short_rs.data            = s16;
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&short_rs) != NULL,
                    "an outer code over 16 bits is refused, not padded");

    /* And without an outer code the span is payload + CRC, unchanged: 16
       payload bits and no CRC is two units of 8, so depth 2 divides it. */
    dp_wfm_frame_desc_t dno;
    const coded_t       cno = { .payload = &s16, .ilv = 2, .unit = 8 };
    DP_REQUIRE (coded_frame (&cno, &dno) == 0);
    dp_wfm_source_t no_outer = cadu;
    no_outer.frame           = &dno;
    no_outer.data            = s16;
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&no_outer) == NULL,
                    "with no outer code the group is payload + CRC");
  }

  /* ── a coded description assembles to the RIGHT frame, on the wire ────
   *
   * `coded_frame` above writes each shape by name, the way a `--frame FILE`
   * does, and the source carries it. The oracle is the frame built by hand
   * from the stage KERNELS,
   * in the order and over the spans docs/design/frames.md states: the CRC
   * over the payload; the outer code over payload + CRC
   * (dp_test_cadu, dp_cadu_test.h, with only `rs_depth` set); the randomiser
   * and then the interleaver over that data group; then marker, preamble, sync
   * and the data group on the wire; then the inner code over all of it.
   *
   * No description is involved on the oracle's side, so a builder that
   * wired a stage over the wrong fields, or in the wrong order, disagrees
   * on the ASSEMBLED BITS. (The oracle used to be a second description
   * builder, `dp_ccsds_tm_frame_desc_of`; two derivations of the covers
   * agreeing was never evidence that either was right, which is why it was
   * deleted.)
   *
   * The stage LIST is asserted too, not only the bits (doppler#1031): a
   * spare zero-initialised stage reads as CRC16 over no fields -- "does not
   * run" -- so it assembles byte-identically and is still wrong.
   *
   * Every case must assemble (the REQUIRE below): a refusal on both sides
   * would be agreement about nothing.
   */
  {
    static uint8_t payload[223 * 8];
    for (size_t i = 0; i < sizeof payload; i++)
      payload[i] = (uint8_t)((i * 7u + (i >> 3)) & 1u); /* structured */
    static const uint8_t syncw[13] = { 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 0, 1 };
    static const uint8_t pre[8]    = { 1, 0, 1, 0, 1, 0, 1, 0 };

    const struct
    {
      int         asm_, crc, rs, rand, conv;
      unsigned    ilv, unit;
      size_t      n_sync, n_pre, reps;
      const char *what;
    } CASES[] = {
      { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "payload alone" },
      { 0, 1, 0, 0, 0, 0, 0, 13, 0, 0, "sync + CRC" },
      { 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, "ASM + CRC" },
      { 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, "outer code" },
      { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, "CRC inside the outer code" },
      { 1, 0, 1, 2, 0, 0, 0, 0, 0, 0, "ASM + outer + randomiser" },
      { 1, 0, 1, 1, 0, 5, 8, 0, 0, 0, "and an interleaver" },
      { 1, 0, 1, 1, 1, 5, 8, 0, 0, 0, "and the inner code" },
      { 0, 1, 0, 0, 0, 0, 0, 13, 8, 4, "a preamble, repeated" },
    };

    for (size_t c = 0; c < sizeof CASES / sizeof CASES[0]; c++)
      {
        /* The outer code needs payload PLUS its CRC to be exactly
           223*depth octets -- virtual fill is not implemented and a short
           frame is refused rather than padded (the source's own guard says
           so). Size the payload to match, or the case tests a refusal
           instead of a frame. */
        size_t n_bits = sizeof payload;
        if (CASES[c].rs)
          n_bits = (size_t)223u * (size_t)CASES[c].rs * 8u
                   - (CASES[c].crc ? DP_WFM_FRAME_CRC_BITS : 0u);

        const dp_wfm_seq_t pls
            = { .kind = DP_WFM_SEQ_LITERAL, .bits = payload, .len = n_bits };
        const dp_wfm_seq_t  sys = { .kind = DP_WFM_SEQ_LITERAL,
                                    .bits = syncw,
                                    .len  = CASES[c].n_sync };
        const dp_wfm_seq_t  prs = { .kind = DP_WFM_SEQ_LITERAL,
                                    .bits = pre,
                                    .len  = CASES[c].n_pre };
        const coded_t       cc  = { .asm_    = CASES[c].asm_,
                                    .pre     = CASES[c].n_pre ? &prs : NULL,
                                    .reps    = CASES[c].reps,
                                    .sync    = CASES[c].n_sync ? &sys : NULL,
                                    .payload = &pls,
                                    .crc     = CASES[c].crc,
                                    .rs      = (unsigned)CASES[c].rs,
                                    .rand    = (unsigned)CASES[c].rand,
                                    .ilv     = CASES[c].ilv,
                                    .unit    = CASES[c].unit,
                                    .conv    = CASES[c].conv };
        dp_wfm_frame_desc_t d;
        DP_REQUIRE_MSG (coded_frame (&cc, &d) == 0, CASES[c].what);
        /* A source carries it, and has nothing to say against it. */
        const dp_wfm_source_t src = { .type       = DP_WFM_SYNTH_BITS,
                                      .snr        = 100.0,
                                      .sps        = 1,
                                      .pn_length  = 7,
                                      .modulation = 1,
                                      .data       = pls,
                                      .frame      = &d };
        DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) == NULL,
                        CASES[c].what);

        const unsigned want_stages
            = (unsigned)(!!CASES[c].crc + !!CASES[c].rs + !!CASES[c].rand
                         + !!CASES[c].ilv + !!CASES[c].conv);
        DP_CHECK_MSG (d.n_stages == want_stages, CASES[c].what);
        for (unsigned i = 0; i < d.n_stages; i++)
          DP_CHECK_MSG (d.stage[i].n_fields > 0,
                        "every stage in the list covers something");

        dp_wfm_frame_desc_layout_t la;
        DP_REQUIRE (dp_wfm_frame_desc_layout (&d, &la) == 0);
        uint8_t *got = (uint8_t *)malloc (la.out_bits);
        DP_REQUIRE (got != NULL);
        dp_wfm_frame_ops_t ops;
        dp_ccsds_tm_frame_ops (&ops, NULL);
        const size_t ng
            = dp_wfm_frame_assemble_data (&d, &ops, payload, got, la.out_bits);

        /* The oracle. Sized for the largest case: marker, preamble reps,
           sync and a 255-octet codeblock, doubled by the inner code. */
        enum
        {
          CAP = 2 * (32 + 8 * 4 + 13 + 255 * 8 * 2)
        };
        static uint8_t data[CAP], wire[CAP], want[CAP], oct[CAP / 8];
        size_t         nd = n_bits;
        memcpy (data, payload, nd);
        if (CASES[c].crc)
          {
            const uint16_t crc = dp_crc16_ccitt (data, nd);
            for (size_t i = 0; i < DP_WFM_FRAME_CRC_BITS; i++)
              data[nd++] = (uint8_t)((crc >> (15 - i)) & 1u); /* MSB-first */
          }
        if (CASES[c].rs)
          {
            DP_REQUIRE (nd % 8u == 0);
            for (size_t i = 0; i < nd / 8u; i++)
              {
                uint8_t v = 0;
                for (unsigned b = 0; b < 8u; b++)
                  v = (uint8_t)((unsigned)(v << 1u) | data[i * 8u + b]);
                oct[i] = v;
              }
            const dp_ccsds_tm_frame_cfg_t outer
                = { .rs_depth = (unsigned)CASES[c].rs };
            nd = dp_test_cadu (&outer, NULL, oct, nd / 8u, data, CAP);
            DP_REQUIRE_MSG (nd > 0, CASES[c].what);
          }
        /* The randomiser by its own kernel: 1 is 10.4.1's generator and 2
           is 10.4.2's. */
        if (CASES[c].rand)
          dp_ccsds_tm_randomise_with (CASES[c].rand == 2
                                          ? &dp_CCSDS_TM_RAND_LEGACY
                                          : &dp_CCSDS_TM_RAND,
                                      data, nd);
        if (CASES[c].ilv)
          {
            const size_t per = (size_t)CASES[c].ilv * CASES[c].unit;
            DP_REQUIRE (nd % per == 0);
            dp_interleave_u8 (data, wire, CASES[c].ilv, nd / per,
                              CASES[c].unit);
            memcpy (data, wire, nd);
          }

        size_t nw = 0;
        if (CASES[c].asm_)
          {
            dp_ccsds_tm_asm_bits (wire);
            nw = DP_CCSDS_TM_ASM_BITS;
          }
        for (size_t r = 0; r < CASES[c].reps; r++)
          for (size_t i = 0; i < CASES[c].n_pre; i++)
            wire[nw++] = pre[i];
        for (size_t i = 0; i < CASES[c].n_sync; i++)
          wire[nw++] = syncw[i];
        memcpy (wire + nw, data, nd);
        nw += nd;

        const uint8_t *expect = wire;
        size_t         ne     = nw;
        if (CASES[c].conv)
          {
            /* The inner code alone: no outer code makes the frame the
               block, so what it codes is exactly the wire above. */
            DP_REQUIRE (nw % 8u == 0);
            for (size_t i = 0; i < nw / 8u; i++)
              {
                uint8_t v = 0;
                for (unsigned b = 0; b < 8u; b++)
                  v = (uint8_t)((unsigned)(v << 1u) | wire[i * 8u + b]);
                oct[i] = v;
              }
            const dp_ccsds_tm_frame_cfg_t inner = { .convolutional = 1 };
            ne     = dp_test_cadu (&inner, NULL, oct, nw / 8u, want, CAP);
            expect = want;
          }

        DP_REQUIRE_MSG (ng == ne && ng > 0, CASES[c].what);
        DP_CHECK_MSG (la.out_bits == ne,
                      "the layout predicts the length the frame assembles to");
        DP_CHECK_MSG (memcmp (got, expect, ng) == 0, CASES[c].what);

        /* And the SOURCE puts exactly that on the wire -- the carried
           description is what its synth plays, stage kernels and all. */
        uint8_t *wire_b = (uint8_t *)malloc (ng);
        DP_REQUIRE (wire_b != NULL);
        DP_CHECK_MSG (wire_bits (&src, wire_b, ng) == ng
                          && memcmp (wire_b, got, ng) == 0,
                      CASES[c].what);
        free (wire_b);
        free (got);
      }
  }

  /* ── a GENERATED sync reaches the wire THROUGH THE SOURCE ─────────────
   *
   * gh-762 step 2. `dp_wfm_seq_t` has had four kinds all along and the frame
   * layer materialises every one of them, but no caller could spell
   * anything but LITERAL: the source's frame builder rebuilt each field as
   * a fresh literal, so a source's kind was discarded one call before the
   * descriptor could see it. The source now carries `dp_wfm_seq_t` (step 1)
   * and the bridge passes it through, which is the whole change.
   *
   * The truth is `dp_pn_generate` over the same three numbers -- an EXTERNAL
   * one. A round trip through the frame would agree with itself perfectly
   * while regenerating the wrong sequence, which is exactly the shape that
   * let a Gold field sit differentially-checked and wrong.
   */
  {
    static uint8_t pay[64];
    for (size_t i = 0; i < sizeof pay; i++)
      pay[i] = (uint8_t)((i * 5u + 1u) & 1u);

    dp_wfm_source_t src;
    memset (&src, 0, sizeof src);
    src.type      = DP_WFM_SYNTH_BITS;
    src.sps       = 2;
    src.data.bits = pay;
    src.data.len  = sizeof pay;
    /* The sync word is a field of the frame description, here a GENERATED
       one: one period of a 5-bit register. */
    dp_wfm_seq_t sync_pn = { 0 };
    sync_pn.kind         = DP_WFM_SEQ_PN;
    sync_pn.len          = 31u;
    sync_pn.reg_bits     = 5u;
    sync_pn.seed         = 3u;
    dp_wfm_frame_desc_t fd;
    DP_REQUIRE (dp_wfm_source_common_frame (&src, &sync_pn, 0, &fd) == 0);
    src.frame = &fd;

    /* A generated sequence has NO array, so a frame tested on the pointer
       read this as unframed and emitted the payload bare. */
    DP_REQUIRE_MSG (dp_wfm_source_has_frame (&src),
                    "a PN sync frames a source -- the test is on length, "
                    "not on an array a generated kind never has");
    DP_REQUIRE_MSG (dp_wfm_source_frame_error (&src) == NULL,
                    "and it is a buildable shape");

    /* Read off the WIRE: the frame is [sync | payload] (no preamble, no
       CRC), so the sync word is the first 31 bits the source emits. */
    static uint8_t got[31 + 64];
    DP_REQUIRE_MSG (wire_bits (&src, got, sizeof got) == sizeof got,
                    "the source builds");

    static uint8_t want[31];
    dp_pn_state_t *pn = dp_pn_create (dp_pn_mls_poly (5u), 3u, 5u, 0);
    DP_REQUIRE_MSG (pn != NULL, "dp_pn_create");
    DP_REQUIRE_MSG (dp_pn_generate (pn, 31u, want, 31u) == 31u,
                    "dp_pn_generate");
    dp_pn_destroy (pn);
    DP_REQUIRE_MSG (
        memcmp (got, want, 31u) == 0,
        "a PN sync field is dp_pn_generate of its own three numbers, on "
        "the wire -- the kind SURVIVED the bridge, which is the whole of "
        "gh-762 step 2");
    DP_REQUIRE_MSG (memcmp (got + 31, pay, sizeof pay) == 0,
                    "and the payload follows it");

    /* A literal source still sends a literal, unchanged. Both directions: a
       bridge that stamped PN on everything would pass the assertion above
       and break every existing caller. */
    static const uint8_t lit[4] = { 1, 0, 0, 1 };
    dp_wfm_source_t      plain  = src;
    const dp_wfm_seq_t   sync_lit
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = lit, .len = sizeof lit };
    dp_wfm_frame_desc_t fd_lit;
    DP_REQUIRE (dp_wfm_source_common_frame (&plain, &sync_lit, 0, &fd_lit)
                == 0);
    plain.frame = &fd_lit;
    uint8_t got2[sizeof lit + 64];
    DP_REQUIRE (wire_bits (&plain, got2, sizeof got2) == sizeof got2);
    DP_REQUIRE_MSG (memcmp (got2, lit, sizeof lit) == 0
                        && memcmp (got2 + sizeof lit, pay, sizeof pay) == 0,
                    "a literal sync is still the caller's literal bits");
  }

  /* ── a GENERATED sequence SURVIVES --record → --from-file ─────────────
   *
   * gh-762 step 3. `add_bit_string` writes nothing when there are no bits,
   * and a generated sequence has none by definition -- so before this a PN
   * sync VANISHED from the record and `--from-file` rebuilt an unframed
   * waveform at exit 0. That is the same silent-unframed shape
   * `add_frame_fields`'s own comment warns about for the type gate, and it
   * is worse here: the whole reason to carry (poly, seed, reg_bits) instead
   * of a million-symbol array is that the METADATA reproduces the capture.
   *
   * Asserted on the assembled BITS, not on the struct: a record that merely
   * looked alike would prove nothing about the waveform it rebuilds.
   */
  {
    static uint8_t pay[64];
    for (size_t i = 0; i < sizeof pay; i++)
      pay[i] = (uint8_t)((i * 3u + 1u) & 1u);

    dp_wfm_source_t src;
    memset (&src, 0, sizeof src);
    src.type             = DP_WFM_SYNTH_BITS;
    src.sps              = 2;
    src.data.bits        = pay;
    src.data.len         = sizeof pay;
    dp_wfm_seq_t sync_pn = { 0 };
    sync_pn.kind         = DP_WFM_SEQ_PN;
    sync_pn.len          = 31u;
    sync_pn.reg_bits     = 5u;
    sync_pn.seed         = 3u;
    sync_pn.poly         = 0u; /* derive the maximal-length polynomial */
    dp_wfm_frame_desc_t fd;
    DP_REQUIRE (dp_wfm_source_common_frame (&src, &sync_pn, 0, &fd) == 0);
    src.frame = &fd;

    dp_wfm_segment_t seg
        = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 256 };
    char *js = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
    DP_REQUIRE_MSG (js, "to_json");
    DP_REQUIRE_MSG (strstr (js, "\"pn:31:5:0x3\""),
                    "a generated sync is RECORDED as its Field text -- it "
                    "has no bit string, so the numbers ARE the record");
    DP_REQUIRE_MSG (!strstr (js, "\"sync_gen\""),
                    "under ONE key: the retired sync_gen is never written");
    DP_REQUIRE_MSG (!strstr (js, "\"kind\""),
                    "and no parameter object beside it -- the text is the "
                    "whole of the field");

    dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (js);
    DP_REQUIRE_MSG (jc, "from_json");

    /* The bits the RELOADED source puts on the wire must equal
       dp_pn_generate -- an EXTERNAL truth, so a record that round-tripped
       its own mistake perfectly would still fail. The frame is
       [sync | payload], so the sync word leads. */
    size_t                  jn = 0;
    const dp_wfm_segment_t *js_seg
        = dp_wfm_compose_segments (jc, &jn, NULL, NULL);
    DP_REQUIRE (jn == 1 && js_seg[0].n_sources == 1);
    static uint8_t got[31 + 64];
    DP_REQUIRE_MSG (wire_bits (&js_seg[0].sources[0], got, sizeof got)
                        == sizeof got,
                    "the reloaded source builds");

    static uint8_t want[31];
    dp_pn_state_t *pn = dp_pn_create (dp_pn_mls_poly (5u), 3u, 5u, 0);
    DP_REQUIRE (pn != NULL);
    DP_REQUIRE (dp_pn_generate (pn, 31u, want, 31u) == 31u);
    dp_pn_destroy (pn);
    DP_REQUIRE_MSG (
        memcmp (got, want, 31u) == 0,
        "the recorded PN sync is dp_pn_generate of its own numbers");

    dp_wfm_compose_destroy (jc);
    free (js);

    /* GOLD and DOTTED through the same round trip, and a DSSS source's
       spreading code, so every branch of the codec is driven by a test
       rather than by one kind standing in for three. The Gold taps are the
       header's own worked example, and the check is again EXTERNAL --
       dp_gold_generate of the same five numbers. */
    {
      dp_wfm_source_t g;
      memset (&g, 0, sizeof g);
      g.type                 = DP_WFM_SYNTH_DSSS;
      g.sps                  = 2;
      g.data.bits            = pay;
      g.data.len             = 8;
      g.acq_reps             = 2;
      g.acq_code.kind        = DP_WFM_SEQ_DOTTED;
      g.acq_code.len         = 8u;
      g.data_code.kind       = DP_WFM_SEQ_PN;
      g.data_code.len        = 7u;
      g.data_code.reg_bits   = 3u;
      g.data_code.seed       = 1u;
      dp_wfm_seq_t sync_gold = { 0 };
      sync_gold.kind         = DP_WFM_SEQ_GOLD;
      sync_gold.len          = 16u;
      sync_gold.reg_bits     = DP_CCSDS_415_GOLD_STAGES;
      sync_gold.taps_a       = DP_CCSDS_415_GOLD_TAPS_A;
      sync_gold.seed_a       = DP_CCSDS_415_GOLD_SEED_A_TEST;
      sync_gold.taps_b       = DP_CCSDS_415_GOLD_TAPS_B;
      sync_gold.seed_b       = DP_CCSDS_415_GOLD_SEED_B;
      dp_wfm_frame_desc_t gfd;
      DP_REQUIRE (dp_wfm_source_common_frame (&g, &sync_gold, 0, &gfd) == 0);
      g.frame = &gfd;

      dp_wfm_segment_t gseg
          = { .sources = &g, .n_sources = 1, .fs = 1e6, .num_samples = 512 };
      char *gjs = dp_wfm_spec_to_json (&gseg, 1, 0, 0, 0, 0.0);
      DP_REQUIRE_MSG (gjs, "gold/dotted to_json");
      DP_REQUIRE_MSG (strstr (gjs, "\"dotted:8*2\"")
                          && strstr (gjs, "\"pn:7:3:0x1\"")
                          && strstr (gjs, "\"gold:16:10:"),
                      "all three sequences record their Field text, the "
                      "preamble's repetitions as its *REPS");
      DP_REQUIRE_MSG (strstr (gjs, "0x3a6:0x15e:0x237:0x49"),
                      "a Gold tap mask is recorded as HEX -- a uint64 does "
                      "not survive a JSON number, and text does");

      dp_wfm_compose_state_t *gc = dp_wfm_compose_from_json (gjs);
      DP_REQUIRE_MSG (gc, "gold/dotted from_json");

      /* The Gold sync's bits, against dp_gold_generate of the same numbers,
         from the RELOADED source. A burst's frame is the description the
         record carries (the preamble is outside it, unspread), so that
         description -- read back from the record -- is what is spread. */
      size_t                  gn = 0;
      const dp_wfm_segment_t *gseg2
          = dp_wfm_compose_segments (gc, &gn, NULL, NULL);
      DP_REQUIRE (gn == 1 && gseg2[0].n_sources == 1);
      const dp_wfm_source_t *gr = &gseg2[0].sources[0];
      DP_REQUIRE_MSG (gr->frame, "the record carries the frame description");
      dp_wfm_frame_desc_t gd = *gr->frame;
      const int           gi = dp_wfm_frame_field_index (&gd, "sync");
      DP_REQUIRE (gi >= 0);
      dp_wfm_frame_desc_layout_t gl;
      DP_REQUIRE (dp_wfm_frame_desc_layout (&gd, &gl) == 0);
      static uint8_t gbits[4096];
      DP_REQUIRE (dp_wfm_frame_assemble_data (&gd, NULL, gr->data.bits, gbits,
                                              sizeof gbits)
                  == gl.out_bits);
      static uint8_t   gwant[16];
      dp_gold_state_t *gs = dp_gold_create (
          DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
          DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
          DP_CCSDS_415_GOLD_STAGES);
      DP_REQUIRE (gs != NULL);
      DP_REQUIRE (dp_gold_generate (gs, 16u, gwant, 16u) == 16u);
      dp_gold_destroy (gs);
      DP_REQUIRE_MSG (memcmp (gbits + gl.field_off[gi], gwant, 16u) == 0,
                      "a recorded Gold sync IS dp_gold_generate of its own "
                      "five numbers");
      dp_wfm_compose_destroy (gc);
      free (gjs);
    }

    /* Refusals. Each of these BUILDS a waveform if ignored rather than
       refused, and it is not the recorded one -- which is the one failure a
       record exists to prevent. */
#define BITS_SCENE(EXTRA)                                                     \
  "{\"segments\":[{\"fs\":1e6,\"type\":\"bits\","                             \
  "\"data\":\"0101\"," EXTRA "}]}"
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (BITS_SCENE ("\"acq_code\":\"martian:8\"")),
        "an unknown kind is refused, not silently dropped -- a newer writer's "
        "record must not load as a different waveform");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (BITS_SCENE (
            "\"sync\":\"0110\",\"sync_gen\":{\"kind\":\"pn\",\"len\":8,"
            "\"reg_bits\":3}")),
        "a retired sync_gen beside the Field is refused, not merged");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (BITS_SCENE ("\"acq_code\":\"pn:8:0\"")),
        "a PN with no register width is refused");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (BITS_SCENE ("\"acq_code\":5")),
        "a Field that is not text is refused -- a number there is a writer "
        "this reader does not understand");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (BITS_SCENE ("\"acq_code\":\"pn:0:5\"")),
        "a generator of no length is refused -- length is the one parameter "
        "no default can supply");
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (
            BITS_SCENE ("\"acq_code\":\"gold:8:65:1:1:1:1\"")),
        "a Gold register wider than the 64 bits dp_gold_create() holds is "
        "refused, not silently masked down");
    /* The coding sugar is retired, each key refused with what replaced it:
       a coded frame is a "frame" description. Loading any of them as though
       it were absent would build an UNCODED waveform from a coded record. */
    {
      static const char *const coding[]
          = { "\"rs_depth\":1",   "\"randomise\":\"ccsds\"",
              "\"asm\":true",     "\"conv\":true",
              "\"interleave\":4", "\"interleave_unit\":8" };
      for (size_t k = 0; k < sizeof coding / sizeof *coding; k++)
        {
          char scene[256];
          (void)snprintf (scene, sizeof scene,
                          "{\"segments\":[{\"fs\":1e6,"
                          "\"type\":\"bits\",\"data\":\"0101\",%s}]}",
                          coding[k]);
          const char             *why = NULL;
          dp_wfm_compose_state_t *rc
              = dp_wfm_compose_from_json_why (scene, &why);
          DP_CHECK_MSG (rc == NULL && why && strstr (why, "retired")
                            && strstr (why, "\"frame\""),
                        "a retired coding key is refused, naming \"frame\"");
          dp_wfm_compose_destroy (rc);
        }
    }
#undef BITS_SCENE
    DP_REQUIRE_MSG (
        !dp_wfm_compose_from_json (
            "{\"segments\":[{\"fs\":1e6,\"num_samples\":16,\"type\":\"dsss\","
            "\"data_code\":\"martian:8\"}]}"),
        "a malformed data_code is refused on the dsss source too -- the "
        "spread half reads its Fields through the same parser");
  }

  /* ── the chip path MATERIALISES a generated code ─────────────────
   *
   * The DSSS chip builders take raw arrays, never a description, so a
   * generated `data_code`/`acq_code` -- whose parameters ARE the code, with
   * `bits == NULL` -- has to be expanded before it reaches them. Read through
   * as a pointer it dereferenced NULL; refused on the pointer it became "no
   * code at all". Both are asserted on the STANDALONE face, because that is
   * the one a `--from-file` record restores through. */
  {
    static const uint8_t dcode4[4] = { 0, 1, 1, 0 };
    static const uint8_t sync2[2]  = { 1, 0 };
    static uint8_t       pay5[5]   = { 1, 0, 0, 1, 1 };

    /* CONTINUOUS, spread by a generated PN. This is exactly the shape a
       recorded `data_code_gen` restores to. */
    dp_wfm_source_t cgen
        = { .type        = DP_WFM_SYNTH_DSSS,
            .snr         = 40.0,
            .snr_mode    = 1,
            .seed        = 7,
            .sps         = 2,
            .pn_length   = 7,
            .symbol_rate = 1e4,
            .data_code = { .kind = DP_WFM_SEQ_PN, .len = 31, .reg_bits = 5 } };
    dp_wfm_synth_state_t *cs = dp_wfm_source_to_synth (&cgen, 1e6);
    DP_REQUIRE_MSG (cs,
                    "a continuous stream spread by a GENERATED code builds -- "
                    "a generated code carries no array, so a pointer test "
                    "refused every recorded data_code_gen on this face");
    dp_wfm_synth_destroy (cs);

    /* A burst with NO acquisition preamble. The expansion still runs over the
       absent field and must yield nothing rather than invent one. */
    dp_wfm_source_t    nopre = { .type      = DP_WFM_SYNTH_DSSS,
                                 .snr       = 40.0,
                                 .snr_mode  = 1,
                                 .seed      = 7,
                                 .sps       = 2,
                                 .pn_length = 7,
                                 .data_code = { .bits = dcode4, .len = 4 },
                                 .data.bits = pay5,
                                 .data.len  = 5 };
    const dp_wfm_seq_t nsync
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync2, .len = 2 };
    dp_wfm_frame_desc_t nfd;
    DP_REQUIRE (dp_wfm_source_common_frame (&nopre, &nsync, 1, &nfd) == 0);
    nopre.frame              = &nfd;
    dp_wfm_synth_state_t *ns = dp_wfm_source_to_synth (&nopre, 1e6);
    DP_REQUIRE_MSG (ns, "a burst with a sync word and no preamble is a burst");
    dp_wfm_synth_destroy (ns);

    /* A code that is DECLARED and unbuildable -- a length with no array -- is
       refused on BOTH chip paths. Spreading whatever the fresh buffer held
       would produce a capture no receiver can be scored against. */
    dp_wfm_source_t cbad = cgen;
    cbad.data_code = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .len = 8 };
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&cbad, 1e6),
                    "a continuous spreading code with a length and no bits is "
                    "refused");

    dp_wfm_source_t bbad = nopre;
    bbad.acq_code = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .len = 8 };
    bbad.acq_reps = 3;
    DP_REQUIRE_MSG (!dp_wfm_source_to_synth (&bbad, 1e6),
                    "a burst preamble with a length and no bits is refused");
  }

  /* ── clock Doppler (gh-942) ───────────────────────────────────────────
   *
   * The regression that matters is BLOCK SIZE, not the split point. A
   * Doppler channel is a resampler: it consumes ~n*(1+d) inputs per n
   * outputs, so the composer's "pull k, get k" only holds because the
   * renderer keeps a holdover. Get that wrong and the output depends on how
   * the caller happened to chunk its reads -- which #939 shows a
   * split-resume test does NOT catch, because both halves can fit inside
   * one internal block and never exercise the boundary at all.
   *
   * So: render the same scene through a range of block sizes, including
   * ones that are not divisors of the feed, and require every one to be
   * bit-identical to a single-call render.
   */
  {
    dp_wfm_source_t  src = { .type       = DP_WFM_SYNTH_TONE,
                             .freq       = 1e5,
                             .snr        = 40.0,
                             .seed       = 7,
                             .doppler    = 25.0, /* ppm */
                             .carrier_hz = 2.5e9 };
    dp_wfm_segment_t seg
        = { .sources = &src, .n_sources = 1, .fs = 1e6, .num_samples = 20000 };

    enum
    {
      N = 20000
    };
    static float _Complex ref[N], got[N];

    dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
    DP_REQUIRE_MSG (c, "a doppler source composes");
    size_t nref = 0;
    for (size_t n; (n = dp_wfm_compose_execute (c, ref + nref, N - nref)) > 0;)
      nref += n;
    dp_wfm_compose_destroy (c);
    DP_REQUIRE_MSG (nref == N, "doppler scene still yields its full on-time");

    /* Deliberately awkward sizes: 1 exercises the holdover every sample,
       4096 is exactly the internal feed, and 4095/4097 straddle it. */
    static const size_t blocks[] = { 1, 3, 511, 1000, 4095, 4096, 4097, 9973 };
    for (size_t bi = 0; bi < sizeof blocks / sizeof *blocks; bi++)
      {
        size_t b = blocks[bi];
        c        = dp_wfm_compose_create (&seg, 1, 0, 0);
        DP_REQUIRE (c);
        size_t ngot = 0;
        for (size_t n; ngot < N;)
          {
            size_t want = (N - ngot < b) ? N - ngot : b;
            n           = dp_wfm_compose_execute (c, got + ngot, want);
            if (n == 0)
              break;
            ngot += n;
          }
        dp_wfm_compose_destroy (c);
        DP_REQUIRE_MSG (ngot == nref,
                        "a doppler render's LENGTH is block-size invariant");
        DP_REQUIRE_MSG (memcmp (ref, got, nref * sizeof *ref) == 0,
                        "a doppler render is bit-identical at every block "
                        "size -- the holdover, not the chunking, decides it");
      }

    /* The channel must actually be doing something, or the invariance above
       is the invariance of a no-op. 25 ppm over 20000 samples at 1 MHz is
       half a sample of dilation and a 62.5 kHz carrier term, so the same
       scene without Doppler must differ. */
    dp_wfm_source_t plain = src;
    plain.doppler         = 0.0;
    plain.carrier_hz      = 0.0;
    dp_wfm_segment_t pseg = seg;
    pseg.sources          = &plain;
    c                     = dp_wfm_compose_create (&pseg, 1, 0, 0);
    DP_REQUIRE (c);
    size_t npl = 0;
    for (size_t n; (n = dp_wfm_compose_execute (c, got + npl, N - npl)) > 0;)
      npl += n;
    dp_wfm_compose_destroy (c);
    DP_REQUIRE_MSG (memcmp (ref, got, nref * sizeof *ref) != 0,
                    "doppler changes the waveform (else the block-size "
                    "invariance above proves nothing)");
  }

  /* ── a PERSIST pass keeps moving through the gap ──────────────────────
   *
   * An emitter does not stop moving because its burst ended, so the channel
   * runs over the off-time too -- on the noise floor, which is what a gap
   * carries. The observable consequence is that a LONGER gap leaves the pass
   * further along by the time the next burst starts.
   *
   * Two renders of the same two-burst scene differing ONLY in gap length,
   * compared over the second burst. If the channel were skipped over gaps
   * (or reset per instance), the second burst would be identical in both and
   * this would fail -- which is exactly what makes it a test of the
   * behaviour rather than of the plumbing.
   *
   * The source is CLEAN, so gaps are exact zeros and the synth's AWGN stream
   * cannot itself carry the gap-length difference into burst 2. The synths
   * are torn down per instance, so burst 2's signal is otherwise identical
   * between the two renders: the channel is the only thing that can differ.
   */
  {
    enum
    {
      B    = 4000, /* burst   */
      G1   = 1000, /* short gap */
      G2   = 9000, /* long gap  */
      CAP2 = 2 * (B + G2)
    };
    static float _Complex a[CAP2], b[CAP2];

    dp_wfm_source_t src = { .type             = DP_WFM_SYNTH_TONE,
                            .freq             = 5e4,
                            .snr              = DP_WFM_SYNTH_SNR_CLEAN,
                            .seed             = 11,
                            .doppler          = 5.0,   /* ppm   */
                            .doppler_rate     = 200.0, /* ppm/s */
                            .carrier_hz       = 2.0e9,
                            .doppler_lifetime = DP_WFM_DOPPLER_PERSIST };

    size_t          got[2];
    float _Complex *bufs[2] = { a, b };
    const size_t    gaps[2] = { G1, G2 };
    for (int g = 0; g < 2; g++)
      {
        dp_wfm_segment_t        seg = { .sources     = &src,
                                        .n_sources   = 1,
                                        .fs          = 1e6,
                                        .num_samples = B,
                                        .off_samples = gaps[g],
                                        .repeats     = 2 };
        dp_wfm_compose_state_t *c   = dp_wfm_compose_create (&seg, 1, 0, 0);
        DP_REQUIRE_MSG (c, "a persisting-doppler scene composes");
        size_t nn = 0;
        for (size_t n;
             (n = dp_wfm_compose_execute (c, bufs[g] + nn, CAP2 - nn)) > 0;)
          nn += n;
        dp_wfm_compose_destroy (c);
        got[g] = nn;
      }

    /* Burst 1 starts at 0 in both and has seen no gap yet: identical. */
    DP_REQUIRE_MSG (memcmp (a, b, B * sizeof *a) == 0,
                    "the FIRST burst is unaffected by what follows it");
    /* Burst 2 starts after the gap in each render. */
    DP_REQUIRE_MSG (got[0] >= (size_t)(B + G1 + B)
                        && got[1] >= (size_t)(B + G2 + B),
                    "both renders reached their second burst");
    DP_REQUIRE_MSG (memcmp (a + B + G1, b + B + G2, B * sizeof *a) != 0,
                    "a longer gap leaves the pass further along -- the "
                    "channel runs on the noise floor while the burst is "
                    "absent, so doppler_rate is per SECOND, not per unit "
                    "of on-time");

    /* And the LIMIT of that, pinned so the header's claim stays true: the
       channel is keyed by (segment, source), because a position is the only
       source identity the composer has. Two SEGMENTS declaring the same
       parameters are therefore two passes, not one continued -- each starts
       at its own t=0, so segment 1's burst matches segment 0's rather than
       carrying on from it. Sharing across segments needs a declared source
       id that the scene format does not have (gh-942). */
    dp_wfm_source_t two_src = src;
    two_src.doppler_rate    = 0.0; /* offset only: a pass that has not moved */
    dp_wfm_segment_t two[2] = {
      { .sources = &two_src, .n_sources = 1, .fs = 1e6, .num_samples = B },
      { .sources = &two_src, .n_sources = 1, .fs = 1e6, .num_samples = B }
    };
    dp_wfm_compose_state_t *c2 = dp_wfm_compose_create (two, 2, 0, 0);
    DP_REQUIRE_MSG (c2, "a two-segment persisting scene composes");
    size_t n2 = 0;
    for (size_t n; (n = dp_wfm_compose_execute (c2, a + n2, CAP2 - n2)) > 0;)
      n2 += n;
    dp_wfm_compose_destroy (c2);
    DP_REQUIRE_MSG (n2 == 2 * B, "both segments rendered");
    DP_REQUIRE_MSG (memcmp (a, a + B, B * sizeof *a) == 0,
                    "each SEGMENT gets its own pass: identical declarations "
                    "render identically, because the key is (segment, "
                    "source) and there is no cross-segment source id");
  }

  /* ── a RANGED doppler draws per instance, and replays ─────────────────
   *
   * `doppler`/`doppler_rate` join freq/snr/level/f_end as [lo, hi] fields,
   * which is the main testing path the capability is for: sweeping a
   * receiver over a span of geometries without writing a scene per point.
   * Two properties, and the second is the one that makes a recorded sweep
   * reproducible:
   *
   *   - instances DIFFER (the draw actually varies), and
   *   - a second identical render REPLAYS them exactly (the draw hashes its
   *     key rather than consuming RNG state).
   */
  {
    enum
    {
      B  = 2048,
      R  = 3,
      NT = R * B
    };
    static float _Complex r1[NT], r2[NT];

    /* BOTH ranged fields: doppler_rate draws from its own stream, and
       ranging only the offset would leave that one unexercised. */
    dp_wfm_source_t src
        = { .type            = DP_WFM_SYNTH_TONE,
            .freq            = 1e5,
            .snr             = DP_WFM_SYNTH_SNR_CLEAN,
            .seed            = 3,
            .carrier_hz      = 1.0e9,
            .doppler         = -20.0,
            .doppler_hi      = 20.0,
            .doppler_rate    = -50.0,
            .doppler_rate_hi = 50.0,
            .ranged = DP_WFM_RANGE_DOPPLER | DP_WFM_RANGE_DOPPLER_RATE };
    dp_wfm_segment_t seg = { .sources     = &src,
                             .n_sources   = 1,
                             .fs          = 1e6,
                             .num_samples = B,
                             .repeats     = R };

    float _Complex *outs[2] = { r1, r2 };
    for (int pass = 0; pass < 2; pass++)
      {
        dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
        DP_REQUIRE_MSG (c, "a ranged-doppler scene composes");
        size_t nn = 0;
        for (size_t n;
             (n = dp_wfm_compose_execute (c, outs[pass] + nn, NT - nn)) > 0;)
          nn += n;
        dp_wfm_compose_destroy (c);
        DP_REQUIRE_MSG (nn == NT, "ranged-doppler scene yields every burst");
      }

    DP_REQUIRE_MSG (memcmp (r1, r2, NT * sizeof *r1) == 0,
                    "a ranged doppler REPLAYS: the draw hashes its key, so a "
                    "recorded sweep reproduces byte-for-byte");
    DP_REQUIRE_MSG (memcmp (r1, r1 + B, B * sizeof *r1) != 0,
                    "consecutive instances draw DIFFERENT doppler (else the "
                    "replay above is the replay of a constant)");
  }

  /* ── the JSON face carries Doppler (gh-942) ───────────────────────────
   *
   * Not "the keys appear" -- what a face is for is that a scene written
   * through it RENDERS the same. So each case round-trips a spec and
   * compares the two composes sample-for-sample: a key emitted but not
   * read, read into the wrong field, or silently dropped, all land as a
   * difference here rather than as a passing string match.
   *
   * The persist case is what pins `doppler_lifetime` specifically: with the
   * lifetime lost in the round trip the reparsed scene renders PER_INSTANCE,
   * which restarts the geometry at the second burst and cannot match.
   */
  {
    struct
    {
      const char     *what;
      dp_wfm_source_t src;
      size_t          repeats;
      size_t          off;
    } cases[] = {
      { "scalar doppler",
        { .type       = DP_WFM_SYNTH_TONE,
          .freq       = 1e5,
          .snr        = DP_WFM_SYNTH_SNR_CLEAN,
          .seed       = 7,
          .doppler    = 25.0,
          .carrier_hz = 2.5e9 },
        1,
        0 },
      { "doppler_rate with no offset",
        { .type         = DP_WFM_SYNTH_TONE,
          .freq         = 5e4,
          .snr          = DP_WFM_SYNTH_SNR_CLEAN,
          .seed         = 9,
          .doppler_rate = 150.0,
          .carrier_hz   = 1.2e9 },
        1,
        0 },
      { "ranged doppler over repeats",
        { .type            = DP_WFM_SYNTH_TONE,
          .freq            = 5e4,
          .snr             = DP_WFM_SYNTH_SNR_CLEAN,
          .seed            = 11,
          .doppler         = -20.0,
          .doppler_hi      = 20.0,
          .doppler_rate    = -50.0,
          .doppler_rate_hi = 50.0,
          .carrier_hz      = 2.0e9,
          .ranged = DP_WFM_RANGE_DOPPLER | DP_WFM_RANGE_DOPPLER_RATE },
        3,
        500 },
      { "persist across a gap",
        { .type             = DP_WFM_SYNTH_TONE,
          .freq             = 5e4,
          .snr              = DP_WFM_SYNTH_SNR_CLEAN,
          .seed             = 13,
          .doppler          = 5.0,
          .doppler_rate     = 200.0,
          .carrier_hz       = 2.0e9,
          .doppler_lifetime = DP_WFM_DOPPLER_PERSIST },
        2,
        1500 },
      /* carrier_hz alone: no channel is built, so this pins that the key
         round-trips WITHOUT quietly turning into a warp. */
      { "carrier_hz with no doppler",
        { .type       = DP_WFM_SYNTH_TONE,
          .freq       = 5e4,
          .snr        = DP_WFM_SYNTH_SNR_CLEAN,
          .seed       = 17,
          .carrier_hz = 2.0e9 },
        1,
        0 },
    };

    enum
    {
      JN = 6000
    };
    static float _Complex ja[JN], jb[JN];

    for (size_t ci = 0; ci < sizeof cases / sizeof *cases; ci++)
      {
        dp_wfm_segment_t seg = { .sources     = &cases[ci].src,
                                 .n_sources   = 1,
                                 .fs          = 1e6,
                                 .num_samples = 1200,
                                 .off_samples = cases[ci].off,
                                 .repeats     = cases[ci].repeats };
        char            *js  = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
        DP_REQUIRE_MSG (js, "doppler spec serialises");

        dp_wfm_compose_state_t *c0 = dp_wfm_compose_create (&seg, 1, 0, 0);
        dp_wfm_compose_state_t *c1 = dp_wfm_compose_from_json (js);
        DP_REQUIRE_MSG (c0 && c1, "doppler spec reparses");

        size_t n0 = 0, n1 = 0;
        for (size_t n;
             (n = dp_wfm_compose_execute (c0, ja + n0, JN - n0)) > 0;)
          n0 += n;
        for (size_t n;
             (n = dp_wfm_compose_execute (c1, jb + n1, JN - n1)) > 0;)
          n1 += n;
        dp_wfm_compose_destroy (c0);
        dp_wfm_compose_destroy (c1);

        DP_REQUIRE_MSG (n0 == n1 && n0 > 0, cases[ci].what);
        DP_REQUIRE_MSG (memcmp (ja, jb, n0 * sizeof *ja) == 0,
                        "a doppler scene renders identically through JSON");
        free (js);
      }

    /* A ranged field records its SPAN, not one instance's draw: a spec
       answers "what does this permit", and freezing a draw into it would
       make --from-file replay one instance of a sweep instead of the sweep.
       (dp_wfm_compose_draws() answers the other question -- see below.) */
    {
      dp_wfm_source_t  r = { .type       = DP_WFM_SYNTH_TONE,
                             .snr        = DP_WFM_SYNTH_SNR_CLEAN,
                             .doppler    = -20.0,
                             .doppler_hi = 20.0,
                             .ranged     = DP_WFM_RANGE_DOPPLER };
      dp_wfm_segment_t seg
          = { .sources = &r, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
      char *js = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
      DP_REQUIRE_MSG (js && strstr (js, "\"doppler\":\t[-20, 20]"),
                      "a ranged doppler records its span");
      free (js);
    }

    /* OMITTED at the default, exactly as level and background are: a scene
       that asks for no Doppler must serialise byte-for-byte as it did before
       these keys existed, or every recorded spec in the world churns. */
    {
      dp_wfm_source_t  q = { .type = DP_WFM_SYNTH_TONE,
                             .snr  = DP_WFM_SYNTH_SNR_CLEAN,
                             .sps  = 8 };
      dp_wfm_segment_t seg
          = { .sources = &q, .n_sources = 1, .fs = 1e6, .num_samples = 64 };
      char *js = dp_wfm_spec_to_json (&seg, 1, 0, 0, 0, 0.0);
      DP_REQUIRE_MSG (js, "clean spec serialises");
      DP_REQUIRE_MSG (!strstr (js, "doppler") && !strstr (js, "carrier_hz"),
                      "a scene with no Doppler emits no Doppler keys");
      free (js);
      /* And the absent keys read back as no channel at all, not as a warp
         of zero that still resamples. */
      dp_wfm_compose_state_t *c = dp_wfm_compose_from_json (
          "{\"segments\":[{\"type\":\"tone\",\"fs\":1e6,"
          "\"num_samples\":64}]}");
      DP_REQUIRE_MSG (c, "a Doppler-free spec parses");
      dp_wfm_compose_destroy (c);
    }
  }

  /* ── dp_wfm_compose_draws() reports the DRAWN Doppler (gh-942) ────────────
   *
   * The surface exists so "what is rendered and what is reported cannot
   * disagree" (doppler#1086: the sidecar read timing from a replay and
   * VALUES from the source struct, so a ranged field annotated every
   * instance with its `lo`, measured up to 6.0 dB out). Doppler is drawn
   * like freq/snr/level/f_end, so it has to be reported like them.
   */
  {
    dp_wfm_source_t src
        = { .type            = DP_WFM_SYNTH_TONE,
            .snr             = DP_WFM_SYNTH_SNR_CLEAN,
            .seed            = 5,
            .doppler         = 2.0,
            .doppler_hi      = 9.0,
            .doppler_rate    = 0.1,
            .doppler_rate_hi = 0.5,
            .carrier_hz      = 1.5e9,
            .ranged = DP_WFM_RANGE_DOPPLER | DP_WFM_RANGE_DOPPLER_RATE };
    dp_wfm_segment_t seg = { .sources     = &src,
                             .n_sources   = 1,
                             .fs          = 1e6,
                             .num_samples = 256,
                             .repeats     = 3 };
    dp_wfm_draw_t    rows[8];
    DP_REQUIRE_MSG (dp_wfm_compose_draws (&seg, 1, rows, 8) == 3,
                    "one row per instance");
    for (int i = 0; i < 3; i++)
      {
        DP_REQUIRE_MSG (rows[i].doppler >= 2.0 && rows[i].doppler <= 9.0,
                        "the drawn doppler lies inside its declared span");
        DP_REQUIRE_MSG (rows[i].doppler_rate >= 0.1
                            && rows[i].doppler_rate <= 0.5,
                        "the drawn doppler_rate lies inside its span");
      }
    /* The #1086 failure exactly: reporting the struct's `lo` on every row
       is inside the span too, so the span check alone cannot see it. */
    DP_REQUIRE_MSG (rows[0].doppler != rows[1].doppler
                        || rows[1].doppler != rows[2].doppler,
                    "instances report DIFFERENT drawn doppler (reporting the "
                    "spec's lo on every row is what doppler#1086 was)");
    DP_REQUIRE_MSG (rows[0].doppler_rate != rows[1].doppler_rate
                        || rows[1].doppler_rate != rows[2].doppler_rate,
                    "instances report DIFFERENT drawn doppler_rate");

    /* A FIXED doppler passes its scalar through unchanged -- the same
       contract freq/snr have, and what makes the row readable without
       knowing whether the field was ranged. */
    dp_wfm_source_t  f  = { .type    = DP_WFM_SYNTH_TONE,
                            .snr     = DP_WFM_SYNTH_SNR_CLEAN,
                            .doppler = 12.5 };
    dp_wfm_segment_t fg = { .sources     = &f,
                            .n_sources   = 1,
                            .fs          = 1e6,
                            .num_samples = 256,
                            .repeats     = 2 };
    DP_REQUIRE_MSG (dp_wfm_compose_draws (&fg, 1, rows, 8) == 2,
                    "2 fixed rows");
    DP_REQUIRE_MSG (rows[0].doppler == 12.5 && rows[1].doppler == 12.5,
                    "a fixed doppler reports its scalar on every instance");
  }

  /* doppler#1596: a key a scene OMITS takes the manifest's default -- the
     same value the flags and Python give -- not one the JSON reader typed for
     itself. Compared against the generated macros, never against a restated
     number, so this cannot drift with them. */
  {
    const dp_wfm_source_t   ds = DP_WFM_SOURCE_DEFAULTS;
    const dp_wfm_segment_t  dg = DP_WFM_SEGMENT_DEFAULTS;
    dp_wfm_compose_state_t *jc = dp_wfm_compose_from_json (
        "{\"version\":1,\"segments\":[{\"type\":\"pn\",\"fs\":1000}]}");
    DP_REQUIRE_MSG (jc, "a scene that omits every default parses");
    size_t                  jn = 0;
    int                     jr = 0, jct = 0;
    const dp_wfm_segment_t *js = dp_wfm_compose_segments (jc, &jn, &jr, &jct);
    DP_REQUIRE_MSG (js && jn == 1 && js[0].n_sources == 1,
                    "one segment, one source");
    const dp_wfm_source_t *jsrc = &js[0].sources[0];
    /* The default is 0, "derive it" (doppler#1729), and a plain segment
       derives DP_WFM_NUM_SAMPLES_PLAIN -- never an empty one. */
    DP_CHECK_MSG (dg.num_samples == 0
                      && js[0].num_samples == DP_WFM_NUM_SAMPLES_PLAIN,
                  "omitted num_samples is the manifest default, 0, which "
                  "derives the plain on-time, not an empty segment");
    DP_CHECK_MSG (jsrc->seed == ds.seed, "omitted seed is the default");
    DP_CHECK_MSG (jsrc->sps == ds.sps, "omitted sps is the default");
    DP_CHECK_MSG (jsrc->pn_length == ds.pn_length,
                  "omitted pn_length is the default");
    DP_CHECK_MSG (jsrc->snr == ds.snr && jsrc->acq_reps == ds.acq_reps
                      && jsrc->rrc_beta == ds.rrc_beta
                      && jsrc->rrc_span == ds.rrc_span
                      && jsrc->modulation == ds.modulation,
                  "every other omitted default matches the manifest too");
    dp_wfm_compose_destroy (jc);
  }

  if (test_the_create_snr_seam ())
    return 1;
  if (test_the_two_faces_agree ())
    return 1;
  if (test_a_source_carries_the_frame_a_caller_built ())
    return 1;
  if (test_a_carried_frame_survives_the_scene_json ())
    return 1;
  if (test_a_finite_data_source_sets_the_run ())
    return 1;
  if (test_a_data_stream_ends_the_run_on_a_frame ())
    return 1;
  if (test_a_dsss_burst_draws_a_chunk_per_burst ())
    return 1;
  if (test_pacing_set_after_create_sends_idle_frames ())
    return 1;
  if (test_a_record_replays_its_data_by_hash ())
    return 1;
  if (test_continuous_dsss_draws_a_bit_per_symbol ())
    return 1;
  if (test_continuous_dsss_sends_frames ())
    return 1;
  if (test_continuous_dsss_code_only_window ())
    return 1;
  if (test_a_scene_refuses_what_a_stream_cannot_do ())
    return 1;
  if (test_every_data_refusal_names_its_fix ())
    return 1;
  if (test_a_scene_data_file_is_relative_to_the_scene ())
    return 1;
  if (test_a_mixed_rate_scene_reads_one_rate_a_block ())
    return 1;
  if (test_a_stream_ends_on_its_frame_however_it_is_read ())
    return 1;
  if (test_num_samples_derives_or_is_refused ())
    return 1;
  if (test_a_framed_pn_type_sends_its_frame ())
    return 1;
  if (test_frame_from_json_directly ())
    return 1;
  if (test_source_bits_refuse_text ())
    return 1;
  if (test_frame_refuse_text ())
    return 1;
  if (test_frame_count_json ())
    return 1;
  if (test_frame_to_json_copy ())
    return 1;

  printf (
      "test_wfm_compose: OK (total=%zu, json round-trip, level, sum, "
      "resolve, sum-json, headroom, seed_advance, ranged fields, "
      "dsss burst, unspread frame, repeats, doppler block-invariance, "
      "persist-through-gap, ranged doppler, doppler json, doppler draws)\n",
      total);
  /* Reports the DP_CHECK accumulator. Until doppler#1592's pins this file
     asserted only through DP_REQUIRE, so a bare `return 0` was latent; the
     first accumulating check would have been decoration without this. */
  /* ── a record's BYTES are pinned ─────────────────────────────────────
   *
   * The surface rows write a source's and a segment's fields in table order
   * (#853 item 9 changed that order once, by decision). Nothing else pins
   * the bytes: the flag-matrix golden compares parsed JSON, and the replay
   * tests compare a record with its own replay, both blind to order. A
   * stored scene re-recorded should diff clean, so the exact text is held
   * here, over each JSON policy a row can carry: the inline and the sum
   * form, a ranged field (its span), a field written only for one type
   * (f_end/span on a chirp, modulation on bits), the pulse=rrc pair,
   * omitted-at-default (level, doppler, repeats, gap_noise), a bool-free
   * spec. Regenerating this after a deliberate change is one paste. */
  {
    dp_wfm_source_t chirp       = DP_WFM_SOURCE_DEFAULTS;
    chirp.type                  = DP_WFM_SYNTH_CHIRP;
    chirp.freq                  = 0.05;
    chirp.freq_hi               = 0.1;
    chirp.ranged                = DP_WFM_RANGE_FREQ;
    chirp.f_end                 = 0.2;
    chirp.span                  = 256;
    chirp.level                 = -3.0;
    chirp.snr                   = 20.0;
    static const uint8_t pat[8] = { 1, 0, 1, 1, 0, 0, 1, 0 };
    dp_wfm_source_t      bits   = DP_WFM_SOURCE_DEFAULTS;
    bits.type                   = DP_WFM_SYNTH_BITS;
    bits.modulation             = 2;
    bits.sps                    = 4;
    bits.pulse                  = 1;
    bits.data.bits              = pat;
    bits.data.len               = 8;
    dp_wfm_source_t tone        = DP_WFM_SOURCE_DEFAULTS;
    tone.freq                   = 0.125;
    tone.doppler                = 2.5;
    tone.carrier_hz             = 2.2e9;
    dp_wfm_source_t  pair[2]    = { bits, tone };
    dp_wfm_segment_t segs[2]
        = { DP_WFM_SEGMENT_DEFAULTS, DP_WFM_SEGMENT_DEFAULTS };
    segs[0].sources          = &chirp;
    segs[0].n_sources        = 1;
    segs[0].num_samples      = 512;
    segs[1].sources          = pair;
    segs[1].n_sources        = 2;
    segs[1].repeats          = 3;
    segs[1].gap_noise        = 1;
    segs[1].off_samples      = 64;
    static const char want[] = "{\n"
                               "\t\"version\":\t1,\n"
                               "\t\"repeat\":\tfalse,\n"
                               "\t\"continuous\":\tfalse,\n"
                               "\t\"segments\":\t[{\n"
                               "\t\t\t\"fs\":\t1,\n"
                               "\t\t\t\"num_samples\":\t512,\n"
                               "\t\t\t\"off_samples\":\t0,\n"
                               "\t\t\t\"type\":\t\"chirp\",\n"
                               "\t\t\t\"freq\":\t[0.05, 0.1],\n"
                               "\t\t\t\"snr\":\t20,\n"
                               "\t\t\t\"snr_mode\":\t\"auto\",\n"
                               "\t\t\t\"seed\":\t0,\n"
                               "\t\t\t\"sps\":\t1,\n"
                               "\t\t\t\"pn_length\":\t15,\n"
                               "\t\t\t\"pn_poly\":\t0,\n"
                               "\t\t\t\"lfsr\":\t\"galois\",\n"
                               "\t\t\t\"level\":\t-3,\n"
                               "\t\t\t\"f_end\":\t0.2,\n"
                               "\t\t\t\"span\":\t256\n"
                               "\t\t}, {\n"
                               "\t\t\t\"fs\":\t1,\n"
                               "\t\t\t\"off_samples\":\t64,\n"
                               "\t\t\t\"repeats\":\t3,\n"
                               "\t\t\t\"gap_noise\":\t\"off\",\n"
                               "\t\t\t\"sum\":\t[{\n"
                               "\t\t\t\t\t\"type\":\t\"bits\",\n"
                               "\t\t\t\t\t\"freq\":\t0,\n"
                               "\t\t\t\t\t\"snr\":\t100,\n"
                               "\t\t\t\t\t\"snr_mode\":\t\"auto\",\n"
                               "\t\t\t\t\t\"seed\":\t0,\n"
                               "\t\t\t\t\t\"sps\":\t4,\n"
                               "\t\t\t\t\t\"pn_length\":\t15,\n"
                               "\t\t\t\t\t\"pn_poly\":\t0,\n"
                               "\t\t\t\t\t\"lfsr\":\t\"galois\",\n"
                               "\t\t\t\t\t\"modulation\":\t\"qpsk\",\n"
                               "\t\t\t\t\t\"pulse\":\t\"rrc\",\n"
                               "\t\t\t\t\t\"rrc_beta\":\t0.35,\n"
                               "\t\t\t\t\t\"rrc_span\":\t8,\n"
                               "\t\t\t\t\t\"data\":\t\"0xb2\"\n"
                               "\t\t\t\t}, {\n"
                               "\t\t\t\t\t\"type\":\t\"tone\",\n"
                               "\t\t\t\t\t\"freq\":\t0.125,\n"
                               "\t\t\t\t\t\"snr\":\t100,\n"
                               "\t\t\t\t\t\"snr_mode\":\t\"auto\",\n"
                               "\t\t\t\t\t\"seed\":\t0,\n"
                               "\t\t\t\t\t\"sps\":\t1,\n"
                               "\t\t\t\t\t\"pn_length\":\t15,\n"
                               "\t\t\t\t\t\"pn_poly\":\t0,\n"
                               "\t\t\t\t\t\"lfsr\":\t\"galois\",\n"
                               "\t\t\t\t\t\"doppler\":\t2.5,\n"
                               "\t\t\t\t\t\"carrier_hz\":\t2200000000\n"
                               "\t\t\t\t}]\n"
                               "\t\t}]\n"
                               "}";
    char             *got    = dp_wfm_spec_to_json (segs, 2, 0, 0, 0, 0.0);
    DP_REQUIRE (got != NULL);
    DP_CHECK_MSG (strcmp (got, want) == 0,
                  "a record's bytes: keys in table order, each JSON policy");
    if (strcmp (got, want) != 0)
      (void)DP_TEST_ERR ("got:\n%s\n", got);
    free (got);
  }

  /* ── the file readers: from_file and its reason-naming twin ───────────
   *
   * Python reaches only dp_wfm_compose_from_file_why (just-makeit#1706), so
   * the plain reader is pinned here: it must read a valid scene, refuse a
   * missing path, and refuse a retired key -- and the _why twin must name
   * that key, as dp_wfm_compose_from_json_why does for text. */
  {
    static const char ok[]
        = "{\"version\": 1, \"segments\": [{\"type\": \"tone\", "
          "\"num_samples\": 64}]}";
    static const char retired[]
        = "{\"version\": 1, \"segments\": [{\"type\": \"tone\", "
          "\"num_samples\": 64, \"sync_gen\": \"pn:63:6\"}]}";
    char ok_path[512], bad_path[512], missing[512];
    int  pid = (int)getpid ();
    snprintf (ok_path, sizeof ok_path, "%s/dp_wfm_from_file_ok_%d.json",
              dp_test_tmpdir (), pid);
    snprintf (bad_path, sizeof bad_path, "%s/dp_wfm_from_file_retired_%d.json",
              dp_test_tmpdir (), pid);
    snprintf (missing, sizeof missing, "%s/dp_wfm_from_file_absent_%d.json",
              dp_test_tmpdir (), pid);

    /* the text itself: valid and refused, before any file is involved */
    dp_wfm_compose_state_t *t = dp_wfm_compose_from_json (ok);
    DP_REQUIRE_MSG (t, "the valid scene parses as text");
    dp_wfm_compose_destroy (t);

    FILE *f = fopen (ok_path, "wb");
    DP_REQUIRE_MSG (f, "write the valid scene file");
    DP_REQUIRE (fwrite (ok, 1, sizeof ok - 1, f) == sizeof ok - 1);
    fclose (f);
    f = fopen (bad_path, "wb");
    DP_REQUIRE_MSG (f, "write the retired-key scene file");
    DP_REQUIRE (fwrite (retired, 1, sizeof retired - 1, f)
                == sizeof retired - 1);
    fclose (f);

    dp_wfm_compose_state_t *c = dp_wfm_compose_from_file (ok_path);
    DP_CHECK_MSG (c != NULL, "from_file reads a valid scene");
    dp_wfm_compose_destroy (c);
    DP_CHECK_MSG (dp_wfm_compose_from_file (missing) == NULL,
                  "from_file refuses a missing path");
    DP_CHECK_MSG (dp_wfm_compose_from_file (bad_path) == NULL,
                  "from_file refuses a retired key");

    const char *why = NULL;
    c               = dp_wfm_compose_from_file_why (bad_path, &why);
    DP_CHECK_MSG (c == NULL, "from_file_why refuses a retired key");
    DP_CHECK_MSG (why && strstr (why, "\"sync_gen\""),
                  "and its reason names the key");
    why = NULL;
    c   = dp_wfm_compose_from_file_why (missing, &why);
    DP_CHECK_MSG (c == NULL && why == NULL,
                  "an unreadable path is refused with no reason");
    why = NULL;
    c   = dp_wfm_compose_from_file_why (ok_path, &why);
    DP_CHECK_MSG (c != NULL, "from_file_why reads a valid scene");
    dp_wfm_compose_destroy (c);

    DP_CHECK_MSG (remove (ok_path) == 0, "remove the valid scene file");
    DP_CHECK_MSG (remove (bad_path) == 0, "remove the retired scene file");
  }

  /* ── Where a scene's directory ends, by both platforms' rules ────────────
   * Both run everywhere. The failing case: a Windows path split on '/' alone
   * names no directory, so a recorded run looked for its data in the working
   * directory and refused to replay. */
  {
    static const struct
    {
      const char *path;
      size_t      posix, windows;
      int         rooted_posix, rooted_windows;
    } row[] = {
      { "rec.json", 0, 0, 0, 0 },
      { "a/rec.json", 1, 1, 0, 0 },
      { "/rec.json", 1, 1, 1, 1 },
      { "/a/rec.json", 2, 2, 1, 1 },
      { "a\\rec.json", 0, 1, 0, 0 },
      { "a/b\\rec.json", 1, 3, 0, 0 },
      { "a\\b/rec.json", 3, 3, 0, 0 },
      { "\\rec.json", 0, 1, 0, 1 },
      { "C:\\rec.json", 0, 3, 0, 1 },
      { "C:/a/rec.json", 4, 4, 0, 1 },
      /* The header's own examples, with a backslash. */
      { "C:\\a\\b", 0, 4, 0, 1 },
      { "C:\\b", 0, 3, 0, 1 },
      /* Drive-relative: rooted (never joined to a record's directory),
         though it names no root (#3823). */
      { "C:data.bin", 0, 0, 0, 1 },
      /* UNC: its directory is \\srv\share, and it is rooted. */
      { "\\\\srv\\share\\rec.json", 0, 11, 0, 1 },
      { "", 0, 0, 0, 0 },
    };
    for (size_t i = 0; i < sizeof row / sizeof *row; i++)
      {
        const char *p = row[i].path;
        DP_CHECK_MSG (dp_wfm_dir_len (p, 0) == row[i].posix, p);
        DP_CHECK_MSG (dp_wfm_dir_len (p, 1) == row[i].windows, p);
        DP_CHECK_MSG (dp_wfm_path_is_rooted (p, 0) == row[i].rooted_posix, p);
        DP_CHECK_MSG (dp_wfm_path_is_rooted (p, 1) == row[i].rooted_windows,
                      p);
      }
    /* An empty path is not rooted, and is read no further than its NUL:
       the byte after it is ':' here, so reading path[1] of "" would say
       "a drive" without ASan to catch the read (#3823). */
    static const char empty_then_colon[3] = { '\0', ':', '\0' };
    DP_CHECK_MSG (dp_wfm_path_is_rooted (empty_then_colon, 1) == 0,
                  "an empty path is not a drive");
    char out[64];
    dp_wfm_swap_ext ("v1.2/cap", ".det", out, sizeof out);
    DP_CHECK_MSG (strcmp (out, "v1.2/cap.det") == 0, out);
    dp_wfm_swap_ext ("/cap.prm", ".det", out, sizeof out);
    DP_CHECK_MSG (strcmp (out, "/cap.det") == 0, out);
    /* A dotfile's dot is its basename's first byte: still an extension,
       in the working directory and at the root (#3823). */
    dp_wfm_swap_ext (".prm", ".det", out, sizeof out);
    DP_CHECK_MSG (strcmp (out, ".det") == 0, out);
    dp_wfm_swap_ext ("/.prm", ".det", out, sizeof out);
    DP_CHECK_MSG (strcmp (out, "/.det") == 0, out);
  }

  /* ── a ranged field's draw, for a key, is the same on every build ─────
     Two whole draws, exactly: lo 0 and hi 1 leave nothing to round. A saved
     scene draws again from its seed, so a new value here is a new scene.
     Sabotage: change a constant of dp_splitmix64(), or the key's mixing. */
  DP_CHECK (dp_wfm_draw_range (1, 0, 0, 0, 0, 1, 0, 1) == 0x1.d8e5fbe3f7c2p-1);
  DP_CHECK (dp_wfm_draw_range (0xffffffffu, 1, 100, 2, 0, 256, 0, 1)
            == 0x1.2a84c57f54ea5p-1);

  DP_TEST_END ("test_wfm_compose");
}
