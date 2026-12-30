/*
 * async_dsss_own_link.c -- the general receiver on a link of your own.
 *
 * dp_async_dsss_receiver_create_ccsds415() is set up for one link, CCSDS
 * 415.1-B-1. dp_async_dsss_receiver_create() is the same receiver with every
 * setting open. This is what another link has to say: its code, its rates,
 * how weak and how far off the carrier the signal may be, and what a frame
 * looks like. Everything else is left at the library's default.
 *
 * The link is made up: a small satellite's S-band downlink, BPSK, with data
 * that is not lined up with the spreading code. The Python example of the
 * same name runs the same link and prints the same lines.
 *
 *   make build
 *   ./build/native/examples/async_dsss_own_link
 */
#include <doppler/doppler.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The link's own numbers. */
#define CARRIER_HZ 2.25e9
#define CODE_BITS 11 /* a register this long gives 2,047 chips */
#define CODE_LEN ((1 << CODE_BITS) - 1)
#define CHIP_RATE 5e6      /* chips a second */
#define SYMBOL_RATE 2000.0 /* at most one symbol a code period */
#define SAMPLE_RATE 10e6   /* your radio's, at least one sample a chip */

/* The weakest signal to lock to. Lower finds weaker signals, and takes
 * longer. */
#define WEAKEST_ESN0_DB 8.0

/* How far the Doppler may be off, either way, and how fast it moves. Wider
 * costs time in the search. A satellite pass needs tens of kilohertz, unless
 * its orbit is known and taken out first, as here. */
#define DOPPLER_HZ 5000.0
#define DOPPLER_RATE_HZ_S 50.0

/* How long a dropout may last before the receiver lets go and searches
 * again. Longer rides out more; shorter finds the next signal sooner. The
 * example async_dsss_receiver_lifecycle shows it let go and search again. */
#define FADE_HOLD_S 1.0

/* The frame: code alone, which helps the search, a marker, data, a CRC. */
#define GAP 200
#define MARKER "0x1ACFFC1D"
#define DATA_OCTETS 64
#define DATA_BITS (8 * DATA_OCTETS)

/* A signal to try it on, 3 kHz off and moving. */
#define FRAMES 12
#define ESN0_DB 10.0
#define OFFSET_HZ 3000.0
#define CHUNK 65536 /* samples */

/* What a frame looks like. The receiver finds the marker, checks the CRC and
 * gives out the data. */
static dp_frame_state_t *
describe_frame (void)
{
  static const uint8_t gap[GAP];
  uint8_t              marker[32];
  const size_t n = dp_wfm_field_bits (MARKER, marker, sizeof marker, NULL);
  dp_frame_state_t *f = dp_frame_create_desc (NULL, 0, NULL, 0, NULL, 0, 0);
  dp_frame_add_field (f, "gap", gap, GAP);
  dp_frame_add_field (f, "marker", marker, n);
  dp_frame_add_data (f, "data", DATA_BITS);
  dp_frame_add_derived (f, "crc", 16);
  dp_frame_add_stage_over (f, DP_WFM_STAGE_CRC16, "data", "crc", 0, 0, 0, 0);
  dp_frame_build (f);
  return f;
}

static dp_async_dsss_receiver_state_t *
create_receiver (const uint8_t *code, const dp_wfm_frame_desc_t *frame)
{
  const double cn0_dbhz = WEAKEST_ESN0_DB + 10 * log10 (SYMBOL_RATE);
  return dp_async_dsss_receiver_create (
      code, CODE_LEN, CHIP_RATE, SYMBOL_RATE, SAMPLE_RATE, 2 /* BPSK */,
      cn0_dbhz, 1e-3, 0.9,               /* the search: leave these two */
      DOPPLER_HZ, 4, 8, 0,               /* leave the last three */
      0.5, 4, 14.0, 64, 8, 0, 100000,    /* the refine stage: leave them */
      CARRIER_HZ, FADE_HOLD_S, 1, frame, /* its Doppler moves the chip rate */
      DOPPLER_RATE_HZ_S, 1, -1, 0, 0.0); /* leave the last four */
}

/* The good frames of the last call: how many hold the data of a frame that
 * was sent. */
static size_t
count_matches (const dp_async_dsss_receiver_state_t *rx, const uint8_t *data,
               size_t *received)
{
  uint8_t      bits[DATA_BITS];
  size_t       matches = 0;
  const size_t n       = dp_async_dsss_receiver_frames_max_out (rx);
  for (size_t i = 0; i < n; i++)
    {
      dp_async_dsss_receiver_frame_data (rx, i, bits, sizeof bits, NULL);
      int found = 0;
      for (size_t k = 0; k < FRAMES && !found; k++)
        found = memcmp (bits, data + k * DATA_BITS, DATA_BITS) == 0;
      matches += (size_t)found;
    }
  *received += n;
  return matches;
}

