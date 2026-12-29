/* bench_ccsds_tm_core.c — the CCSDS transmit chain, stage by stage.
 *
 * A described frame is assembled in four stages over a transfer frame: the
 * outer RS code, the section-10 randomiser, the ASM, and the section-3 inner
 * convolutional code. A single "frames per second" number would hide which
 * of them costs anything, and the answer is not guessable -- the randomiser
 * is an XOR per bit, the ASM is 32 bits per frame, and the two codes are
 * doing real arithmetic in different fields.
 *
 * So the whole assembly is measured against its own stages, each row from
 * the frame's bits, the ASM in all three:
 *
 *   frame_assemble[rs+rand+conv]  everything on
 *   frame_assemble[rs+rand]       the inner code off -- the difference is what
 *                                 convolutional encoding costs in this chain
 *   frame_assemble[rand]          no outer code either -- the difference is RS
 *   randomise              the section-10 sequence alone, over the frame
 *   rs_encode_block        the interleaved outer code alone, depth 5
 *
 * and the receive side gets the two that run per frame:
 *
 *   frame_check[rs+rand]   one decoded CADU undone from its description:
 *                          the randomiser and the outer code, clean
 *                          codewords, with the copy it works in
 *   rs_decode_block        the outer decode alone, depth 5, clean codewords
 *
 * The marker search is not here: it is `dp_syncword_search`, timed at this
 * marker's 32 bits as `find[n=32]` in bench_syncword_core.c.
 *
 * Timing is MIN over rounds, not mean -- benchmark noise is one-sided.
 */
#include "doppler/ccsds_tm/ccsds_tm.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/ccsds_tm/ccsds_tm_rs.h"
#include "doppler/conv/conv_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Depth 5 is the CCSDS default interleave, and 223*5 = 1115 bytes is the
   transfer frame that goes with it. */
#define DEPTH 5
#define FRAME_LEN ((size_t)DP_CCSDS_TM_RS_K * DEPTH)
#define BLOCK_LEN ((size_t)DP_CCSDS_TM_RS_N * DEPTH)
#define FRAMES 64
#define ITERATIONS 50

static double
min_sec (const double *t, int n)
{
  double m = t[0];
  for (int r = 1; r < n; r++)
    if (t[r] < m)
      m = t[r];
  return m;
}

static void
report_frame (const char *name, const double *t)
{
  double s = min_sec (t, ITERATIONS) / (double)FRAMES;
  printf ("  %-28s %8.2f us/frame  %8.2f Mbit/s (info)\n", name, s * 1e6,
          (double)FRAME_LEN * 8.0 / s / 1e6);
}

