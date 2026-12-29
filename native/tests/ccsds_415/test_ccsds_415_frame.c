/*
 * test_ccsds_415_frame.c -- one period of the 415.1-B-1 stimulus, as a
 * frame description, is §1.4's table bit for bit
 * (doppler/ccsds/ccsds_415_frame.h).
 */
#include "doppler/ccsds/ccsds_415_frame.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* An independent CRC-16 (232.0-B-4 §4.1.4.2: G = X^16+X^12+X^5+1, preset
   to ones, no inversion), bytewise over packed octets, so the FECF is held
   to the standard and not to the code under test. */
static uint16_t
crc16_octets (const uint8_t *o, size_t n)
{
  uint16_t r = 0xFFFFu;
  for (size_t i = 0; i < n; i++)
    {
      r ^= (uint16_t)(o[i] << 8);
      for (int k = 0; k < 8; k++)
        r = (uint16_t)((r & 0x8000u) ? ((unsigned)r << 1) ^ 0x1021u
                                     : ((unsigned)r << 1));
    }
  return r;
}

/* `n` bits at `b` as an unsigned, most significant first. */
static unsigned
bits_value (const uint8_t *b, unsigned n)
{
  unsigned v = 0;
  for (unsigned i = 0; i < n; i++)
    v = (v << 1) | (b[i] & 1u);
  return v;
}

/* A frame at `octets` data octets: its layout is §1.4's, every header field
   reads its value at its place, the start sequence is EB90 read from its
   own bit string, and the FECF is the independent CRC over the header and
   the data. Rejects: the CRC stage covering the data alone (the FECF then
   differs), a length field without the minus one, the start sequence sent
   LSB-first, a field out of order. */
static int
check_frame (size_t octets)
{
  dp_ccsds_415_frame_t     f;
  dp_ccsds_415_frame_cfg_t cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  const char              *why = NULL;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, &cfg, octets, &why) == 0);
  dp_wfm_frame_desc_layout_t lay;
  DP_REQUIRE (dp_wfm_frame_desc_layout (&f.desc, &lay) == 0);
  const size_t g = cfg.gap_sym;
  DP_CHECK (lay.frame_bits == g + 128 + 16 + 40 + 8 * octets + 16);

  /* each named field at its place */
  static const struct
  {
    const char *name;
    size_t      off; /* past the gap */
    size_t      bits;
  } want[] = {
    { "acq", 0, 128 },    { "start", 128, 16 },   { "version", 144, 2 },
    { "bypass", 146, 1 }, { "ctrl_cmd", 147, 1 }, { "spare", 148, 2 },
    { "scid", 150, 10 },  { "vcid", 160, 6 },     { "length", 166, 10 },
    { "seq", 176, 8 },    { "data", 184, 0 },
  };
  for (size_t i = 0; i < sizeof want / sizeof *want; i++)
    {
      const int k = dp_wfm_frame_field_index (&f.desc, want[i].name);
      DP_REQUIRE (k >= 0);
      DP_CHECK (lay.field_off[k] == g + want[i].off);
      DP_CHECK (lay.field_bits[k]
                == (want[i].bits ? want[i].bits : 8 * octets));
    }

  /* assemble with known data bits */
  uint8_t *data = malloc (8 * octets);
  uint8_t *out  = malloc (lay.frame_bits);
  DP_REQUIRE (data && out);
  uint32_t rng = 0x415u;
  for (size_t i = 0; i < 8 * octets; i++)
    data[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
  DP_REQUIRE (
      dp_wfm_frame_assemble_data (&f.desc, NULL, data, out, lay.frame_bits)
      == lay.frame_bits);
  for (size_t i = 0; i < g; i++)
    DP_CHECK (out[i] == 0);
  for (size_t i = 0; i < 128; i++)
    DP_CHECK (out[g + i] == (uint8_t)((i & 1u) ^ 1u)); /* 1010... */
  static const char eb90[] = "1110101110010000";
  for (size_t i = 0; i < 16; i++)
    DP_CHECK (out[g + 128 + i] == (uint8_t)(eb90[i] - '0'));
  const uint8_t *h = out + g + 144;
  DP_CHECK (bits_value (h + 0, 2) == 0u);
  DP_CHECK (bits_value (h + 2, 1) == 1u);
  DP_CHECK (bits_value (h + 3, 1) == 0u);
  DP_CHECK (bits_value (h + 4, 2) == 0u);
  DP_CHECK (bits_value (h + 6, 10) == 42u);
  DP_CHECK (bits_value (h + 16, 6) == 1u);
  DP_CHECK (bits_value (h + 22, 10) == (unsigned)(5 + octets + 2 - 1));
  DP_CHECK (bits_value (h + 32, 8) == 0u);
  DP_CHECK (memcmp (h + 40, data, 8 * octets) == 0);

  /* the FECF against the independent CRC over header and data octets */
  const size_t n_oct = 5 + octets;
  uint8_t     *octs  = malloc (n_oct);
  DP_REQUIRE (octs);
  for (size_t i = 0; i < n_oct; i++)
    octs[i] = (uint8_t)bits_value (h + 8 * i, 8);
  const unsigned fecf = bits_value (h + 8 * n_oct, 16);
  DP_CHECK (fecf == crc16_octets (octs, n_oct));

  /* the round trip: crc_ok and the description's own check pass, and a
     flipped header bit fails both */
  DP_CHECK (dp_wfm_frame_desc_crc_ok (&f.desc, out) == 1);
  dp_wfm_frame_rx_t rx;
  DP_CHECK (dp_wfm_frame_check (&f.desc, NULL, out, &rx) == 1);
  out[g + 150] ^= 1u; /* a bit of the scid */
  DP_CHECK (dp_wfm_frame_desc_crc_ok (&f.desc, out) == 0);
  DP_CHECK (dp_wfm_frame_check (&f.desc, NULL, out, &rx) == 0);
  free (octs);
  free (out);
  free (data);
  return 0;
}