int
main (void)
{
  static uint8_t code[CODE_LEN], data[FRAMES * DATA_BITS];
  dp_pn_state_t *pn = dp_pn_create_mls (0, 1, CODE_BITS, 0);
  dp_pn_generate (pn, CODE_LEN, code, CODE_LEN);
  dp_pn_destroy (pn);
  pn = dp_pn_create_mls (0, 1, 9, 0);
  dp_pn_generate (pn, sizeof data, data, sizeof data);
  dp_pn_destroy (pn);

  dp_frame_state_t               *frame = describe_frame ();
  dp_async_dsss_receiver_state_t *rx    = create_receiver (code, &frame->d);

  dp_wfm_source_t signal = {
    .type        = DP_WFM_SYNTH_DSSS,
    .sps         = (int)(SAMPLE_RATE / CHIP_RATE),
    .symbol_rate = SYMBOL_RATE,
    .data_code = { .kind = DP_WFM_SEQ_LITERAL, .bits = code, .len = CODE_LEN },
    .frame     = &frame->d,
    .data = { .kind = DP_WFM_SEQ_LITERAL, .bits = data, .len = sizeof data },
    .snr  = ESN0_DB,
    .snr_mode     = DP_WFM_SNR_ESNO,
    .carrier_hz   = CARRIER_HZ,
    .doppler      = OFFSET_HZ / CARRIER_HZ * 1e6, /* parts per million */
    .doppler_rate = DOPPLER_RATE_HZ_S / CARRIER_HZ * 1e6,
  };
  const dp_wfm_segment_t segment
      = { .sources = &signal, .n_sources = 1, .fs = SAMPLE_RATE };
  dp_wfm_compose_state_t *scene = dp_wfm_compose_create (&segment, 1, 0, 0);
  if (!frame || !rx || !scene)
    {
      fprintf (stderr, "a setting was refused\n");
      return 1;
    }

  /* The loop. Sized by _max_out(), the buffer takes every symbol. */
  const size_t    cap     = dp_async_dsss_receiver_steps_max_out (rx, CHUNK);
  float _Complex *x       = malloc (CHUNK * sizeof *x);
  float _Complex *symbols = malloc (cap * sizeof *symbols);
  size_t          n, taken = 0, received = 0, matches = 0;
  double          locked_s = -1.0;
  while ((n = dp_wfm_compose_execute (scene, x, CHUNK)) > 0)
    {
      dp_async_dsss_receiver_steps (rx, x, n, symbols, cap);
      taken += n;
      if (locked_s < 0 && dp_async_dsss_receiver_get_locked (rx))
        locked_s = (double)taken / SAMPLE_RATE;
      matches += count_matches (rx, data, &received);
    }
  const double doppler_hz = dp_async_dsss_receiver_status (rx).doppler_hz;
  dp_async_dsss_receiver_end (rx); /* bring out the last frame */
  matches += count_matches (rx, data, &received);

  puts ("An async DSSS link of your own\n");
  printf ("  Carrier        %.2f GHz\n", CARRIER_HZ / 1e9);
  printf ("  Code           %d,%03d chips at %g Mcps\n", CODE_LEN / 1000,
          CODE_LEN % 1000, CHIP_RATE / 1e6);
  printf ("  Symbols        %d,%03d a second\n", (int)SYMBOL_RATE / 1000,
          (int)SYMBOL_RATE % 1000);
  printf ("  Samples        %g MS/s\n", SAMPLE_RATE / 1e6);
  printf ("  Weakest Es/N0  %g dB, sent at %g dB\n", WEAKEST_ESN0_DB, ESN0_DB);
  printf ("  Doppler        up to %d,%03d Hz, %g Hz/s\n",
          (int)DOPPLER_HZ / 1000, (int)DOPPLER_HZ % 1000, DOPPLER_RATE_HZ_S);
  printf ("  Frame          %d octets of data, CRC-16\n\n", DATA_OCTETS);
  printf ("  Locked after   %.2f s\n", locked_s);
  const long now = lround (doppler_hz);
  printf (
      "  Doppler        %ld,%03ld Hz at the end, %d,%03d Hz at the start\n",
      now / 1000, labs (now % 1000), (int)OFFSET_HZ / 1000,
      (int)OFFSET_HZ % 1000);
  printf ("  Good frames    %zu of %d sent, bad %zu\n",
          dp_async_dsss_receiver_get_good_frames (rx), FRAMES,
          dp_async_dsss_receiver_get_bad_frames (rx));

  dp_wfm_compose_destroy (scene);
  dp_async_dsss_receiver_destroy (rx);
  dp_frame_destroy (frame);
  free (x);
  free (symbols);

  /* Every frame that passed its check holds the data that was sent in it. */
  if (locked_s < 0 || received == 0 || matches != received)
    {
      fprintf (stderr, "it should lock, and read back what was sent\n");
      return 1;
    }
  return 0;
}
