/**
 * @file framed_link_demo.c
 * @brief A framed BPSK / QPSK link, checked by its description.
 *
 * The C twin of `src/doppler/examples/framed_link_demo.py`. wfmgen sends
 * frames built from ONE frame description (a sync word, a payload, a
 * CRC-16); the MPSK receiver recovers the symbols; a frame reader, given the
 * SAME description, finds and checks every frame. Nothing about the frame is
 * written twice.
 *
 * What it shows, in order:
 *
 *  1. Transmit: 200 frames of 48 payload bits at Es/N0 = 14 dB, once as BPSK
 *     and once as QPSK, with a small carrier offset.
 *  2. Receive: the receiver locks and hands back matched-filter symbols. The
 *     carrier loop settles on one of M equivalent phases. A half turn
 *     complements the bits, which the reader sees and undoes. A quarter turn
 *     does not, so QPSK gets two readers, and the one with good frames is
 *     right.
 *  3. Check: every frame after the lock transient comes out, one behind the
 *     other, with exactly the payload that was sent.
 *  4. The check is a real detector: one flipped bit keeps a frame back, and
 *     at a low Es/N0 most frames fail while none comes out with a wrong
 *     payload.
 *
 * Every claim is a check; the program exits non-zero if any fails.
 *
 * Build and run (from the repo root, after `make build`):
 *
 *     ./build/native/examples/framed_link_demo
 */
#include <doppler/doppler.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINK_SEED 4 /* QPSK's lock transient is seed-sensitive */
#define SPS 8
#define PAYLOAD 48
#define SYNC_BITS 32
#define FRAMES 200
#define SETTLE 12             /* frames the loops may take to settle */
#define WFM_PULSE_RRC_VALUE 1 /* index into DP_PULSE_NAMES: rect, rrc */

static int failures = 0;

static void
check (int ok, const char *what)
{
  printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
  if (!ok)
    failures++;
}

/* The sync word 0x1ACFFC1D, MSB first: field 0 of the description. */
static uint8_t sync_bits[SYNC_BITS];

static uint32_t rng_state = 3u;

static uint32_t
rng (void)
{
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return rng_state;
}

/* Everything one link run produces. */
typedef struct
{
  int                 locked;
  int                 k;    /* the quarter turns the sync word chose, 0 or 1 */
  uint8_t            *sent; /* FRAMES * PAYLOAD payload bits that were sent */
  dp_wfm_frame_desc_t desc; /* the description, shared by both ends */
  dp_wfm_frame_desc_layout_t lay;    /* and what it lays out as */
  dp_frame_reader_state_t   *reader; /* holds the frames it found */
} link_t;

/* Symbols -> bits for ambiguity k (MSB first): rotate, demap, expand. */
static void
to_bits (const float complex *sym, size_t nsym, int m, int k, uint8_t *bits,
         float complex *rot, uint8_t *lab)
{
  const int           bps = m == 2 ? 1 : 2;
  const float complex w
      = cexpf (-2.0f * (float)M_PI * I * (float)k / (float)m);
  for (size_t i = 0; i < nsym; i++)
    rot[i] = sym[i] * w;
  dp_mpsk_demap (rot, nsym, lab, m);
  for (size_t i = 0; i < nsym; i++)
    for (int b = 0; b < bps; b++)
      bits[i * bps + b] = (lab[i] >> (bps - 1 - b)) & 1u;
}