/* dp_ccsds_415_period() at `octets` is the description assembled by hand,
   bit for bit: its length is the layout's frame_bits, alone (a NULL out)
   and written, and its data_off is the layout's data field. Rejects: a
   period built over a different description (another gap, the FECF left
   out), a size query that differs from the written length, a data_off at
   the header's start. */
static int
check_period (size_t octets)
{
  dp_ccsds_415_frame_t       f;
  dp_wfm_frame_desc_layout_t lay;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, octets, NULL) == 0);
  DP_REQUIRE (dp_wfm_frame_desc_layout (&f.desc, &lay) == 0);
  uint8_t *data = malloc (8 * octets);
  uint8_t *want = malloc (lay.frame_bits);
  uint8_t *got  = malloc (lay.frame_bits);
  DP_REQUIRE (data && want && got);
  uint32_t rng = 0x3359u + (uint32_t)octets;
  for (size_t i = 0; i < 8 * octets; i++)
    data[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
  DP_REQUIRE (
      dp_wfm_frame_assemble_data (&f.desc, NULL, data, want, lay.frame_bits)
      == lay.frame_bits);

  size_t at = SIZE_MAX;
  DP_CHECK (dp_ccsds_415_period (NULL, NULL, octets, NULL, 0, &at, NULL)
            == lay.frame_bits);
  const int k = dp_wfm_frame_field_index (&f.desc, "data");
  DP_REQUIRE (k >= 0);
  DP_CHECK (at == lay.field_off[k]);
  at = SIZE_MAX;
  DP_CHECK (
      dp_ccsds_415_period (NULL, data, octets, got, lay.frame_bits, &at, NULL)
      == lay.frame_bits);
  DP_CHECK (at == lay.field_off[k]);
  DP_CHECK (memcmp (got, want, lay.frame_bits) == 0);
  DP_CHECK (dp_wfm_frame_desc_crc_ok (&f.desc, got) == 1);

  /* refused: one bit short of the period, and bits to write with no data */
  const char *why = NULL;
  DP_CHECK (dp_ccsds_415_period (NULL, data, octets, got, lay.frame_bits - 1,
                                 NULL, &why)
                == 0
            && why);
  why = NULL;
  DP_CHECK (
      dp_ccsds_415_period (NULL, NULL, octets, got, lay.frame_bits, NULL, &why)
          == 0
      && why);
  free (got);
  free (want);
  free (data);
  return 0;
}