int
main (void)
{
  uint64_t        t0, t1;
  jm_bench_t      _bench = { 0 };
  volatile size_t sink   = 0;

  uint8_t *frame = malloc (FRAME_LEN);
  if (!frame)
    return 1;

  uint32_t lfsr = 0x7FFFu;
  for (size_t i = 0; i < FRAME_LEN; i++)
    {
      lfsr     = (lfsr >> 1) ^ (uint32_t)(-(int32_t)(lfsr & 1u) & 0xB400u);
      frame[i] = (uint8_t)(lfsr & 0xFFu);
    }

  printf ("=== ccsds_tm benchmark ===\n");
  printf ("frame = %zu bytes (RS(255,223) x depth %d), %d frames/round, "
          "%d rounds\n\n",
          FRAME_LEN, DEPTH, FRAMES, ITERATIONS);

  /* Three configurations, peeled one stage at a time. Each needs its own
     output buffer size, so ask the layout rather than computing it here --
     that is what dp_ccsds_tm_frame_layout is for, and a hand-computed size is
     the kind of thing that silently goes wrong when the standard's
     defaults move. */
  const dp_ccsds_tm_frame_cfg_t cfgs[3] = {
    { .rs_depth = DEPTH, .randomise = 1, .attach_asm = 1, .convolutional = 1 },
    { .rs_depth = DEPTH, .randomise = 1, .attach_asm = 1, .convolutional = 0 },
    { .rs_depth = 0, .randomise = 1, .attach_asm = 1, .convolutional = 0 },
  };
  const char *const names[3]
      = { "frame_assemble[rs+rand+conv]", "frame_assemble[rs+rand]",
          "frame_assemble[rand]" };
  static double       t_enc[3][ITERATIONS];
  dp_wfm_frame_desc_t desc;
  dp_wfm_frame_ops_t  ops;

  /* The frame as a description takes it: bits, one a byte. */
  uint8_t *bits = malloc (FRAME_LEN * 8);
  if (!bits)
    return 1;
  for (size_t i = 0; i < FRAME_LEN * 8; i++)
    bits[i] = (uint8_t)((frame[i / 8] >> (7 - (i % 8))) & 1u);

  for (int c = 0; c < 3; c++)
    {
      size_t   max_out = dp_ccsds_tm_frame_layout (&cfgs[c], FRAME_LEN, NULL);
      uint8_t *out     = malloc (max_out);
      if (!out)
        return 1;

      dp_conv_enc_t conv;
      dp_conv_enc_init (&conv);
      dp_ccsds_tm_frame_ops (&ops, &conv);
      if (dp_ccsds_tm_frame_describe (&cfgs[c], FRAME_LEN, bits, &desc) != 0
          || dp_wfm_frame_assemble (&desc, &ops, out, max_out) != max_out)
        {
          (void)fprintf (stderr, "bench_ccsds_tm: %s assembled nothing\n",
                         names[c]);
          return 1;
        }

      for (int r = 0; r < ITERATIONS; r++)
        {
          dp_conv_enc_init (&conv);
          t0 = jm_bench_now_ns ();
          for (int f = 0; f < FRAMES; f++)
            sink += dp_wfm_frame_assemble (&desc, &ops, out, max_out);
          t1          = jm_bench_now_ns ();
          t_enc[c][r] = jm_bench_elapsed_sec (t0, t1);
        }
      jm_bench_add_unit (&_bench, names[c], t_enc[c], ITERATIONS, FRAMES,
                         JM_BENCH_FRAME);
      report_frame (names[c], t_enc[c]);
      free (out);
    }

  /* The randomiser alone, over a copy of the frame's bits. */
  uint8_t      *rand_bits = malloc (FRAME_LEN * 8);
  static double t_rand[ITERATIONS];
  if (!rand_bits)
    return 1;
  memcpy (rand_bits, bits, FRAME_LEN * 8);
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int f = 0; f < FRAMES; f++)
        dp_ccsds_tm_randomise (rand_bits, FRAME_LEN * 8);
      t1        = jm_bench_now_ns ();
      t_rand[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "randomise", t_rand, ITERATIONS, FRAMES,
                     JM_BENCH_FRAME);
  report_frame ("randomise", t_rand);

  /* The outer code alone, both directions, at the same depth. */
  uint8_t      *block = malloc (BLOCK_LEN);
  uint8_t      *rxblk = malloc (BLOCK_LEN);
  static double t_rse[ITERATIONS], t_rsd[ITERATIONS];
  if (!block || !rxblk)
    return 1;

  dp_ccsds_tm_rs_encode_block (frame, DEPTH, block);
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int f = 0; f < FRAMES; f++)
        sink += dp_ccsds_tm_rs_encode_block (frame, DEPTH, block);
      t1       = jm_bench_now_ns ();
      t_rse[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "rs_encode_block", t_rse, ITERATIONS, FRAMES,
                     JM_BENCH_FRAME);
  report_frame ("rs_encode_block", t_rse);

  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int f = 0; f < FRAMES; f++)
        {
          memcpy (rxblk, block, BLOCK_LEN);
          sink += dp_ccsds_tm_rs_decode_block (rxblk, DEPTH, NULL);
        }
      t1       = jm_bench_now_ns ();
      t_rsd[r] = jm_bench_elapsed_sec (t0, t1);
    }
  jm_bench_add_unit (&_bench, "rs_decode_block", t_rsd, ITERATIONS, FRAMES,
                     JM_BENCH_FRAME);
  report_frame ("rs_decode_block", t_rsd);

  /* One CADU undone from its description, as a receiver does it. */
  static double t_chk[ITERATIONS];
  const size_t  n_cadu = dp_ccsds_tm_frame_layout (&cfgs[1], FRAME_LEN, NULL);
  uint8_t      *cadu   = malloc (n_cadu);
  uint8_t      *work   = malloc (n_cadu);
  dp_ccsds_tm_frame_ops (&ops, NULL);
  if (!cadu || !work
      || dp_ccsds_tm_frame_describe (&cfgs[1], FRAME_LEN, bits, &desc) != 0
      || dp_wfm_frame_assemble (&desc, &ops, cadu, n_cadu) != n_cadu)
    return 1;
  int good = 1;
  for (int r = 0; r < ITERATIONS; r++)
    {
      t0 = jm_bench_now_ns ();
      for (int f = 0; f < FRAMES; f++)
        {
          memcpy (work, cadu, n_cadu);
          good &= dp_wfm_frame_check (&desc, &ops, work, NULL) == 1;
        }
      t1       = jm_bench_now_ns ();
      t_chk[r] = jm_bench_elapsed_sec (t0, t1);
    }
  if (!good)
    {
      (void)fprintf (stderr, "bench_ccsds_tm: a clean frame did not pass\n");
      return 1;
    }
  jm_bench_add_unit (&_bench, "frame_check[rs+rand]", t_chk, ITERATIONS,
                     FRAMES, JM_BENCH_FRAME);
  report_frame ("frame_check[rs+rand]", t_chk);

  printf (
      "\n  conv encoding is %.0f%% of the whole assembly; the outer\n"
      "  code is %.0f%%.\n",
      100.0
          * (1.0
             - min_sec (t_enc[1], ITERATIONS)
                   / min_sec (t_enc[0], ITERATIONS)),
      100.0 * (min_sec (t_enc[1], ITERATIONS) - min_sec (t_enc[2], ITERATIONS))
          / min_sec (t_enc[0], ITERATIONS));

  (void)sink;
  free (frame);
  free (bits);
  free (rand_bits);
  free (block);
  free (rxblk);
  free (cadu);
  free (work);
  jm_bench_write_json (&_bench, "ccsds_tm");
  return 0;
}