static int
run_link (link_t *L, int wfm_type, int m, double esn0_db)
{
  memset (L, 0, sizeof *L);
  rng_state = 3u;

  /* The ONE description: [sync:32 | data:48 | crc16]. */
  const dp_wfm_seq_t sync
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync_bits, .len = SYNC_BITS };
  const dp_wfm_seq_t data = { .kind = DP_WFM_SEQ_DATA, .len = PAYLOAD };
  if (dp_wfm_frame_fixed (&L->desc, NULL, 0, &sync, &data, 1) != 0)
    return -1;
  if (dp_wfm_frame_desc_layout (&L->desc, &L->lay) != 0)
    return -1;

  L->sent = malloc (FRAMES * PAYLOAD);
  if (!L->sent)
    return -1;
  for (size_t i = 0; i < FRAMES * PAYLOAD; i++)
    L->sent[i] = (rng () >> 7) & 1u;

  dp_wfm_source_t src = { 0 };
  src.type            = wfm_type;
  src.sps             = SPS;
  src.freq            = 0.0002; /* a carrier offset the receiver must remove */
  src.pulse           = WFM_PULSE_RRC_VALUE;
  src.rrc_beta        = 0.35;
  src.rrc_span        = 8;
  src.level           = -6.0;
  src.snr             = esn0_db;
  src.snr_mode        = DP_WFM_SNR_ESNO;
  src.seed            = LINK_SEED;
  src.pn_length       = 7;
  src.data            = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                        .bits = L->sent,
                                        .len  = FRAMES * PAYLOAD };
  src.data_len        = PAYLOAD;
  src.frame           = &L->desc;
  dp_wfm_segment_t seg = { .sources = &src, .n_sources = 1, .fs = 1.0 };
  const char      *why = dp_wfm_scene_error (&seg, 1, 0, 0);
  if (why)
    {
      fprintf (stderr, "refused: %s\n", why);
      return -1;
    }
  dp_wfm_compose_state_t *c = dp_wfm_compose_create (&seg, 1, 0, 0);
  if (!c)
    return -1;
  const size_t   total = (size_t)FRAMES * L->lay.frame_bits * SPS;
  float complex *iq    = malloc ((total + 64u) * sizeof *iq);
  if (!iq)
    return -1;
  const size_t nx = dp_wfm_compose_execute (c, iq, total + 64u);
  dp_wfm_compose_destroy (c);

  /* Receive: defaults match the Python MpskReceiver for everything unset. */
  dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create (
      /* bn_carrier 0.02: the 0.0002 cycles/sample offset is 0.0016 a
         symbol, u = df M / bn = 0.32 at QPSK, inside the prompt-lock
         window, so the frequency has settled when lock declares. */
      m, SPS, SPS /* m_out */, DP_MPSK_RX_PULSE_RRC, 0.35, 8, 0.02, 0.0, 0.01,
      0.65, 0.0, 0, 0, 1, 0.0);
  if (!rx)
    return -1;
  const size_t   cap = nx / SPS + 64u;
  float complex *sym = malloc (cap * sizeof *sym);
  if (!sym)
    return -1;
  const size_t nsym = dp_mpsk_receiver_steps (rx, iq, nx, sym, cap);
  L->locked         = dp_mpsk_receiver_get_locked (rx);
  dp_mpsk_receiver_destroy (rx);
  free (iq);

  /* Read the frames: one reader for each quarter turn, and the one that
     finds good frames has the right one. */
  const size_t   nbit = nsym * (m == 2 ? 1u : 2u);
  uint8_t       *bits = malloc (nbit), *lab = malloc (nsym);
  float complex *rot = malloc (nsym * sizeof *rot);
  if (!bits || !lab || !rot)
    return -1;
  for (int k = 0; k < m / 2; k++)
    {
      dp_frame_reader_state_t *r
          = dp_frame_reader_create (&L->desc, -1, 0, 0.0, &why);
      if (!r)
        {
          fprintf (stderr, "refused: %s\n", why);
          return -1;
        }
      to_bits (sym, nsym, m, k, bits, rot, lab);
      dp_frame_reader_push (r, bits, nbit);
      if (k > 0
          && dp_frame_reader_get_good_frames (r)
                 <= dp_frame_reader_get_good_frames (L->reader))
        {
          dp_frame_reader_destroy (r);
          continue;
        }
      dp_frame_reader_destroy (L->reader);
      L->reader = r;
      L->k      = k;
    }
  free (sym);
  free (bits);
  free (lab);
  free (rot);
  return 0;
}

static void
link_free (link_t *L)
{
  dp_frame_reader_destroy (L->reader);
  free (L->sent);
}

/* Which of the frames sent has this payload? FRAMES if none. */
static size_t
which (const link_t *L, const uint8_t *payload)
{
  size_t j = 0;
  while (j < FRAMES && memcmp (L->sent + j * PAYLOAD, payload, PAYLOAD) != 0)
    j++;
  return j;
}

