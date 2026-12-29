/**
 * ccsds_link_demo.c — a whole CCSDS TM link, transmitter to recovered text.
 *
 * The four coding stages of 131.0-B-3 in both directions, over a real noisy
 * channel, with every piece coming from the library rather than from this
 * file:
 *
 *   transfer frame --> [R-S (255,223) I=5] --> [randomiser] --> [+ASM]
 *                  --> [conv K=7 r=1/2] --> BPSK --> AWGN
 *                  --> soft demap --> [Viterbi] --> [frame reader]
 *                  --> transfer frame
 *
 * §1 sweeps Es/N0 and prints what each stage saw: the channel's own symbol
 *    error rate, what survived the inner code, and the frames that came out
 *    good and bad -- with the symbols the outer code REPAIRED in the good
 *    ones, which is the margin the concatenation is spending before it
 *    starts losing frames. A CRC reports one bit, an outer code reports how
 *    much of its budget it spent; what it does past that budget is drawn in
 *    https://doppler-dsp.github.io/doppler/gallery/ccsds-link/.
 * §2 runs one link at 3 dB and prints the recovered text.
 *
 * ## Three things this demonstrates that a round trip would not
 *
 * **The inner code is continuous.** 3.3.2 fixes the output as one
 * uninterrupted symbol sequence, so one `dp_conv_enc_t` is carried across all
 * the frames rather than restarted per frame — restarting costs the K-1 bits
 * of register memory at the head of every frame, landing on the ASM, and a
 * matched decoder absorbs it invisibly.
 *
 * **The decoder is streaming, so the tail of the stream has no bits yet.** A
 * Viterbi emits decision `i` only after seeing `depth - 1` further bits, so
 * its output is ALIGNED with its input and simply stops `depth - 1` bits
 * short. A real transmitter goes on; this one sends @ref TAIL_SYM more
 * symbols, or the last frame would still be inside the traceback.
 *
 * **The receiver does not start at a frame boundary.** This deliberately
 * throws away the first @ref SKIP_SYM channel symbols before decoding, the
 * way a real capture begins whenever the recorder happened to start. Nothing
 * in the stream says where a frame is; the frame reader is pushed the
 * decoded bits as they are and finds each one by its marker, in either
 * polarity. The count is EVEN on purpose: an odd one would break the
 * rate-1/2 symbol pairing, and choosing between the two hypotheses is node
 * synchronisation, `dp_node_sync_scan`, which is left out here.
 *
 * Build:
 *   cmake --build build
 *   ./build/native/examples/ccsds_link_demo
 */

#include <doppler/doppler.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Interleaving depth 5 is 4.3.5.1's mid-range choice and the one that makes
   the de-interleave observable: at depth 1 a wrong rotation is the identity.
 */
#define RS_DEPTH 5
#define FRAME_LEN (DP_CCSDS_TM_RS_K * RS_DEPTH)
#define NFRAMES 4

#define CADU_BITS (DP_CCSDS_TM_ASM_BITS + DP_CCSDS_TM_RS_N * RS_DEPTH * 8)
#define SYM_PER_FRAME (2 * CADU_BITS)

/* 60, not 5*K = 35: the textbook depth sits 33 % above the achievable BER for
   this code (docs/design/viterbi.md section 4). */
#define TRACEBACK 60

/* What follows the last frame, so that the decoder gives out all of it. */
#define TAIL_BITS (TRACEBACK - 1)
#define TAIL_SYM (2 * TAIL_BITS)
#define TOTAL_SYM (NFRAMES * SYM_PER_FRAME + TAIL_SYM)
#define TOTAL_CADU_BITS (NFRAMES * CADU_BITS)

/* Where the "recorder" started: an arbitrary EVEN number of channel symbols
   into the stream, so the receiver has to find the frame rather than be told.
   Even, because an odd offset swaps the two symbols of every rate-1/2 branch
   and only node synchronisation can undo that. */
#define SKIP_SYM 1554
#define SKIP_BITS (SKIP_SYM / 2)

/* What the receiver actually gets to work with: the symbols after the skip,
   and the bits the decoder gives out for them, up to the last frame's end. */
#define RX_SYM (TOTAL_SYM - SKIP_SYM)
#define RX_BITS (TOTAL_CADU_BITS - SKIP_BITS)