/* The shared description is dp_ccsds_415_frame_desc()'s own with the
   defaults: the same fields, stages and cover, and the same bits on the wire
   at every length a receiver resizes it to. It is one object, and a copy of
   it that is resized leaves it alone. Rejects: another header value or gap in
   it, and a call that builds a second one. */
static int
check_default (void)
{
  static uint8_t             data[8 * DP_CCSDS_415_DATA_MAX];
  static uint8_t             a[8 * 1100], b[8 * 1100];
  const dp_wfm_frame_desc_t *shared = dp_ccsds_415_frame_default ();
  DP_REQUIRE (shared != NULL);
  DP_CHECK (shared == dp_ccsds_415_frame_default ());
  uint32_t seed = 415;
  for (size_t i = 0; i < sizeof data; i++)
    data[i] = (uint8_t)dp_bit (&seed);

  static const size_t octets[]
      = { DP_CCSDS_415_DATA_MIN, 17, DP_CCSDS_415_DATA_MAX };
  for (size_t i = 0; i < sizeof octets / sizeof *octets; i++)
    {
      dp_wfm_frame_desc_t d = *shared;
      DP_REQUIRE (dp_wfm_frame_desc_resize (&d, (unsigned)octets[i] + 6u, NULL)
                  == 0);
      const size_t n = dp_ccsds_415_period (NULL, data, octets[i], a, sizeof a,
                                            NULL, NULL);
      DP_REQUIRE (n > 0);
      DP_CHECK (dp_wfm_frame_assemble_data (&d, NULL, data, b, sizeof b) == n
                && memcmp (a, b, n) == 0);

      dp_ccsds_415_frame_t own;
      DP_REQUIRE (dp_ccsds_415_frame_desc (&own, NULL, octets[i], NULL) == 0);
      DP_REQUIRE (d.n_fields == own.desc.n_fields
                  && d.n_stages == own.desc.n_stages);
      for (unsigned k = 0; k < d.n_fields; k++)
        DP_CHECK (strcmp (d.field[k].name, own.desc.field[k].name) == 0
                  && d.field[k].fixed == own.desc.field[k].fixed
                  && d.field[k].reps == own.desc.field[k].reps
                  && d.field[k].seq.kind == own.desc.field[k].seq.kind
                  && d.field[k].seq.len == own.desc.field[k].seq.len);
    }

  /* the control: another spacecraft's header is not the shared one's */
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  c.scid++;
  const size_t n = dp_ccsds_415_period (&c, data, 1, a, sizeof a, NULL, NULL);
  DP_CHECK (dp_wfm_frame_assemble_data (shared, NULL, data, b, sizeof b) == n
            && memcmp (a, b, n) != 0);
  return 0;
}