int
main (void)
{
  const uint32_t word = 0x1ACFFC1Du;
  for (int i = 0; i < SYNC_BITS; i++)
    sync_bits[i] = (word >> (SYNC_BITS - 1 - i)) & 1u;

  static const struct
  {
    const char *name;
    int         type, m;
  } kinds[]
      = { { "bpsk", DP_WFM_SYNTH_BPSK, 2 }, { "qpsk", DP_WFM_SYNTH_QPSK, 4 } };

  for (int t = 0; t < 2; t++)
    {
      link_t L;
      printf ("%s @ 14 dB Es/N0\n", kinds[t].name);
      if (run_link (&L, kinds[t].type, kinds[t].m, 14.0) != 0)
        {
          fprintf (stderr, "link setup failed\n");
          return 1;
        }
      check (L.locked, "2. the receiver locked");

      /* Each frame that came out: which one is it, and is it the next? */
      static dp_frame_reader_row_t row[FRAMES];
      uint8_t                      payload[PAYLOAD];
      const size_t n     = dp_frame_reader_frames (L.reader, 0, row, FRAMES);
      size_t       first = FRAMES, last = FRAMES;
      int          exact = 1, in_turn = 1;
      for (size_t i = 0; i < n; i++)
        {
          dp_frame_reader_frame_data (L.reader, i, payload, PAYLOAD, NULL);
          const size_t j = which (&L, payload);
          exact          = exact && j < FRAMES;
          if (first < FRAMES && j > SETTLE)
            in_turn = in_turn && j == last + 1
                      && row[i].at == row[i - 1].at + row[i - 1].n_bits;
          if (i == 0)
            first = j;
          last = j;
        }
      check (first < SETTLE, "3. the loops settle within SETTLE frames");
      check (exact, "3. every payload that came out is one that was sent");
      check (in_turn, "3. after that they come out one behind the other");
      /* The last frame's end is still in the receiver's filter. */
      check (last + 2 == FRAMES, "3. down to the last one but one");

      uint8_t *bad = malloc (L.lay.frame_bits);
      if (!bad)
        return 1;
      const size_t nb = dp_frame_reader_frame_bits (L.reader, 0, bad,
                                                    L.lay.frame_bits, NULL);
      dp_frame_reader_reset (L.reader);
      check (dp_frame_reader_push (L.reader, bad, nb) == 1,
             "4. a good frame comes out again");
      bad[L.lay.field_off[1] + 4] ^= 1u; /* one payload bit */
      check (dp_frame_reader_push (L.reader, bad, nb) == 0,
             "4. with one payload bit flipped it does not");
      free (bad);
      printf ("%s: quarter turns k=%d, %zu/%d frames out\n", kinds[t].name,
              L.k, n, FRAMES);
      link_free (&L);
    }

  /* Low Es/N0: damaged frames fail; none passes with a wrong payload. */
  link_t L;
  printf ("bpsk @ 4 dB Es/N0\n");
  if (run_link (&L, DP_WFM_SYNTH_BPSK, 2, 4.0) != 0)
    {
      fprintf (stderr, "link setup failed\n");
      return 1;
    }
  const size_t good  = dp_frame_reader_get_good_frames (L.reader);
  const size_t bad   = dp_frame_reader_get_bad_frames (L.reader);
  size_t       wrong = 0;
  for (size_t i = 0; i < good; i++)
    {
      uint8_t payload[PAYLOAD];
      dp_frame_reader_frame_data (L.reader, i, payload, PAYLOAD, NULL);
      wrong += which (&L, payload) == FRAMES;
    }
  check (bad > good, "4. more than half the frames fail at 4 dB");
  check (wrong == 0, "4. none comes out with a wrong payload");
  printf ("bpsk @ 4 dB: %zu frames failed the check, %zu passed, %zu wrong\n",
          bad, good, wrong);
  link_free (&L);

  printf ("%s\n", failures ? "FAILED" : "all checks passed");
  return failures ? 1 : 0;
}