static const dp_ccsds_tm_frame_cfg_t CODED = {
  .rs_depth = RS_DEPTH, .randomise = 1, .attach_asm = 1, .convolutional = 1
};

/* The same coding minus the inner code, which makes the assembled frame
   the CADU itself — the reference the receiver is scored against. The
   CADU does not depend on the inner code, so this is the transmitted truth and
   not a second encoding of it. */
static const dp_ccsds_tm_frame_cfg_t CADU_ONLY = {
  .rs_depth = RS_DEPTH, .randomise = 1, .attach_asm = 1, .convolutional = 0
};

static uint8_t       g_frame[NFRAMES][FRAME_LEN];
static uint8_t       g_tx_bits[FRAME_LEN * 8];
static uint8_t       g_tx_cadu[TOTAL_CADU_BITS];
static uint8_t       g_tx_sym[TOTAL_SYM];
static float complex g_mod[TOTAL_SYM];
static float complex g_noise[TOTAL_SYM];
static float         g_llr[TOTAL_SYM];
static uint8_t       g_rx_bits[TOTAL_SYM];
static uint8_t       g_cadu[CADU_BITS];
static uint8_t       g_info[FRAME_LEN * 8];

static const char *const MESSAGE
    = "DOPPLER CCSDS TM LINK -- 131.0-B-3 concatenated coding: "
      "Reed-Solomon (255,223) I=5, pseudo-randomiser, attached sync marker, "
      "convolutional K=7 rate 1/2. If you can read this, all four stages "
      "agreed with their inverses about which bits they covered.";

/* Fill the frames: the message, then a recognisable pattern behind it so the
   R-S check is scoring real data rather than a run of zeros. */
static void
build_frames (void)
{
  for (unsigned f = 0; f < NFRAMES; f++)
    {
      memset (g_frame[f], 0, FRAME_LEN);
      for (size_t i = 0; i < FRAME_LEN; i++)
        g_frame[f][i] = (uint8_t)(i * 31u + f * 17u);
      /* In EVERY frame: which one the receiver recovers first depends on
         where the capture started, and a message in only one of them would
         make this demo's output depend on SKIP_SYM. */
      memcpy (g_frame[f], MESSAGE, strlen (MESSAGE));
    }
}

/* Code all frames once, carrying ONE inner encoder across them (3.3.2), and
   record the CADU bits the receiver will be scored against. A description
   points at the frame's bits, so each new frame is written in their place. */
static void
transmit (void)
{
  dp_wfm_frame_desc_t cadu, coded;
  dp_wfm_frame_ops_t  ops;
  dp_conv_enc_t       conv;
  dp_conv_enc_init (&conv);
  dp_ccsds_tm_frame_ops (&ops, &conv);
  if (dp_ccsds_tm_frame_describe (&CADU_ONLY, FRAME_LEN, g_tx_bits, &cadu) != 0
      || dp_ccsds_tm_frame_describe (&CODED, FRAME_LEN, g_tx_bits, &coded)
             != 0)
    {
      printf ("the coding was refused\n");
      exit (1);
    }
  for (unsigned f = 0; f < NFRAMES; f++)
    {
      for (size_t i = 0; i < sizeof g_tx_bits; i++)
        g_tx_bits[i] = (g_frame[f][i / 8u] >> (7u - i % 8u)) & 1u;
      dp_wfm_frame_assemble (&cadu, &ops, g_tx_cadu + (size_t)f * CADU_BITS,
                             CADU_BITS);
      dp_wfm_frame_assemble (
          &coded, &ops, g_tx_sym + (size_t)f * SYM_PER_FRAME, SYM_PER_FRAME);
    }
  static const uint8_t idle[TAIL_BITS];
  dp_conv_encode (&conv, &dp_CCSDS_TM_CONV, idle, TAIL_BITS,
                  g_tx_sym + (size_t)NFRAMES * SYM_PER_FRAME, TAIL_SYM);
  dp_mpsk_map (g_tx_sym, TOTAL_SYM, g_mod, 2);
}

/* What one pass of the receiver saw. */
typedef struct
{
  size_t   chan_errs; /* channel symbols decided wrong, before any code */
  size_t   bit_errs;  /* bits still wrong behind the Viterbi            */
  size_t   good, bad; /* frames the reader gave out, and refused        */
  unsigned repaired;  /* symbols the outer code repaired in the good    */
  size_t   exact;     /* good frames that are byte for byte as sent     */
} link_t;