int
main (void)
{
  DP_CHECK (check_default () == 0);
  DP_CHECK (check_period (DP_CCSDS_415_DATA_MIN) == 0);
  DP_CHECK (check_period (17) == 0);
  DP_CHECK (check_period (DP_CCSDS_415_DATA_MAX) == 0);
  {
    /* a frame_desc refusal reaches the period's caller with its sentence,
       and the configured gap reaches the period */
    const char *why = NULL;
    DP_CHECK (dp_ccsds_415_period (NULL, NULL, 0, NULL, 0, NULL, &why) == 0
              && why);
    why = NULL;
    DP_CHECK (dp_ccsds_415_period (NULL, NULL, 1018, NULL, 0, NULL, &why) == 0
              && why);
    dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
    c.gap_sym                  = 300;
    DP_CHECK (dp_ccsds_415_period (&c, NULL, 17, NULL, 0, NULL, NULL)
              == 300 + 128 + 16 + 40 + 8 * 17 + 16);
  }

  /* the independent CRC is the catalogue's CRC-16/IBM-3740: check 0x29B1 */
  DP_CHECK (crc16_octets ((const uint8_t *)"123456789", 9) == 0x29B1u);

  DP_CHECK (check_frame (DP_CCSDS_415_DATA_MIN) == 0);
  DP_CHECK (check_frame (17) == 0);
  DP_CHECK (check_frame (DP_CCSDS_415_DATA_MAX) == 0);

  /* Field 0 is the gap, so the receiver reader that takes its sync word
     from field 0 refuses this description, as the header says. */
  dp_ccsds_415_frame_t f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 17, NULL) == 0);
  uint8_t     w[32];
  size_t      n = 0, syms = 0;
  const char *why = NULL;
  DP_CHECK (dp_wfm_frame_desc_rx (&f.desc, w, sizeof w, &n, &syms, &why)
            == -1);
  DP_CHECK (why != NULL);

  /* The marker is the start sequence, behind the gap and acq; the longest
     frame is the 1,024 octets ten bits count; and any length read sizes the
     frame. */
  uint8_t mk[16];
  size_t  at = 0, gap = 0;
  DP_CHECK (
      dp_wfm_frame_desc_marker (&f.desc, mk, sizeof mk, &n, &at, &gap, NULL)
          == 0
      && n == 16 && gap == DP_CCSDS_415_CODE_ONLY_SYM && at == gap + 128);
  DP_CHECK (bits_value (mk, 16) == DP_CCSDS_415_START_SEQ);
  DP_CHECK (dp_wfm_frame_desc_max_bits (&f.desc) == gap + 144 + 8 * 1024);
  DP_CHECK (dp_wfm_frame_desc_min_bits (&f.desc) == gap + 144 + 8 * 8);
  DP_CHECK (dp_wfm_frame_desc_gap (&f.desc) == DP_CCSDS_415_CODE_ONLY_SYM);
  /* the same in every frame: the version and the spare bits, nothing else */
  for (unsigned i = 0; i < f.desc.n_fields; i++)
    {
      const char *nm = f.desc.field[i].name;
      DP_CHECK ((f.desc.field[i].fixed != 0)
                == (!strcmp (nm, "version") || !strcmp (nm, "spare")));
    }
  /* without its gap, and the transfer frame alone, which opens with version
     00 under the FECF: neither has one */
  for (unsigned drop = 1; drop <= 3; drop += 2)
    {
      dp_wfm_frame_desc_t part = f.desc;
      part.n_fields -= drop;
      memmove (part.field, part.field + drop,
               part.n_fields * sizeof part.field[0]);
      part.stage[0].first_field -= drop;
      for (unsigned i = 0; i < part.n_fields; i++)
        if (part.field[i].count_fields)
          part.field[i].count_first -= drop;
      dp_wfm_frame_desc_layout_t pl;
      DP_CHECK (dp_wfm_frame_desc_layout (&part, &pl) == 0
                && pl.frame_bits != 0);
      DP_CHECK (dp_wfm_frame_desc_gap (&part) == 0);
    }
  const int kd = dp_wfm_frame_field_index (&f.desc, "data");
  DP_REQUIRE (kd >= 0);
  for (unsigned v = 0; v < 1024; v++)
    {
      const int ok = dp_wfm_frame_desc_resize (&f.desc, v, NULL) == 0;
      DP_CHECK (ok == (v >= 7));
      if (ok)
        DP_CHECK (f.desc.field[kd].seq.len == 8 * (size_t)(v + 1 - 7));
    }

  /* refusals, each with its sentence */
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  why                        = NULL;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 0, &why) == -1 && why);
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 1018, &why) == -1 && why);
  c.scid = 1024;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why);
  c      = (dp_ccsds_415_frame_cfg_t)DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  c.vcid = 64;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why);
  c     = (dp_ccsds_415_frame_cfg_t)DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  c.seq = 256;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why);
  c         = (dp_ccsds_415_frame_cfg_t)DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  c.gap_sym = 0;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why);
  /* the gap is one field: DP_WFM_FIELD_MAX_BITS symbols build, one more is
     refused with its own sentence, before any field stores the count */
  c.gap_sym = DP_WFM_FIELD_MAX_BITS;
  why       = NULL;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == 0);
  c.gap_sym = (size_t)DP_WFM_FIELD_MAX_BITS + 1u;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why
            && strstr (why, "at most 261,120 symbols") != NULL);
  c.gap_sym = SIZE_MAX;
  why       = NULL;
  DP_CHECK (dp_ccsds_415_frame_desc (&f, &c, 17, &why) == -1 && why
            && strstr (why, "at most 261,120 symbols") != NULL);
  DP_TEST_END ("test_ccsds_415_frame");
}