/* Print one good frame: its place, what its repair took and its text. The
   sent frame it is compared with follows from where it starts, since the
   capture did not begin at frame 0. */
static void
take_frame (const dp_frame_reader_state_t *reader,
            const dp_wfm_frame_desc_t *cadu, size_t i,
            const dp_frame_reader_row_t *row, link_t *seen, int verbose)
{
  static uint8_t octets[FRAME_LEN];
  dp_frame_reader_frame_bits (reader, i, g_cadu, CADU_BITS, NULL);
  dp_wfm_frame_desc_field_bits (cadu, g_cadu, CADU_BITS, "frame", g_info,
                                sizeof g_info, NULL);
  for (size_t k = 0; k < FRAME_LEN; k++)
    {
      octets[k] = 0;
      for (unsigned b = 0; b < 8u; b++)
        octets[k] = (uint8_t)((octets[k] << 1) | g_info[k * 8u + b]);
    }
  const unsigned which = (unsigned)((row->at + SKIP_BITS) / CADU_BITS);
  const int      exact
      = which < NFRAMES && memcmp (octets, g_frame[which], FRAME_LEN) == 0;
  seen->repaired += row->symbols;
  seen->exact += (size_t)exact;
  if (!verbose)
    return;
  printf ("  frame %u   at bit %llu, polarity %s, R-S %u/%u OK (%u symbol(s) "
          "repaired), %s\n",
          which, (unsigned long long)row->at,
          row->inverted ? "inverted" : "normal", row->ok, row->units,
          row->symbols, exact ? "byte-exact" : "MISMATCH");
  printf ("            \"%.72s...\"\n", (const char *)octets);
}

/* One pass of the receiver. */
static link_t
receive (float esn0_db, uint64_t seed, int verbose)
{
  link_t seen = { 0 };
  /* One place answers "per rail or total power?", so a 3 dB error cannot be
     introduced here by deriving sigma by hand. */
  const float      sigma = dp_awgn_amplitude_for_snr (esn0_db, 1.0f);
  const float      n0    = 2.0f * sigma * sigma;
  dp_awgn_state_t *ch    = dp_awgn_create (seed, sigma);
  dp_awgn_generate (ch, TOTAL_SYM, g_noise, TOTAL_SYM);
  dp_awgn_destroy (ch);

  for (size_t i = 0; i < TOTAL_SYM; i++)
    g_mod[i] += g_noise[i];

  dp_mpsk_soft_demap (g_mod, TOTAL_SYM, g_llr, TOTAL_SYM, 2, n0);

  /* Undo the noise so the caller's modulated copy can be reused. */
  for (size_t i = 0; i < TOTAL_SYM; i++)
    g_mod[i] -= g_noise[i];

  /* What the channel did, scored before any decoding: positive LLR is
     symbol 0, the same rule mpsk_demap applies. */
  for (size_t i = SKIP_SYM; i < TOTAL_SYM; i++)
    if ((g_llr[i] < 0.0f ? 1u : 0u) != g_tx_sym[i])
      seen.chan_errs++;

  /* The capture starts SKIP_SYM symbols in, so the decoder never sees the
     head of the stream -- and starts from dp_viterbi_reset's all-zero prior,
     which is simply wrong here. It is a wrong PRIOR rather than a wrong
     answer: the survivor paths are determined by the data within a few
     constraint lengths, long before the first marker this finds. */
  dp_viterbi_state_t *v
      = dp_viterbi_create_code (&dp_CCSDS_TM_CONV, TRACEBACK);
  const size_t n_rx = dp_viterbi_decode (
      v, g_llr + SKIP_SYM, TOTAL_SYM - SKIP_SYM, g_rx_bits, TOTAL_SYM);
  dp_viterbi_destroy (v);

  /* Decision i is emitted after depth-1 further bits, so the output is ALIGNED
     with the decoder's input and merely stops short -- g_rx_bits[i] is the
     transmitted CADU bit i + SKIP_BITS, with no further shift. */
  for (size_t i = 0; i < n_rx && i < RX_BITS; i++)
    if (g_rx_bits[i] != g_tx_cadu[i + SKIP_BITS])
      seen.bit_errs++;

  /* The transmitter's own description tells the reader all of it: the
     marker, the length, the randomizer and the outer code. The inner code is
     undone already, so the reader leaves that stage out. */
  dp_wfm_frame_desc_t cadu;
  const char         *why = NULL;
  if (dp_ccsds_tm_frame_describe (&CODED, FRAME_LEN, NULL, &cadu) != 0)
    {
      printf ("the coding was refused\n");
      exit (1);
    }
  dp_frame_reader_state_t *reader
      = dp_frame_reader_create (&cadu, -1, 0, 0.0, &why);
  if (reader == NULL)
    {
      printf ("the frame reader refused: %s\n", why);
      exit (1);
    }
  dp_frame_reader_row_t rows[NFRAMES];
  dp_frame_reader_push (reader, g_rx_bits, n_rx);
  const size_t n = dp_frame_reader_frames (reader, 0, rows, NFRAMES);
  for (size_t i = 0; i < n; i++)
    take_frame (reader, &cadu, i, &rows[i], &seen, verbose);
  dp_frame_reader_end (reader);
  seen.good = dp_frame_reader_get_good_frames (reader);
  seen.bad  = dp_frame_reader_get_bad_frames (reader);
  dp_frame_reader_destroy (reader);
  return seen;
}

int
main (void)
{
  printf ("=== doppler CCSDS TM link demo ===\n\n");
  build_frames ();
  transmit ();

  dp_ccsds_tm_frame_layout_t lay;
  dp_ccsds_tm_frame_layout (&CODED, FRAME_LEN, &lay);
  printf ("transfer frame   %d octets\n", FRAME_LEN);
  printf ("codeblock        %zu bits (R-S 255/223, I=%d)\n", lay.block_bits,
          RS_DEPTH);
  printf ("CADU             %zu bits (ASM covers bits %zu..%zu)\n",
          lay.cadu_bits, lay.marker.first, lay.marker.n - 1u);
  printf ("channel symbols  %zu per frame, %d frames sent\n", lay.out_bits,
          NFRAMES);
  printf ("randomiser spans bits %zu..%zu -- NOT the marker\n",
          lay.randomised.first, lay.randomised.first + lay.randomised.n - 1u);
  printf ("inner code spans bits %zu..%zu -- marker INCLUDED\n\n",
          lay.inner.first, lay.inner.first + lay.inner.n - 1u);

  /* ── 1. what each stage sees, against Es/N0 ─────────────────────────── */
  printf ("§1  Es/N0 sweep (BPSK, rate 1/2, so Eb/N0 = Es/N0 + 3 dB)\n\n");
  printf ("   Es/N0   channel SER   post-Viterbi BER   good   bad   "
          "repaired\n");
  printf ("   -----   -----------   ----------------   ----   ---   "
          "--------\n");
  for (int i = -2; i <= 3; i++)
    {
      const float  esn0 = (float)i;
      const link_t seen = receive (esn0, 20260817u + (uint64_t)i, 0);
      printf ("   %4.1f     %8.4f%%   %14.2e   %4zu   %3zu   %8u\n",
              (double)esn0, 100.0 * (double)seen.chan_errs / (double)RX_SYM,
              (double)seen.bit_errs / (double)RX_BITS, seen.good, seen.bad,
              seen.repaired);
    }

  /* ── 2. the contents, at an operating point that works ──────────────── */
  printf ("\n§2  One link at 3.0 dB, end to end\n\n");
  const link_t seen = receive (3.0f, 20260817u + 3u, 1);
  printf ("  channel   %zu of %d symbols wrong (%.4f%%)\n", seen.chan_errs,
          RX_SYM, 100.0 * (double)seen.chan_errs / (double)RX_SYM);
  printf ("  Viterbi   %zu bit error(s) in %d decoded bits\n", seen.bit_errs,
          RX_BITS);
  printf ("  frames    %zu good, %zu bad, in a capture starting %d symbols "
          "late\n",
          seen.good, seen.bad, SKIP_SYM);
  if (seen.good != NFRAMES - 1 || seen.exact != seen.good)
    {
      printf ("\nFAILED: want %d frames, each as sent\n", NFRAMES - 1);
      return 1;
    }

  printf ("\nDemo complete.\n");
  return 0;
}
