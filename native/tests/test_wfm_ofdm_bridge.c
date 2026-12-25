/**
 * @file test_wfm_ofdm_bridge.c
 * @brief The wfmgen `ofdm` type through the bridge: a source with a data
 * source renders the PPDUs `wlan` builds from the same octets
 * (docs/design/wlan.md, section 5).
 */
#include "doppler/cellular/cellular_core.h"
#include "doppler/dp_hash64.h"
#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_defaults.h"
#include "doppler/wfm/wfm_frame.h"
#include "doppler/wfm/wfm_names.h"
#include "doppler/wfm_compose/wfm_compose_bridge.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "doppler/wlan/wlan_core.h"
#include "dp_test.h"
#include "dp_wlan_ref_test.h"

#include "doppler/dp_complex.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef float _Complex cf;

/* 100 octets of a fixed pattern, as 800 literal bits, first bit most
   significant (a file's bytes and a hex Field unpack so): the bits the
   bridge packs back into these octets. */
static uint8_t bits_lit[1600]; /* the 800 bits twice: two frames */
static uint8_t octets[100];
/* a 30-octet MAC header (its first 24 are the 24-octet header's) and its
   bits, the first bit of each eight the most significant */
static uint8_t hdr_oct[30];
static uint8_t hdr_bits[240];

static void
make_data (void)
{
  for (size_t k = 0; k < 100; k++)
    {
      octets[k] = (uint8_t)(k * 7u + 3u);
      for (unsigned j = 0; j < 8u; j++)
        bits_lit[8u * k + j] = bits_lit[800u + 8u * k + j]
            = (octets[k] >> (7u - j)) & 1u;
    }
  for (size_t k = 0; k < 30; k++)
    {
      hdr_oct[k] = (uint8_t)(0x08u + k * 11u);
      for (unsigned j = 0; j < 8u; j++)
        hdr_bits[8u * k + j] = (hdr_oct[k] >> (7u - j)) & 1u;
    }
}

static dp_wfm_source_t
source (void)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.data            = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                      .len  = 1600,
                                      .bits = bits_lit };
  s.data_len        = 800;
  s.wlan            = 36;
  s.scrambler_init  = 93;
  /* The rectangular window, asked for: the pins below are at window 0. A
     source that keeps the default has its own test (the default window). */
  s.window = 0;
  /* The PSDU is the source's octets, asked for: the pins below are at mac
     none. The zero-config source (auto, the FCS) has its own test. */
  s.mac = DP_WLAN_MAC_NONE;
  return s;
}

/* Render `n` samples of a source at fs. */
static cf *
render (const dp_wfm_source_t *s, double fs, size_t n)
{
  dp_wfm_synth_state_t *syn = dp_wfm_source_to_synth (s, fs);
  if (!syn)
    return NULL;
  cf *x = malloc (n * sizeof *x);
  if (x)
    dp_wfm_synth_steps (syn, x, n);
  dp_wfm_synth_destroy (syn);
  return x;
}

/* Relative l2 distance of two renders, and the energy that makes it mean
   something (a silent render would give 0 against 0). */
static double
rel_l2 (const cf *a, const cf *b, size_t n, double *energy)
{
  double num = 0, den = 0;
  for (size_t i = 0; i < n; i++)
    {
      const double d = cabs ((double _Complex)a[i] - b[i]);
      num += d * d;
      den += cabs (b[i]) * cabs (b[i]);
    }
  *energy = den;
  return den > 0.0 ? sqrt (num / den) : 1.0;
}

/* The PPDU wlan builds from the same bits, by the test's own calls: the
   octets, their FCS if `mac` asks for it, the rate pair, M and the window.
   n_oct octets of `octets`. */
static cf *
reference (const dp_wlan_rate_t *rate, dp_wlan_mac_t mac, size_t n_oct,
           size_t hdr_len, unsigned scr, unsigned window, unsigned m,
           size_t *len)
{
  uint8_t psdu[DP_WLAN_PSDU_MAX];
  size_t  n
      = dp_wlan_mpdu (mac, hdr_oct, hdr_len, octets, n_oct, psdu, sizeof psdu);
  if (!n)
    return NULL;
  *len  = dp_wlan_ppdu_len (dp_wlan_rate_n_sym (rate, n), window, m);
  cf *x = malloc (*len * sizeof *x);
  if (x
      && dp_wlan_ppdu (dp_wlan_tables_standard (), rate, psdu, n, scr, window,
                       m, x, *len)
             != *len)
    {
      free (x);
      return NULL;
    }
  return x;
}

/* The render is the PPDU wlan builds from the same octets. */
static int
check_render (const dp_wfm_source_t *s, double fs, const dp_wlan_rate_t *rate,
              dp_wlan_mac_t mac, unsigned window, unsigned m)
{
  size_t len  = 0;
  cf    *want = reference (rate, mac, s->data_len / 8u, s->mac_header.len / 8u,
                           s->scrambler_init, window, m, &len);
  cf    *got  = want ? render (s, fs, len) : NULL;
  DP_REQUIRE (want && got);
  double e;
  DP_CHECK (rel_l2 (got, want, len, &e) < 1e-6 && e > 0.0);
  free (got);
  free (want);
  return 0;
}

static int
test_renders_the_ppdu_wlan_builds (void)
{
  const dp_wlan_rate_t r36 = { 4u, DP_WLAN_CODE_3_4 };
  dp_wfm_source_t      s   = source ();
  const char          *why = dp_wfm_source_to_synth_error (&s, 20e6);
  if (why)
    DP_TEST_ERR ("refused: %s", why);
  DP_REQUIRE (why == NULL);
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_NONE, 0u, 1u) == 0);
  /* the FCS: the source's bits are the MPDU's body, and the PHY appends the
     FCS, so the same bits render the PPDU of body + FCS, which is not the
     PPDU of the body alone */
  s.mac = DP_WLAN_MAC_FCS;
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_FCS, 0u, 1u) == 0);
  /* M = 2 and a window, against wlan at M = 2 */
  s.mac    = DP_WLAN_MAC_NONE;
  s.window = 4;
  DP_CHECK (check_render (&s, 40e6, &r36, DP_WLAN_MAC_NONE, 4u, 2u) == 0);
  /* 5 MHz: bandwidth 5e6 at fs 20e6 is M = 4, the pair named, not the rate */
  s.window        = 0;
  s.wlan          = 0;
  s.bandwidth     = 5e6;
  s.constellation = 2;
  s.code_rate     = DP_WLAN_CODE_3_4;
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_NONE, 0u, 4u) == 0);
  /* 10 MHz at its own clock is M = 1: the 20 MHz samples */
  s.bandwidth = 10e6;
  DP_CHECK (check_render (&s, 10e6, &r36, DP_WLAN_MAC_NONE, 0u, 1u) == 0);
  return 0;
}

/* mac data: the PSDU is the header, the frame's octets and the FCS, with a
   24-octet header, a 30-octet one, and a header that is a generated Field. */
static int
test_mac_data_renders_header_body_and_fcs (void)
{
  const dp_wlan_rate_t r36 = { 4u, DP_WLAN_CODE_3_4 };
  dp_wfm_source_t      s   = source ();
  s.mac                    = DP_WLAN_MAC_DATA;
  s.mac_header             = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                             .len  = 8u * 24u,
                                             .bits = hdr_bits };
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_DATA, 0u, 1u) == 0);
  s.mac_header.len = 8u * 30u;
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_DATA, 0u, 1u) == 0);
  /* control: the header is in the PSDU (the Data field, from sample 400),
     so another header is another PPDU */
  dp_wfm_source_t o = s;
  uint8_t         flip[240];
  memcpy (flip, hdr_bits, sizeof flip);
  flip[0] ^= 1u;
  o.mac_header.bits = flip;
  cf *x             = render (&s, 20e6, 700);
  cf *y             = render (&o, 20e6, 700);
  DP_REQUIRE (x && y);
  DP_CHECK (memcmp (x, y, 700 * sizeof *x) != 0);
  free (x);
  free (y);
  /* a generated Field (a PN sequence) is its bits, packed the same way */
  dp_wfm_source_t g = source ();
  g.mac             = DP_WLAN_MAC_DATA;
  g.mac_header      = (dp_wfm_seq_t){
    .kind = DP_WFM_SEQ_PN, .len = 8u * 24u, .reg_bits = 15, .seed = 1
  };
  DP_CHECK (dp_wfm_source_to_synth_error (&g, 20e6) == NULL);
  uint8_t gb[240];
  DP_REQUIRE (dp_wfm_seq_bits (&g.mac_header, gb, 8u * 24u) == 8u * 24u);
  for (size_t k = 0; k < 24; k++)
    {
      uint8_t b = 0;
      for (unsigned j = 0; j < 8u; j++)
        b = (uint8_t)(b | (gb[8u * k + j] << (7u - j)));
      hdr_oct[k] = b;
    }
  DP_CHECK (check_render (&g, 20e6, &r36, DP_WLAN_MAC_DATA, 0u, 1u) == 0);
  return 0;
}

/* The names are held to the values they index: reordering a table in
   wfm_names.h turns this red, which no compiler would. */
static int
test_each_name_is_its_value (void)
{
  DP_CHECK (strcmp (DP_OFDM_CODE_RATE_NAMES[DP_WLAN_CODE_1_2], "1/2") == 0);
  DP_CHECK (strcmp (DP_OFDM_CODE_RATE_NAMES[DP_WLAN_CODE_2_3], "2/3") == 0);
  DP_CHECK (strcmp (DP_OFDM_CODE_RATE_NAMES[DP_WLAN_CODE_3_4], "3/4") == 0);
  DP_CHECK (strcmp (DP_OFDM_CODE_RATE_NAMES[DP_WLAN_CODE_5_6], "5/6") == 0);
  DP_CHECK (strcmp (DP_OFDM_MAC_NAMES[DP_WLAN_MAC_NONE], "none") == 0);
  DP_CHECK (strcmp (DP_OFDM_MAC_NAMES[DP_WLAN_MAC_FCS], "fcs") == 0);
  DP_CHECK (strcmp (DP_OFDM_MAC_NAMES[DP_WLAN_MAC_DATA], "data") == 0);
  /* auto is each table's last name and wlan's "not given" */
  DP_CHECK (strcmp (DP_OFDM_MAC_NAMES[DP_WLAN_MAC_AUTO], "auto") == 0);
  DP_CHECK (strcmp (DP_OFDM_CODE_RATE_NAMES[DP_WLAN_CODE_AUTO], "auto") == 0);
  DP_CHECK (
      strcmp (DP_OFDM_CONSTELLATION_NAMES[DP_WLAN_CONSTELLATION_AUTO], "auto")
      == 0);
  static const char *const c[4] = { "bpsk", "qpsk", "qam16", "qam64" };
  static const unsigned    b[4] = { 1, 2, 4, 6 };
  for (int k = 0; k < 4; k++)
    {
      DP_CHECK (strcmp (DP_OFDM_CONSTELLATION_NAMES[k], c[k]) == 0);
      DP_CHECK (dp_wlan_n_bpsc (k) == b[k]);
    }
  /* the table offers what wlan builds, auto, and qam256 after it, which
     is cellular's alone */
  DP_CHECK (sizeof DP_OFDM_CONSTELLATION_NAMES
                / sizeof *DP_OFDM_CONSTELLATION_NAMES
            == DP_N_OFDM_CONSTELLATIONS);
  DP_CHECK (DP_N_OFDM_CONSTELLATIONS == 6);
  DP_CHECK (
      strcmp (DP_OFDM_CONSTELLATION_NAMES[DP_OFDM_CONSTELLATION_AUTO], "auto")
      == 0);
  DP_CHECK (strcmp (DP_OFDM_CONSTELLATION_NAMES[5], "qam256") == 0);
  DP_CHECK (dp_wlan_n_bpsc (4) == 0 && dp_wlan_n_bpsc (-1) == 0);
  DP_CHECK (dp_wlan_n_bpsc (5) == 0);
  /* the standard: auto first (0, a zeroed source's 802.11 path), then
     dp_cellular's standards plus one */
  DP_CHECK (sizeof DP_OFDM_STANDARD_NAMES / sizeof *DP_OFDM_STANDARD_NAMES
            == DP_N_OFDM_STANDARDS);
  DP_CHECK (strcmp (DP_OFDM_STANDARD_NAMES[0], "auto") == 0);
  DP_CHECK (strcmp (DP_OFDM_STANDARD_NAMES[DP_CELLULAR_LTE + 1], "lte") == 0);
  DP_CHECK (strcmp (DP_OFDM_STANDARD_NAMES[DP_CELLULAR_NR + 1], "nr") == 0);
  return 0;
}

/* wlan N is a spelling, not a second code path: for each of the eight
   rates the source spelled with it renders the bytes of the source spelled
   with the pair Table 17-6 names for N. The expansion is held, not the
   content (that is test_wlan_core.c). */
static int
test_wlan_n_is_its_pair_for_all_eight (void)
{
  static const unsigned   rates[8] = { 6, 9, 12, 18, 24, 36, 48, 54 };
  const dp_wlan_tables_t *t        = dp_wlan_tables_standard ();
  for (unsigned i = 0; i < 8; i++)
    {
      dp_wfm_source_t a = source ();
      a.wlan            = (int)rates[i];
      dp_wlan_rate_t pair;
      DP_REQUIRE (dp_wlan_rate_from_mbps (t, rates[i], &pair));
      dp_wfm_source_t b = source ();
      b.wlan            = 0;
      for (int k = 0; k < 4; k++)
        if (dp_wlan_n_bpsc (k) == pair.n_bpsc)
          b.constellation = k;
      b.code_rate    = (int)pair.code;
      const size_t n = 600; /* the SIGNAL and Data symbols are in it */
      cf          *x = render (&a, 20e6, n);
      cf          *y = render (&b, 20e6, n);
      DP_REQUIRE (x && y);
      DP_CHECK (memcmp (x, y, n * sizeof *x) == 0);
      /* control: a different rate is not the same bytes */
      dp_wfm_source_t c = a;
      c.wlan            = (int)rates[(i + 1) % 8];
      cf *z             = render (&c, 20e6, n);
      DP_REQUIRE (z);
      DP_CHECK (memcmp (x, z, n * sizeof *x) != 0);
      free (x);
      free (y);
      free (z);
    }
  return 0;
}

typedef struct
{
  const char *name;
  void (*edit) (dp_wfm_source_t *);
  const char *phrase; /* the sentence's own words for the field */
} refusal_t;

static void
r_wlan7 (dp_wfm_source_t *s)
{
  s->wlan = 7;
}
static void
r_wlanneg (dp_wfm_source_t *s)
{
  s->wlan = -36;
}
static void
r_both (dp_wfm_source_t *s)
{
  s->constellation = 2;
}
static void
r_bw (dp_wfm_source_t *s)
{
  s->bandwidth = 10e6;
}
static void
r_bwneg (dp_wfm_source_t *s)
{
  s->wlan      = 0;
  s->bandwidth = -20e6;
}
static void
r_bwodd (dp_wfm_source_t *s)
{
  s->wlan      = 0;
  s->bandwidth = 15e6;
}
static void
r_esno (dp_wfm_source_t *s)
{
  s->snr_mode = 3;
}
static void
r_ebno (dp_wfm_source_t *s)
{
  s->snr_mode = 2;
}
static void
r_macdata (dp_wfm_source_t *s)
{
  s->mac = DP_WLAN_MAC_DATA;
}
static void
set_hdr (dp_wfm_source_t *s, size_t bits)
{
  s->mac_header = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                  .len  = bits,
                                  .bits = hdr_bits };
}
static void
r_hdrshort (dp_wfm_source_t *s)
{
  s->mac = DP_WLAN_MAC_DATA;
  set_hdr (s, 8u * 20u);
}
static void
r_hdrodd (dp_wfm_source_t *s)
{
  s->mac = DP_WLAN_MAC_DATA;
  set_hdr (s, 197u);
}
static void
r_hdrnone (dp_wfm_source_t *s)
{
  set_hdr (s, 8u * 24u);
}
static void
r_hdrfcs (dp_wfm_source_t *s)
{
  s->mac = DP_WLAN_MAC_FCS;
  set_hdr (s, 8u * 24u);
}
static void
r_hdrdata (dp_wfm_source_t *s)
{
  s->mac        = DP_WLAN_MAC_DATA;
  s->mac_header = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_DATA, .len = 8u * 24u };
}
static void
r_hdrpn (dp_wfm_source_t *s)
{
  s->mac        = DP_WLAN_MAC_DATA;
  s->mac_header = (dp_wfm_seq_t){ .kind     = DP_WFM_SEQ_PN,
                                  .len      = 8u * 24u,
                                  .reg_bits = 99 };
}
static void
r_macbad (dp_wfm_source_t *s)
{
  s->mac = 7;
}
static void
r_len (dp_wfm_source_t *s)
{
  s->data_len = 12;
}
static void
r_scr (dp_wfm_source_t *s)
{
  s->scrambler_init = 128;
}
static void
r_scrneg (dp_wfm_source_t *s)
{
  s->scrambler_init = -1;
}
static void
r_sps (dp_wfm_source_t *s)
{
  s->sps = 4;
}
static void
r_pulse (dp_wfm_source_t *s)
{
  s->pulse = 1;
}
static void
r_qam256 (dp_wfm_source_t *s)
{
  s->wlan          = 0; /* 4 is auto: the index past it, with a code rate */
  s->constellation = 5;
  s->code_rate     = DP_WLAN_CODE_3_4;
}
/* qam256 alone, with no code rate: its own sentence, not "one rate" */
static void
r_qam256_alone (dp_wfm_source_t *s)
{
  s->wlan          = 0;
  s->constellation = 5;
  s->code_rate     = DP_WLAN_CODE_AUTO;
}
static void
r_rate4 (dp_wfm_source_t *s)
{
  s->wlan          = 0;
  s->constellation = 2;
  s->code_rate     = 5;
}
static void
r_half_c (dp_wfm_source_t *s)
{
  s->wlan          = 0; /* qam16 given, the code rate left at auto */
  s->constellation = 2;
  s->code_rate     = DP_WLAN_CODE_AUTO;
}
static void
r_half_r (dp_wfm_source_t *s)
{
  s->wlan          = 0;
  s->constellation = DP_WLAN_CONSTELLATION_AUTO;
  s->code_rate     = DP_WLAN_CODE_1_2;
}
static void
r_wlan_half (dp_wfm_source_t *s)
{
  s->code_rate = DP_WLAN_CODE_3_4; /* wlan 36 beside half a pair */
}
static void
r_norow (dp_wfm_source_t *s)
{
  s->wlan          = 0; /* qam16 1/2 is 24 Mb/s; bpsk 2/3 has no row */
  s->constellation = 0;
  s->code_rate     = DP_WLAN_CODE_2_3;
}
static void
r_psdubig (dp_wfm_source_t *s)
{
  s->data_len = 8u * 4096u;
}
static void
r_psdufcs (dp_wfm_source_t *s)
{
  s->mac      = DP_WLAN_MAC_FCS; /* 4092 + 4 = 4096 octets */
  s->data_len = 8u * 4092u;
}
static void
r_win (dp_wfm_source_t *s)
{
  s->window = 81;
}
static void
r_winwrap (dp_wfm_source_t *s)
{
  s->window = (size_t)4294967300ull;
}
static void
r_gapwrap (dp_wfm_source_t *s)
{
  s->gap = (size_t)-1 - 800u;
}
static void
r_gapcap (dp_wfm_source_t *s)
{
  s->gap = DP_WFM_SYNTH_FRAME_MAX;
}

static int
test_each_refusal_names_its_field (void)
{
  static const refusal_t t[] = {
    { "wlan not one of the eight", r_wlan7, "the data rate is one of 6, 9" },
    { "wlan negative", r_wlanneg, "the data rate is one of 6, 9" },
    { "wlan with constellation", r_both, "is a spelling of constellation" },
    { "wlan beside a code_rate", r_wlan_half,
      "is a spelling of constellation" },
    { "a constellation alone", r_half_c, "are one rate: give both" },
    { "a code_rate alone", r_half_r, "are one rate: give both" },
    { "wlan with another bandwidth", r_bw, "wlan is the data rate at 20 MHz" },
    { "bandwidth negative", r_bwneg, "bandwidth is 20e6" },
    { "bandwidth not an 802.11 one", r_bwodd, "bandwidth is 20e6" },
    { "esno", r_esno, "snr_mode ebno and esno" },
    { "ebno", r_ebno, "snr_mode ebno and esno" },
    { "mac data without a header", r_macdata, "mac data needs a mac_header" },
    { "a 20-octet header", r_hdrshort, "mac_header is a data frame's header" },
    { "a header of 197 bits", r_hdrodd, "mac_header is whole octets" },
    { "a header with mac none", r_hdrnone, "mac_header is the MAC header" },
    { "a header with mac fcs", r_hdrfcs, "mac_header is the MAC header" },
    { "a header that is data:LEN", r_hdrdata, "data:LEN has no bits" },
    { "a header Field that does not build", r_hdrpn, "does not build" },
    { "mac outside its three", r_macbad, "mac is one of" },
    { "data_len not whole octets", r_len, "data_len must be a multiple of 8" },
    { "scrambler_init above 127", r_scr, "scrambler_init is the 7-bit" },
    { "scrambler_init negative", r_scrneg, "scrambler_init is the 7-bit" },
    { "sps on a finished waveform", r_sps, "ofdm renders finished samples" },
    { "pulse on a finished waveform", r_pulse, "ofdm renders finished" },
    { "an index past 64-QAM", r_qam256, "constellation is one of" },
    { "qam256 with no code rate", r_qam256_alone,
      "(qam256 is lte's and nr's)" },
    { "a code_rate index past 5/6", r_rate4, "code_rate is one of" },
    { "a pair with no SIGNAL RATE", r_norow, "no SIGNAL RATE bits" },
    { "a PSDU of 4096 octets", r_psdubig, "PSDU is 1 to 4095" },
    { "a PSDU of 4096 octets with its FCS", r_psdufcs, "PSDU is 1 to 4095" },
    { "window beyond 80 M", r_win, "window is 0 to 80 times" },
    { "window past 2^32", r_winwrap, "window is 0 to 80 times" },
    { "gap that wraps the sum", r_gapwrap, "at most 2^24 samples" },
    { "gap one past the cap", r_gapcap, "at most 2^24 samples" },
  };
  for (size_t k = 0; k < sizeof t / sizeof *t; k++)
    {
      dp_wfm_source_t s = source ();
      t[k].edit (&s);
      const char *why = dp_wfm_source_to_synth_error (&s, 20e6);
      if (!why || !strstr (why, t[k].phrase))
        DP_TEST_ERR ("%s: got \"%s\"", t[k].name, why ? why : "(accepted)");
      DP_CHECK (why && strstr (why, t[k].phrase));
      /* the bridge refuses what the validator refuses, and a refused
         geometry allocates nothing (the wrapped gap would have) */
      DP_CHECK (dp_wfm_source_to_synth (&s, 20e6) == NULL);
    }
  /* a bandwidth that fs is not an integer multiple of, and one that is more
     than 128 times it */
  dp_wfm_source_t s = source ();
  s.wlan            = 0;
  s.constellation   = 1;
  s.code_rate       = DP_WLAN_CODE_1_2;
  const char *why   = dp_wfm_source_to_synth_error (&s, 30e6);
  DP_CHECK (why && strstr (why, "fs must be an integer multiple"));
  why = dp_wfm_source_to_synth_error (&s, 20e6 * 129.0);
  DP_CHECK (why && strstr (why, "at most 128"));
  /* the cap's edge is accepted: the gap that makes the frame exactly 2^24
     samples (decided by the validator, without allocating 128 MB) */
  s                        = source ();
  const dp_wlan_rate_t r36 = { 4u, DP_WLAN_CODE_3_4 };
  const size_t         ppdu
      = dp_wlan_ppdu_len (dp_wlan_rate_n_sym (&r36, 100), 0u, 1u);
  s.gap = DP_WFM_SYNTH_FRAME_MAX - ppdu;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  s.gap++;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) != NULL);
  /* the fields of an ofdm source on another type, each by itself */
  for (int k = 0; k < 7; k++)
    {
      s      = source ();
      s.type = DP_WFM_SYNTH_BPSK;
      s.wlan = 0;
      s.data = (dp_wfm_seq_t){ 0 };
      switch (k)
        {
        case 0:
          s.constellation = 1;
          break;
        case 1:
          s.code_rate = 1;
          break;
        case 2:
          s.scrambler_init = 5;
          break;
        case 3:
          s.window = 2;
          break;
        case 4:
          s.mac = DP_WLAN_MAC_FCS;
          break;
        case 6:
          set_hdr (&s, 8u * 24u);
          break;
        default:
          s.gap = 3;
          break;
        }
      why = dp_wfm_source_to_synth_error (&s, 20e6);
      DP_CHECK (why && strstr (why, "are fields of an ofdm source"));
    }
  s      = source ();
  s.type = DP_WFM_SYNTH_BPSK;
  s.data = (dp_wfm_seq_t){ 0 };
  why    = dp_wfm_source_to_synth_error (&s, 20e6);
  DP_CHECK (why && strstr (why, "wlan is the 802.11 data rate of an ofdm"));
  s.wlan      = 0;
  s.bandwidth = 10e6;
  why         = dp_wfm_source_to_synth_error (&s, 20e6);
  DP_CHECK (why && strstr (why, "are fields of an ofdm source"));
  /* controls: the source the table edits is itself accepted, at M = 1 and 2,
     and a C source that skipped the defaults (zero bandwidth) is the 20 MHz */
  s = source ();
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 40e6) == NULL);
  s.bandwidth = 0.0;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  return 0;
}

/* The accepting side of each ranged rule, at its edge: the refusal table
   above holds one past it, and only the pair says where the edge is. */
static int
test_each_range_accepts_its_edge (void)
{
  /* window is within 80 M samples, at an M above 1 so the M is in it: at
     fs 40 MHz (M = 2) 160 is accepted and 161 refused. A cap of 80 alone
     would refuse 160; a cap with no limit would accept 161. */
  dp_wfm_source_t s = source ();
  s.window          = 160;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 40e6) == NULL);
  dp_wfm_synth_state_t *syn = dp_wfm_source_to_synth (&s, 40e6);
  DP_CHECK (syn != NULL);
  dp_wfm_synth_destroy (syn);
  s.window        = 161;
  const char *why = dp_wfm_source_to_synth_error (&s, 40e6);
  DP_CHECK (why && strstr (why, "window is 0 to 80 times"));
  /* scrambler_init 1 and 127, the 7-bit state's ends, each builds */
  static const int scr[2] = { 1, 127 };
  for (int k = 0; k < 2; k++)
    {
      s                = source ();
      s.scrambler_init = scr[k];
      DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
      syn = dp_wfm_source_to_synth (&s, 20e6);
      DP_CHECK (syn != NULL);
      dp_wfm_synth_destroy (syn);
    }
  /* M = 128 builds and 129 is refused. One octet is one Data symbol at
     36 Mb/s, so the frame is (400 + 80) * 128 = 61440 samples; the longest
     PSDU would be 14 M. */
  s          = source ();
  s.data_len = 8;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6 * 128.0) == NULL);
  syn = dp_wfm_source_to_synth (&s, 20e6 * 128.0);
  DP_CHECK (syn != NULL);
  dp_wfm_synth_destroy (syn);
  why = dp_wfm_source_to_synth_error (&s, 20e6 * 129.0);
  DP_CHECK (why && strstr (why, "at most 128"));
  return 0;
}

/* dp_wfm_ofdm_fs_error answers only for an ofdm source its rate-free rules
   accept: another type, and a source those rules refuse, answer NULL at a
   sample rate that would refuse an accepted ofdm source. */
static int
test_the_fs_rules_answer_only_an_accepted_ofdm_source (void)
{
  dp_wfm_source_t s = source ();
  /* control: the accepted source at 30 MHz is refused by this rule */
  const char *why = dp_wfm_ofdm_fs_error (&s, 30e6);
  DP_CHECK (why && strstr (why, "fs must be an integer multiple"));
  DP_CHECK (dp_wfm_ofdm_fs_error (&s, 20e6) == NULL);
  /* the same rate on a source its own rules refuse */
  s.scrambler_init = 128;
  DP_CHECK (dp_wfm_ofdm_fs_error (&s, 30e6) == NULL);
  /* and on another type, one its own rules accept (the defaults), so the
     type alone answers */
  s      = (dp_wfm_source_t)DP_WFM_SOURCE_DEFAULTS;
  s.type = DP_WFM_SYNTH_BPSK;
  DP_CHECK (dp_wfm_source_error (&s) == NULL);
  DP_CHECK (dp_wfm_ofdm_fs_error (&s, 30e6) == NULL);
  return 0;
}

/* The frame renderer's contract is unit mean power over the frame, its gap
   not counted (dp_wfm_synth_frame_fn). The ofdm renderer meets it as wlan
   does: every field at unit power over its useful samples. At 6 Mb/s
   (BPSK) every Data symbol is exact too, so the whole check is a rounding
   bound, not a statistic: 1e-4, from test_wlan_core.c section 10 (a
   sample's error is at most the 64-point transform's 9.2e-6, which moves a
   mean power by at most twice that). At M = 2 every length doubles; the
   error it must catch is a frame at another scale, such as the inverse
   transform's own 1/64, which reads 52 / 64^2. */
static int
test_the_frame_has_unit_power_over_its_useful_samples (void)
{
  dp_wfm_source_t s          = source ();
  s.wlan                     = 6;
  s.gap                      = 200;
  const unsigned       m     = 2;
  const dp_wlan_rate_t r6    = { 1u, DP_WLAN_CODE_1_2 };
  const size_t         n_sym = dp_wlan_rate_n_sym (&r6, 100);
  const size_t         len   = dp_wlan_ppdu_len (n_sym, 0u, m);
  DP_REQUIRE (len == (400 + 80 * n_sym) * m);
  cf *x = render (&s, 20e6 * m, len + s.gap);
  DP_REQUIRE (x);
  /* L-STF: 160 samples, no prefix; L-LTF: 128 useful after a 32 prefix;
     SIGNAL: 64 after a 16 prefix; at 20 MHz, times M here */
  size_t first[3] = { 0, 192, 336 }, n[3] = { 160, 128, 64 };
  for (size_t f = 0; f < 3 + n_sym; f++)
    {
      const size_t a = f < 3 ? first[f] : 400 + 80 * (f - 3) + 16;
      const size_t k = f < 3 ? n[f] : 64;
      double       p = 0;
      for (size_t i = a * m; i < (a + k) * m; i++)
        p += cabs (x[i]) * cabs (x[i]);
      p /= (double)(k * m);
      if (fabs (p - 1.0) >= 1e-4)
        DP_TEST_ERR ("field %zu: mean power %.6f", f, p);
      DP_CHECK (fabs (p - 1.0) < 1e-4);
    }
  for (size_t i = len; i < len + s.gap; i++)
    DP_CHECK (x[i] == 0.0f);
  free (x);
  return 0;
}

/* The gap is noise at the source's noise variance, like every sample of the
   source: with snr 10 dB against a unit-power PPDU the gap's variance is 0.1.
   A clean source's gap is exact zeros. */
static int
test_the_gap_carries_noise_at_the_noise_variance (void)
{
  dp_wfm_source_t s         = source ();
  s.gap                     = 20000;
  const dp_wlan_rate_t rate = { 4u, DP_WLAN_CODE_3_4 };
  const size_t         len
      = dp_wlan_ppdu_len (dp_wlan_rate_n_sym (&rate, 100), 0u, 1u);
  cf *clean = render (&s, 20e6, len + s.gap);
  DP_REQUIRE (clean);
  for (size_t i = len; i < len + s.gap; i++)
    DP_CHECK (clean[i] == 0.0f);
  free (clean);
  s.snr = 10.0;
  cf *x = render (&s, 20e6, len + s.gap);
  DP_REQUIRE (x);
  double p = 0;
  for (size_t i = len; i < len + s.gap; i++)
    p += cabs (x[i]) * cabs (x[i]);
  p /= (double)s.gap;
  /* 20000 complex samples: the sample variance is within 3 % (sigma of the
     estimate is 1/sqrt(20000) = 0.7 %), so 5 sigma is the bound. */
  DP_CHECK (fabs (p / 0.1 - 1.0) < 5.0 / sqrt ((double)s.gap));
  free (x);
  return 0;
}

/* A resume at `cut`, `len` samples to a frame, continues byte for byte. */
static int
check_resume (const dp_wfm_source_t *s, double fs, size_t len, size_t cut)
{
  const size_t          n = len * 2 + 200;
  dp_wfm_synth_state_t *a = dp_wfm_source_to_synth (s, fs);
  DP_REQUIRE (a && cut > len && cut < 2 * len);
  cf *want = malloc (n * sizeof *want);
  DP_REQUIRE (want);
  dp_wfm_synth_steps (a, want, cut);
  const size_t nb   = dp_wfm_synth_state_bytes (a);
  uint8_t     *blob = malloc (nb);
  DP_REQUIRE (blob);
  dp_wfm_synth_get_state (a, blob);
  dp_wfm_synth_steps (a, want + cut, n - cut);
  dp_wfm_synth_state_t *b = dp_wfm_source_to_synth (s, fs);
  DP_REQUIRE (b && dp_wfm_synth_set_state (b, blob) == DP_OK);
  cf *got = malloc ((n - cut) * sizeof *got);
  DP_REQUIRE (got);
  dp_wfm_synth_steps (b, got, n - cut);
  DP_CHECK (memcmp (got, want + cut, (n - cut) * sizeof *got) == 0);
  /* controls: one sample late isn't the same samples, and the second PPDU
     is not the first (the scrambler was drawn anew, from the frame index) */
  DP_CHECK (memcmp (got, want + cut - 1, (n - cut) * sizeof *got) != 0);
  DP_CHECK (memcmp (want, want + len, len * sizeof *want) != 0);
  free (want);
  free (got);
  free (blob);
  dp_wfm_synth_destroy (a);
  dp_wfm_synth_destroy (b);
  return 0;
}

/* A resume in the second PPDU: at M = 1 with no window, and at M = 2 with
   one, at 54 Mb/s, inside the transition into its first Data symbol. */
static int
test_a_resume_mid_ppdu_continues (void)
{
  dp_wfm_source_t s = source ();
  s.scrambler_init = 0; /* drawn per PPDU, so the draw's frame index travels */
  s.seed           = 5;
  DP_CHECK (check_resume (&s, 20e6, 880, 880 + 333) == 0);
  const dp_wlan_rate_t r54 = { 6u, DP_WLAN_CODE_3_4 };
  const size_t len = dp_wlan_ppdu_len (dp_wlan_rate_n_sym (&r54, 100), 8, 2);
  s.wlan           = 54;
  s.window         = 8;
  DP_CHECK (check_resume (&s, 40e6, len, len + 2 * 400 + 3) == 0);
  return 0;
}

/* Whether a source of one 100-octet PPDU, with no fs given, plays it at its
   own bandwidth's clock, and at twice that with M = 2, in `us` each time:
   the rate it names, its M, and how long its samples last at that rate. */
static int
clock_ok (const dp_wfm_source_t *s, double bandwidth, double us)
{
  enum
  {
    N = 8000
  };
  int ok = dp_wfm_source_fs (s, 1.0) == bandwidth;
  for (unsigned m = 1; m <= 2; m++)
    {
      /* M = 1 at the rate the source itself names */
      const double fs = m == 1 ? dp_wfm_source_fs (s, 1.0) : 2.0 * bandwidth;
      size_t       n  = N;
      ok &= dp_wfm_source_oversample (s, fs, NULL) == m;
      cf *x = render (s, fs, N);
      if (!x)
        return 0;
      while (n && x[n - 1] == 0.0f)
        n--; /* its one PPDU, and then silence */
      free (x);
      ok &= n < N && fabs ((double)n / fs * 1e6 - us) < 1e-6 * us;
    }
  return ok;
}

/* The 20, 10 and 5 MHz clocks at all eight rates. At 10 MHz the preamble is
   32 us, SIGNAL 8 us and a Data symbol 8 us, and the N_DBPS are these
   (printed in ETSI EN 302 663 V1.3.1, annex C, tables C.1 and C.2, which
   describes IEEE 802.11-2016, so it isn't independent of it). At 20
   and 5 MHz they are those times scaled by the clock, which no source here
   prints for 5 MHz. The samples can't show a wrong clock: they are the same
   at one M. CONTROL: each source against the next clock's times fails. */
static int
test_each_clock_plays_every_rate_in_its_own_time (void)
{
  static const struct
  {
    int            constellation;
    dp_wlan_code_t code;
    unsigned       dbps;
  } rate[8] = { { 0, DP_WLAN_CODE_1_2, 24 },  { 0, DP_WLAN_CODE_3_4, 36 },
                { 1, DP_WLAN_CODE_1_2, 48 },  { 1, DP_WLAN_CODE_3_4, 72 },
                { 2, DP_WLAN_CODE_1_2, 96 },  { 2, DP_WLAN_CODE_3_4, 144 },
                { 3, DP_WLAN_CODE_2_3, 192 }, { 3, DP_WLAN_CODE_3_4, 216 } };
  static const double bw[3] = { 20e6, 10e6, 5e6 };
  for (int i = 0; i < 8; i++)
    {
      size_t n_sym = 1;
      while (n_sym * rate[i].dbps < 16 + 800 + 6)
        n_sym++;
      const double us10 = 32.0 + 8.0 + 8.0 * (double)n_sym;
      for (int b = 0; b < 3; b++)
        {
          const double    other = bw[(b + 1) % 3];
          dp_wfm_source_t s     = source ();
          s.wlan                = 0;
          s.constellation       = rate[i].constellation;
          s.code_rate           = (int)rate[i].code;
          s.bandwidth           = bw[b];
          s.data.len            = 800; /* one PPDU */
          DP_CHECK_MSG (clock_ok (&s, bw[b], us10 * 10e6 / bw[b]),
                        "a rate at its bandwidth's clock");
          DP_CHECK (!clock_ok (&s, other, us10 * 10e6 / other));
          s.bandwidth = other;
          DP_CHECK (!clock_ok (&s, bw[b], us10 * 10e6 / bw[b]));
        }
    }
  return 0;
}

/* The longest PSDU, 4095 octets, as the source's octets and as 4091 and the
   FCS, is the PPDU wlan builds from them: our own code against itself, so it
   holds the length and the packing, not the content.
   CONTROL: another last octet of the source's is another PPDU. */
static int
test_the_longest_psdu_renders (void)
{
  static uint8_t       lit[8 * DP_WLAN_PSDU_MAX], oct[DP_WLAN_PSDU_MAX];
  const dp_wlan_rate_t r54 = { 6u, DP_WLAN_CODE_3_4 };
  for (size_t k = 0; k < DP_WLAN_PSDU_MAX; k++)
    {
      oct[k] = (uint8_t)(k * 7u + k / 256u);
      for (unsigned j = 0; j < 8u; j++)
        lit[8u * k + j] = (oct[k] >> (7u - j)) & 1u;
    }
  for (int fcs = 0; fcs < 2; fcs++)
    {
      const size_t    n_oct = DP_WLAN_PSDU_MAX - (fcs ? 4u : 0u);
      uint8_t         psdu[DP_WLAN_PSDU_MAX];
      dp_wfm_source_t s = source ();
      s.wlan            = 54;
      s.mac             = fcs ? DP_WLAN_MAC_FCS : DP_WLAN_MAC_NONE;
      s.data_len        = 8 * n_oct;
      s.data            = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                          .len  = 8 * n_oct,
                                          .bits = lit };
      DP_REQUIRE (dp_wlan_mpdu ((dp_wlan_mac_t)s.mac, NULL, 0, oct, n_oct,
                                psdu, sizeof psdu)
                  == DP_WLAN_PSDU_MAX);
      const size_t len = dp_wlan_ppdu_len (
          dp_wlan_rate_n_sym (&r54, DP_WLAN_PSDU_MAX), 0, 1);
      cf *want = malloc (len * sizeof *want);
      DP_REQUIRE (want);
      DP_REQUIRE (dp_wlan_ppdu (dp_wlan_tables_standard (), &r54, psdu,
                                DP_WLAN_PSDU_MAX, 93, 0, 1, want, len)
                  == len);
      DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
      cf    *got = render (&s, 20e6, len);
      double e   = 0;
      DP_REQUIRE (got);
      DP_CHECK (rel_l2 (got, want, len, &e) < 1e-6 && e > 0.0);
      free (got);
      lit[8 * n_oct - 1] ^= 1u;
      got = render (&s, 20e6, len);
      DP_REQUIRE (got);
      DP_CHECK (rel_l2 (got, want, len, &e) > 1e-3);
      lit[8 * n_oct - 1] ^= 1u;
      free (got);
      free (want);
    }
  return 0;
}

/* Each key the renderer's triplet writes decides a restore on its own: the
   synth's geometry check (n_bits, n_out) must NOT be what refuses, so each
   row changes one key and keeps n_out. A short PSDU (10 octets) is one Data
   symbol at every rate from 18 Mb/s, so the rate, the constellation and the
   mac fit one n_out; a window and an M change the PPDU's length, which the
   gap pays back. The gap itself is not a key: it is n_out less the PPDU's
   length, so it cannot differ at an equal n_out and an equal rate, window,
   M, mac and bit count; those keys and the synth's own hold it. */
typedef struct
{
  const char *key;
  void (*edit) (dp_wfm_source_t *, size_t pad); /* pad: the gap to add back */
} key_row_t;

static size_t
ppdu_samples (const dp_wfm_source_t *s, unsigned m)
{
  const dp_wlan_rate_t r
      = { dp_wlan_n_bpsc (s->constellation), (dp_wlan_code_t)s->code_rate };
  const size_t n_oct
      = s->data_len / 8u + (s->mac == DP_WLAN_MAC_FCS ? 4u : 0u);
  return dp_wlan_ppdu_len (dp_wlan_rate_n_sym (&r, n_oct), (unsigned)s->window,
                           m);
}

static void
k_rate (dp_wfm_source_t *s, size_t p)
{
  (void)p;
  s->code_rate = DP_WLAN_CODE_2_3;
}
static void
k_cons (dp_wfm_source_t *s, size_t p)
{
  (void)p;
  s->constellation = 2;
}
static void
k_scr (dp_wfm_source_t *s, size_t p)
{
  (void)p;
  s->scrambler_init = 94;
}
static void
k_seed (dp_wfm_source_t *s, size_t p)
{
  (void)p;
  s->seed = 9;
}
static void
k_win (dp_wfm_source_t *s, size_t p)
{
  s->window = 4;
  s->gap -= p;
}
/* 14 octets against 10: one Data symbol either way, so the same n_out */
static void
k_mac (dp_wfm_source_t *s, size_t p)
{
  (void)p;
  s->mac = DP_WLAN_MAC_FCS;
}

static int
test_each_key_decides_a_restore_alone (void)
{
  /* 10 octets of data, 64-QAM 3/4 (54 Mb/s) as the base, scrambler 93,
     window 0, gap 100, M = 2 (fs 40 MHz, bandwidth 20 MHz) */
  uint8_t lit[160];
  for (size_t k = 0; k < 160; k++)
    lit[k] = bits_lit[k];
  dp_wfm_source_t base = source ();
  base.wlan            = 0;
  base.constellation   = 3;
  base.code_rate       = DP_WLAN_CODE_3_4;
  base.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .len = 160, .bits = lit };
  base.data_len              = 80;
  base.gap                   = 100;
  base.window                = 0;
  const size_t    n_base     = ppdu_samples (&base, 2) + base.gap;
  dp_wfm_source_t w4         = base;
  w4.window                  = 4;
  const size_t           pad = ppdu_samples (&w4, 2) - ppdu_samples (&base, 2);
  static const key_row_t rows[] = {
    { "code_rate", k_rate },     { "constellation", k_cons },
    { "scrambler_init", k_scr }, { "seed", k_seed },
    { "window", k_win },         { "mac", k_mac },
  };
  base.seed               = 5;
  dp_wfm_synth_state_t *a = dp_wfm_source_to_synth (&base, 40e6);
  DP_REQUIRE (a);
  cf *skip = malloc (50 * sizeof *skip);
  DP_REQUIRE (skip);
  dp_wfm_synth_steps (a, skip, 50);
  free (skip);
  const size_t nb   = dp_wfm_synth_state_bytes (a);
  uint8_t     *blob = malloc (nb);
  DP_REQUIRE (blob);
  dp_wfm_synth_get_state (a, blob);
  /* control: the same configuration accepts its own blob */
  dp_wfm_synth_state_t *same = dp_wfm_source_to_synth (&base, 40e6);
  DP_REQUIRE (same && dp_wfm_synth_set_state (same, blob) == DP_OK);
  dp_wfm_synth_destroy (same);
  for (size_t k = 0; k < sizeof rows / sizeof *rows; k++)
    {
      dp_wfm_source_t o = base;
      rows[k].edit (&o, pad);
      /* the row differs in its key only: the frame's geometry is the same,
         so the synth's own n_bits / n_out keys do not refuse it */
      if (ppdu_samples (&o, 2) + o.gap != n_base)
        DP_TEST_ERR ("%s: n_out moved", rows[k].key);
      DP_CHECK (ppdu_samples (&o, 2) + o.gap == n_base);
      DP_CHECK (o.data_len == base.data_len);
      dp_wfm_synth_state_t *c = dp_wfm_source_to_synth (&o, 40e6);
      if (!c)
        DP_TEST_ERR ("%s: not built", rows[k].key);
      DP_REQUIRE (c);
      if (dp_wfm_synth_set_state (c, blob) != DP_ERR_INVALID)
        DP_TEST_ERR ("%s: blob accepted", rows[k].key);
      DP_CHECK (dp_wfm_synth_set_state (c, blob) == DP_ERR_INVALID);
      dp_wfm_synth_destroy (c);
    }
  /* the oversampling, at the same n_out: M = 1 with the gap that pays back
     the PPDU's extra length at M = 2 */
  dp_wfm_source_t m1 = base;
  m1.gap = base.gap + ppdu_samples (&base, 2) - ppdu_samples (&base, 1);
  DP_CHECK (ppdu_samples (&m1, 1) + m1.gap == n_base);
  dp_wfm_synth_state_t *c = dp_wfm_source_to_synth (&m1, 20e6);
  DP_REQUIRE (c);
  DP_CHECK (dp_wfm_synth_set_state (c, blob) == DP_ERR_INVALID);
  dp_wfm_synth_destroy (c);
  free (blob);
  dp_wfm_synth_destroy (a);
  return 0;
}

/* The one-sample step plays what the block path does, sample for sample. */
static int
test_step_is_steps (void)
{
  dp_wfm_source_t       s    = source ();
  const size_t          n    = 400;
  cf                   *want = render (&s, 20e6, n);
  dp_wfm_synth_state_t *syn  = dp_wfm_source_to_synth (&s, 20e6);
  DP_REQUIRE (want && syn);
  for (size_t i = 0; i < n; i++)
    DP_CHECK (dp_wfm_synth_step (syn) == want[i]);
  free (want);
  dp_wfm_synth_destroy (syn);
  return 0;
}

/* A C caller that skips the validator and hands a refused source to the
   attach gets -1, and a synth it can destroy. */
static int
test_the_attach_refuses_what_the_validator_refuses (void)
{
  dp_wfm_source_t s         = source ();
  s.wlan                    = 7;
  dp_wfm_synth_state_t *syn = dp_wfm_synth_create (
      DP_WFM_SYNTH_FRAMES, 20e6, 0.0, 100.0, 0, 1u, 1, 0, 0, 0, 0.0);
  DP_REQUIRE (syn != NULL);
  DP_CHECK (dp_wfm_source_attach_ofdm (syn, &s, 20e6, 1u) == -1);
  /* another type is no work at all */
  s.type = DP_WFM_SYNTH_TONE;
  DP_CHECK (dp_wfm_source_attach_ofdm (syn, &s, 20e6, 1u) == 0);
  dp_wfm_synth_destroy (syn);
  return 0;
}

/* A data file that is there at validation and gone at build refuses the
   build, on the standalone bridge and the composer's own, rather than
   playing silence. */
static int
test_a_data_file_gone_between_validation_and_build (void)
{
  static const char path[] = "wfm_ofdm_bridge_data.bin";
  FILE             *f      = fopen (path, "wb");
  DP_REQUIRE (f != NULL);
  DP_REQUIRE (fwrite (octets, 1, 100, f) == 100);
  fclose (f);
  dp_wfm_source_t s = source ();
  s.data            = (dp_wfm_seq_t){ 0 };
  s.data_from_file  = path;
  s.data_len        = 800;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  dp_wfm_synth_state_t *ok = dp_wfm_source_to_synth (&s, 20e6);
  DP_CHECK (ok != NULL);
  dp_wfm_synth_destroy (ok);
  /* the file's bytes are the PSDU's octets: the render is the PPDU wlan
     builds from them (a file unpacks most significant bit first) */
  const dp_wlan_rate_t r36 = { 4u, DP_WLAN_CODE_3_4 };
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_NONE, 0u, 1u) == 0);
  remove (path);
  DP_CHECK (dp_wfm_source_to_synth (&s, 20e6) == NULL);
  DP_CHECK (dp_wfm_compose_build_synth (&s, 20e6, 0, 0.0, 100.0, 0.0, 0, 0, 0)
            == NULL);
  return 0;
}

/* The MAC header is a key of its own: the same n_out and the same rate, the
   header differing in one bit, refuses the other's blob (the header is in the
   PSDU, so a restore into another header would re-render another PPDU). */
static int
test_the_mac_header_is_a_key (void)
{
  uint8_t lit[160], hb2[240];
  for (size_t k = 0; k < 160; k++)
    lit[k] = bits_lit[k];
  memcpy (hb2, hdr_bits, sizeof hb2);
  hb2[7] ^= 1u; /* the last bit of the first octet */
  dp_wfm_source_t a = source ();
  a.wlan            = 0;
  a.constellation   = 3;
  a.code_rate       = DP_WLAN_CODE_3_4;
  a.data
      = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL, .len = 160, .bits = lit };
  a.data_len              = 80;
  a.mac                   = DP_WLAN_MAC_DATA;
  a.mac_header            = (dp_wfm_seq_t){ .kind = DP_WFM_SEQ_LITERAL,
                                            .len  = 8u * 24u,
                                            .bits = hdr_bits };
  dp_wfm_source_t b       = a;
  b.mac_header.bits       = hb2;
  dp_wfm_synth_state_t *x = dp_wfm_source_to_synth (&a, 20e6);
  dp_wfm_synth_state_t *y = dp_wfm_source_to_synth (&b, 20e6);
  dp_wfm_synth_state_t *z = dp_wfm_source_to_synth (&a, 20e6);
  DP_REQUIRE (x && y && z);
  cf skip[30];
  dp_wfm_synth_steps (x, skip, 30);
  const size_t nb   = dp_wfm_synth_state_bytes (x);
  uint8_t     *blob = malloc (nb);
  DP_REQUIRE (nb != 0 && blob);
  dp_wfm_synth_get_state (x, blob);
  DP_CHECK (dp_wfm_synth_state_bytes (y) == nb);
  DP_CHECK (dp_wfm_synth_set_state (z, blob) == DP_OK); /* the control */
  DP_CHECK (dp_wfm_synth_set_state (y, blob) == DP_ERR_INVALID);
  free (blob);
  dp_wfm_synth_destroy (x);
  dp_wfm_synth_destroy (y);
  dp_wfm_synth_destroy (z);
  return 0;
}

/* The default window: a source nobody gave a window renders with the
   100 ns default, `2 * fs / bandwidth` samples, which is what
   wlan's own default gives at the same M; an explicit 0 stays rectangular. */
static int
test_the_default_window_is_the_standards_100_ns (void)
{
  const dp_wlan_rate_t  r36 = { 4u, DP_WLAN_CODE_3_4 };
  dp_wfm_source_t       s   = source ();
  const dp_wfm_source_t d   = DP_WFM_SOURCE_DEFAULTS;
  DP_CHECK (d.window == DP_WFM_WINDOW_UNSET); /* the manifest default */
  s.window = d.window;
  /* the count, at each M the faces can reach: 2 M, by fs / bandwidth */
  DP_CHECK (dp_wfm_source_window (&s, 20e6) == 2u);
  DP_CHECK (dp_wfm_source_window (&s, 40e6) == 4u);
  DP_CHECK (dp_wfm_source_window (&s, 20e6 * 128.0) == 256u);
  /* above 128 there is no count either: the bound is the constructor's */
  DP_CHECK (dp_wfm_source_window (&s, 20e6 * 129.0) == DP_WFM_WINDOW_UNSET);
  s.bandwidth = 5e6;
  DP_CHECK (dp_wfm_source_window (&s, 20e6) == 8u); /* M = 4 */
  s.bandwidth = 0.0;                                /* the preset's 20 MHz */
  DP_CHECK (dp_wfm_source_window (&s, 40e6) == 4u);
  /* a count is returned as it is, 0 included: the rectangular window */
  s.window = 0;
  DP_CHECK (dp_wfm_source_window (&s, 40e6) == 0u);
  s.window = 3;
  DP_CHECK (dp_wfm_source_window (&s, 40e6) == 3u);
  /* a source that is not ofdm renders with no window, at any rate */
  {
    dp_wfm_source_t t = DP_WFM_SOURCE_DEFAULTS;
    t.type            = DP_WFM_SYNTH_TONE;
    DP_CHECK (dp_wfm_source_window (&t, 20e6) == 0u);
    DP_CHECK (dp_wfm_source_window (&t, 40e6) == 0u);
    DP_CHECK (dp_wfm_source_window (&t, 1e6) == 0u);
  }
  /* no whole M: no count, left for the fs rule to refuse by its sentence */
  s.window = DP_WFM_WINDOW_UNSET;
  DP_CHECK (dp_wfm_source_window (&s, 30e6) == DP_WFM_WINDOW_UNSET);
  const char *why = dp_wfm_source_to_synth_error (&s, 30e6);
  DP_CHECK (why && strstr (why, "fs must be an integer multiple"));
  /* never the range sentence: the sentinel is not a count above 80 M */
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6) == NULL);
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 20e6 * 128.0) == NULL);

  /* the render is wlan's PPDU at that window, at M = 1, 2 and 4 */
  s.wlan = 36;
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_NONE,
                          dp_wlan_window_resolve (DP_WLAN_WINDOW_STANDARD, 1u),
                          1u)
            == 0);
  DP_CHECK (check_render (&s, 40e6, &r36, DP_WLAN_MAC_NONE,
                          dp_wlan_window_resolve (DP_WLAN_WINDOW_STANDARD, 2u),
                          2u)
            == 0);
  s.wlan          = 0;
  s.bandwidth     = 5e6;
  s.constellation = 2;
  s.code_rate     = DP_WLAN_CODE_3_4;
  DP_CHECK (check_render (&s, 20e6, &r36, DP_WLAN_MAC_NONE,
                          dp_wlan_window_resolve (DP_WLAN_WINDOW_STANDARD, 4u),
                          4u)
            == 0);
  /* negative control: that is not the rectangular PPDU. The window adds `2 M`
     samples, and the same count rendered at 0 differs. */
  s.bandwidth     = 0.0;
  s.constellation = DP_WLAN_CONSTELLATION_AUTO;
  s.code_rate     = DP_WLAN_CODE_AUTO;
  s.wlan          = 36;
  size_t len0     = 0;
  cf    *rect     = reference (&r36, DP_WLAN_MAC_NONE, s.data_len / 8u, 0,
                               s.scrambler_init, 0u, 1u, &len0);
  cf    *def      = rect ? render (&s, 20e6, len0) : NULL;
  DP_REQUIRE (rect && def);
  double e;
  DP_CHECK (rel_l2 (def, rect, len0, &e) > 1e-3);
  free (rect);
  free (def);

  /* a C caller that zero-fills a source gets 0, the rectangular window, by
     its own spelling */
  const dp_wfm_source_t from = source ();
  dp_wfm_source_t       z;
  memset (&z, 0, sizeof z);
  z.type           = from.type;
  z.snr            = from.snr;
  z.data           = from.data;
  z.data_len       = from.data_len;
  z.scrambler_init = from.scrambler_init;
  /* its zeros are values too: the pair bpsk 1/2 and mac none, so wlan
     beside them is a second spelling of the rate, refused. A zero-filling
     caller names the pair (or starts from DP_WFM_SOURCE_DEFAULTS, whose pair
     is auto). */
  z.wlan = 36;
  why    = dp_wfm_source_to_synth_error (&z, 20e6);
  DP_CHECK (why && strstr (why, "is a spelling of constellation"));
  z.wlan          = 0;
  z.constellation = 2;
  z.code_rate     = DP_WLAN_CODE_3_4;
  DP_CHECK (z.window == 0u); /* nobody set it: the struct's own zero */
  DP_CHECK (check_render (&z, 20e6, &r36, DP_WLAN_MAC_NONE, 0u, 1u) == 0);

  /* a window on another type is still refused; the unset one is not */
  dp_wfm_source_t b = DP_WFM_SOURCE_DEFAULTS;
  b.type            = DP_WFM_SYNTH_BPSK;
  DP_CHECK (dp_wfm_source_error (&b) == NULL);
  b.window = 4;
  why      = dp_wfm_source_error (&b);
  DP_CHECK (why && strstr (why, "are fields of an ofdm source"));
  return 0;
}

/* The zero-config source: type ofdm and nothing else (but a fixed scrambler
   state, so the test can build the same PPDU) renders wlan's 36 Mb/s PPDU
   of the default payload, pn:768:15, with its FCS appended, at the
   bandwidth's own rate: what dp_wfm_source_ofdm_defaults decides. Each
   default is held by the one control that fails without it. */
static int
test_the_zero_config_source_is_36_mbps_with_its_fcs (void)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.window          = 0;
  s.scrambler_init  = 93;
  /* the payload: 96 octets of the default PN15 Field, MSB first */
  const dp_wfm_seq_t pn
      = { .kind = DP_WFM_SEQ_PN, .len = 768u, .reg_bits = 15u };
  uint8_t pbits[768], body[96], psdu[100];
  DP_REQUIRE (dp_wfm_seq_bits (&pn, pbits, 768u) == 768u);
  for (size_t k = 0; k < 96; k++)
    {
      body[k] = 0;
      for (unsigned j = 0; j < 8u; j++)
        body[k] = (uint8_t)(body[k] | (pbits[8u * k + j] << (7u - j)));
    }
  DP_REQUIRE (
      dp_wlan_mpdu (DP_WLAN_MAC_FCS, NULL, 0, body, 96, psdu, sizeof psdu)
      == 100u); /* Annex I's PSDU length */
  dp_wlan_rate_t r36;
  DP_REQUIRE (dp_wlan_rate_from_mbps (dp_wlan_tables_standard (),
                                      DP_WLAN_MBPS_DEFAULT, &r36));
  const size_t len = dp_wlan_ppdu_len (dp_wlan_rate_n_sym (&r36, 100), 0u, 1u);
  cf          *want = malloc (len * sizeof *want);
  DP_REQUIRE (want);
  DP_REQUIRE (dp_wlan_ppdu (dp_wlan_tables_standard (), &r36, psdu, 100, 93u,
                            0u, 1u, want, len)
              == len);
  /* fs 1.0, the segment's default, is read as the 20 MHz bandwidth */
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  cf *got = render (&s, 1.0, len);
  DP_REQUIRE (got);
  double e;
  DP_CHECK (rel_l2 (got, want, len, &e) < 1e-6 && e > 0.0);
  free (got);
  /* controls: each old default renders another signal */
  dp_wfm_source_t o = s;
  o.mac             = DP_WLAN_MAC_NONE; /* no FCS: another PSDU */
  got               = render (&o, 1.0, len);
  DP_REQUIRE (got);
  DP_CHECK (rel_l2 (got, want, len, &e) > 1e-3);
  free (got);
  o               = s;
  o.constellation = 0; /* v0.85.0's default pair, bpsk 1/2: 6 Mb/s */
  o.code_rate     = DP_WLAN_CODE_1_2;
  got             = render (&o, 1.0, len);
  DP_REQUIRE (got);
  DP_CHECK (rel_l2 (got, want, len, &e) > 1e-3);
  free (got);
  free (want);
  return 0;
}

/* The subcarriers of SIGNAL and the first `n_sym` Data symbols of `x` that
   aren't the reference's for this PSDU, rate and state, pilots included. */
static size_t
preset_errors (const cf *x, unsigned m, const ref_rate_t *R,
               const uint8_t *psdu, size_t len, unsigned state, size_t n_sym)
{
  ref_ppdu_t f = ref_ppdu (R, psdu, len, state);
  size_t     bad_p;
  if (f.n_sym > n_sym)
    f.n_sym = n_sym;
  const size_t bad = grid_errors (x, m, &f, &REF_PILOTS, 0, &bad_p);
  ref_free (&f);
  return bad + bad_p;
}

/* Every preset, with wlan = N and nothing else set (wlan = 0 is the bare
   source, 36 Mb/s), against the reference chain of dp_wlan_ref_test.h. A
   match with the pair given explicitly couldn't show that both are wrong.

   The PSDU is the default payload, 96 octets of pn:768:15 (wfmgen's own
   Field, so the library's bits), with the reference's FCS. The scrambler
   state is the one the default draws from seed 0 for PPDU 0. Both rules, and
   the FCS being appended at all, are wfmgen's own and no standard's. The
   default 2 M window is in the samples: it reaches no 64 M samples read here
   (wlan's limits), but the L-STF's start, which is read from 32 M on.

   CONTROLS, each the same comparison with one thing changed, over SIGNAL
   and the first Data symbol: another rate, no FCS, 95 octets of payload,
   and the next scrambler state. */
static int
test_each_preset_is_the_reference_chain (void)
{
  const dp_wfm_seq_t pn
      = { .kind = DP_WFM_SEQ_PN, .len = 768u, .reg_bits = 15u };
  uint8_t bits[768], psdu[100] = { 0 };
  DP_REQUIRE (dp_wfm_seq_bits (&pn, bits, 768u) == 768u);
  for (size_t i = 0; i < 768; i++)
    psdu[i / 8] = (uint8_t)(psdu[i / 8] | (bits[i] << (7u - i % 8u)));
  const uint32_t fcs = ref_fcs (psdu, 96);
  for (unsigned i = 0; i < 4; i++)
    psdu[96 + i] = (uint8_t)(fcs >> (8u * i));
  /* 95 octets and their own FCS */
  uint8_t short_psdu[99];
  memcpy (short_psdu, psdu, 95);
  const uint32_t fcs95 = ref_fcs (psdu, 95);
  for (unsigned i = 0; i < 4; i++)
    short_psdu[95 + i] = (uint8_t)(fcs95 >> (8u * i));

  const uint64_t seed = 0, frame = 0;
  uint64_t       h     = dp_hash64 (DP_HASH64_INIT, &seed, sizeof seed);
  h                    = dp_hash64 (h, &frame, sizeof frame);
  const unsigned state = 1u + (unsigned)(h % 127u);

  for (int q = 0; q < 9; q++)
    for (unsigned m = 1; m <= 2; m++)
      {
        /* q = 8 is the bare source */
        const ref_rate_t *R  = &REF_RATES[q < 8 ? q : 5];
        const double      fs = m == 1 ? 1.0 : 40e6; /* 1.0: the segment's own
                                                       default, read as 20 MHz */
        dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
        s.type            = DP_WFM_SYNTH_FRAMES;
        s.wlan            = q < 8 ? (int)R->mbps : 0;
        DP_REQUIRE (R->mbps == 36 || q < 8);
        const size_t n_sym = ref_n_sym (R, 100);
        const size_t end   = m * (400 + 80 * n_sym);
        const size_t n     = end + 2 * m + 40;
        cf          *x     = render (&s, fs, n);
        DP_REQUIRE (x);
        const int before = dp_test_fails_;
        DP_CHECK_MSG (preset_errors (x, m, R, psdu, 100, state, n_sym) == 0
                          && training_errors (x, m, 0, TRAIN_PRINTED, 32) == 0
                          && training_errors (x, m, 1, TRAIN_PRINTED, 0) == 0,
                      "the preset's samples against the reference chain");
        /* the 2 M-sample tail, then nothing: no symbol more */
        int tail = 0, after = 0;
        for (size_t i = end; i < n; i++)
          if (x[i] != 0)
            {
              tail |= i < end + 2 * m;
              after |= i >= end + 2 * m;
            }
        DP_CHECK_MSG (tail && !after, "the preset ends after its tail");
        const ref_rate_t *O = &REF_RATES[((q < 8 ? q : 5) + 1) % 8];
        DP_CHECK (preset_errors (x, m, O, psdu, 100, state, 1) > 0);
        DP_CHECK (preset_errors (x, m, R, psdu, 96, state, 1) > 0);
        DP_CHECK (preset_errors (x, m, R, short_psdu, 99, state, 1) > 0);
        DP_CHECK (preset_errors (x, m, R, psdu, 100, state % 127u + 1u, 1)
                  > 0);
        if (dp_test_fails_ != before)
          printf ("  preset %d, M = %u\n", s.wlan, m);
        free (x);
      }
  return 0;
}

/* What a source renders with reads back as that, never auto, through the
   getters a Synth's properties call; and resolving a resolved source
   changes nothing, so a composer's own segments compose again. */
static int
test_the_defaults_read_back_resolved_and_resolve_once (void)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  DP_CHECK (s.constellation == DP_WLAN_CONSTELLATION_AUTO);
  DP_CHECK (dp_wfm_source_constellation (&s, 1.0) == 2); /* qam16 */
  DP_CHECK (dp_wfm_source_code_rate (&s, 1.0) == DP_WLAN_CODE_3_4);
  DP_CHECK (dp_wfm_source_mac (&s, 1.0) == DP_WLAN_MAC_FCS);
  s.wlan = 54; /* the pair wlan names */
  DP_CHECK (dp_wfm_source_constellation (&s, 1.0) == 3);
  DP_CHECK (dp_wfm_source_code_rate (&s, 1.0) == DP_WLAN_CODE_3_4);
  /* resolve, then resolve again */
  s.wlan = 0;
  dp_wfm_source_t r1, r2;
  double          f1, f2;
  DP_REQUIRE (dp_wfm_source_ofdm_defaults (&s, 1.0, &r1, &f1) == NULL);
  DP_CHECK (r1.constellation == 2 && r1.code_rate == DP_WLAN_CODE_3_4);
  DP_CHECK (r1.mac == DP_WLAN_MAC_FCS && f1 == 20e6);
  DP_CHECK (r1.data.kind == DP_WFM_SEQ_PN && r1.data.len == 768u);
  DP_REQUIRE (dp_wfm_source_ofdm_defaults (&r1, f1, &r2, &f2) == NULL);
  DP_CHECK (memcmp (&r1, &r2, sizeof r1) == 0 && f2 == f1);
  /* a wlan source keeps its pair unset, so it resolves again too */
  s.wlan = 36;
  DP_REQUIRE (dp_wfm_source_ofdm_defaults (&s, 1.0, &r1, &f1) == NULL);
  DP_CHECK (r1.constellation == DP_WLAN_CONSTELLATION_AUTO);
  DP_CHECK (dp_wfm_source_ofdm_defaults (&r1, f1, &r2, &f2) == NULL);
  /* a pair that does not resolve, forced through the struct (a live
     object's half pair, a bad index, a rate beside a pair): each half reads
     as stored when it is a value, and the default's where it is auto or no
     value, so a read agrees with a write and auto is never read. The given
     halves are not the default's, so masking cannot pass for a read-back. */
  static const struct
  {
    int c, r, wlan, want_c, want_r;
  } stuck[] = {
    { 0, DP_WLAN_CODE_AUTO, 0, 0,
      DP_WLAN_CODE_3_4 }, /* bpsk given: (bpsk, 3/4) */
    { DP_WLAN_CONSTELLATION_AUTO, DP_WLAN_CODE_5_6, 0, 2, DP_WLAN_CODE_5_6 },
    { 1, DP_WLAN_CODE_1_2, 36, 1, DP_WLAN_CODE_1_2 }, /* wlan beside a pair */
    { DP_WLAN_CONSTELLATION_AUTO, DP_WLAN_CODE_AUTO, 7, 2, DP_WLAN_CODE_3_4 },
    { 9, 6, 0, 2, DP_WLAN_CODE_3_4 }, /* no values: the default's */
  };
  for (size_t i = 0; i < sizeof stuck / sizeof *stuck; i++)
    {
      dp_wfm_source_t x = s;
      x.wlan            = stuck[i].wlan;
      x.constellation   = stuck[i].c;
      x.code_rate       = stuck[i].r;
      const int gc      = dp_wfm_source_constellation (&x, 1.0);
      const int gr      = dp_wfm_source_code_rate (&x, 1.0);
      if (gc != stuck[i].want_c || gr != stuck[i].want_r)
        DP_TEST_ERR ("stuck %zu: read (%d, %d)", i, gc, gr);
      DP_CHECK (gc == stuck[i].want_c && gr == stuck[i].want_r);
    }
  /* (qam16, 5/6) reads as written, and is refused at build as a whole
     pair Table 17-6 lacks is */
  {
    dp_wfm_source_t x = s;
    x.wlan            = 0;
    x.constellation   = 2;
    x.code_rate       = DP_WLAN_CODE_5_6;
    DP_CHECK (dp_wfm_source_constellation (&x, 1.0) == 2);
    DP_CHECK (dp_wfm_source_code_rate (&x, 1.0) == DP_WLAN_CODE_5_6);
    const char *why = dp_wfm_source_to_synth_error (&x, 20e6);
    DP_CHECK (why && strstr (why, "no SIGNAL RATE bits"));
  }
  {
    dp_wfm_source_t x = s;
    x.mac             = 7; /* no mode: read as the default's, never auto */
    DP_CHECK (dp_wfm_source_mac (&x, 1.0) == DP_WLAN_MAC_FCS);
  }
  /* another type reads back what it holds: auto unless set */
  {
    dp_wfm_source_t t = DP_WFM_SOURCE_DEFAULTS; /* a tone */
    DP_CHECK (dp_wfm_source_constellation (&t, 1.0)
              == DP_WLAN_CONSTELLATION_AUTO);
    DP_CHECK (dp_wfm_source_code_rate (&t, 1.0) == DP_WLAN_CODE_AUTO);
    DP_CHECK (dp_wfm_source_mac (&t, 1.0) == DP_WLAN_MAC_AUTO);
  }
  /* another type is copied as it is */
  s.type = DP_WFM_SYNTH_BPSK;
  s.wlan = 0;
  DP_REQUIRE (dp_wfm_source_ofdm_defaults (&s, 1.0, &r1, &f1) == NULL);
  DP_CHECK (memcmp (&s, &r1, sizeof s) == 0 && f1 == 1.0);
  return 0;
}

/* A blob of v0.85.0's default (bpsk, 1/2, none: what an old default source
   was) is refused by a zero-config source, never reinterpreted as it. */
static int
test_a_blob_of_the_old_defaults_is_refused (void)
{
  dp_wfm_source_t s       = DP_WFM_SOURCE_DEFAULTS;
  s.type                  = DP_WFM_SYNTH_FRAMES;
  s.snr                   = 100.0;
  dp_wfm_source_t old     = s;
  old.constellation       = 0;
  old.code_rate           = DP_WLAN_CODE_1_2;
  old.mac                 = DP_WLAN_MAC_NONE;
  dp_wfm_synth_state_t *a = dp_wfm_source_to_synth (&old, 20e6);
  DP_REQUIRE (a);
  cf skip[50];
  dp_wfm_synth_steps (a, skip, 50);
  const size_t nb   = dp_wfm_synth_state_bytes (a);
  uint8_t     *blob = malloc (nb);
  DP_REQUIRE (blob);
  dp_wfm_synth_get_state (a, blob);
  dp_wfm_synth_state_t *b = dp_wfm_source_to_synth (&s, 20e6);
  DP_REQUIRE (b);
  DP_CHECK (dp_wfm_synth_set_state (b, blob) == DP_ERR_INVALID);
  /* control: the zero-config source accepts its own */
  dp_wfm_synth_state_t *c = dp_wfm_source_to_synth (&s, 20e6);
  DP_REQUIRE (c);
  dp_wfm_synth_steps (b, skip, 50);
  uint8_t *own = malloc (dp_wfm_synth_state_bytes (b));
  DP_REQUIRE (own);
  dp_wfm_synth_get_state (b, own);
  DP_CHECK (dp_wfm_synth_set_state (c, own) == DP_OK);
  free (own);
  free (blob);
  dp_wfm_synth_destroy (a);
  dp_wfm_synth_destroy (b);
  dp_wfm_synth_destroy (c);
  return 0;
}

/* The fs rule reads the default, 1.0, as unset, which is safe only while no
   bandwidth ofdm takes makes 1.0 a legal fs: for each M the bandwidth
   1.0 / M is the one that would, and the validator must refuse it. A new
   bandwidth that made 1.0 legal turns this red, because the rule would then
   silently change a valid request. */
static int
test_no_bandwidth_makes_the_default_fs_legal (void)
{
  /* one default: a segment's and a Synth's are the same number */
  const dp_wfm_segment_t g = DP_WFM_SEGMENT_DEFAULTS;
  DP_CHECK (g.fs == DP_WFM_SEGMENT_FS_DEFAULT);
  DP_CHECK (DP_WFM_SYNTH_FS_DEFAULT == DP_WFM_SEGMENT_FS_DEFAULT);
  for (unsigned m = 1; m <= DP_WLAN_OVERSAMPLE_MAX; m++)
    {
      dp_wfm_source_t s = source ();
      s.wlan            = 0;
      s.constellation   = 2;
      s.code_rate       = DP_WLAN_CODE_3_4;
      s.bandwidth       = DP_WFM_SEGMENT_FS_DEFAULT / m;
      const char *why   = dp_wfm_source_error (&s);
      if (!why)
        DP_TEST_ERR ("bandwidth %g makes the default fs legal at M = %u",
                     s.bandwidth, m);
      DP_CHECK (why != NULL);
    }
  /* the consequence, stated: an explicit 1.0 resolves to the bandwidth, and
     renders what the bandwidth's own rate does */
  dp_wfm_source_t s = source ();
  dp_wfm_source_t r;
  double          f = 0;
  DP_CHECK (dp_wfm_source_ofdm_defaults (&s, 1.0, &r, &f) == NULL);
  DP_CHECK (f == 20e6);
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  cf *a = render (&s, 1.0, 400);
  cf *b = render (&s, 20e6, 400);
  DP_REQUIRE (a && b);
  DP_CHECK (memcmp (a, b, 400 * sizeof *a) == 0);
  free (a);
  free (b);
  /* every other fs that is no whole multiple is refused, 1e6 among them:
     it was a Synth's default and read as unset until #3592 */
  static const double other[] = { 1e6, 2.0, 1.5e6, 30e6, 2e6 };
  for (size_t i = 0; i < sizeof other / sizeof *other; i++)
    {
      const char *why = dp_wfm_source_to_synth_error (&s, other[i]);
      DP_CHECK (why && strstr (why, "fs must be an integer multiple"));
    }
  return 0;
}

/* The rate an ofdm source and its segment READ, which is the rate they
   render at: the default reads as the bandwidth, any other fs as given,
   and a tone keeps its own. The segment asks every source in any order,
   and reads its given fs when two ofdm sources name differing rates (the
   composer refuses that segment). Rejects a read of the stored default,
   which is what a Synth and a Segment read before the read-backs. */
static int
test_the_read_back_fs_is_the_rate_rendered_at (void)
{
  dp_wfm_source_t o = source (), t = DP_WFM_SOURCE_DEFAULTS;
  DP_CHECK (dp_wfm_source_fs (&o, DP_WFM_SEGMENT_FS_DEFAULT) == 20e6);
  DP_CHECK (dp_wfm_source_fs (&t, DP_WFM_SEGMENT_FS_DEFAULT) == 1.0);
  DP_CHECK (dp_wfm_source_fs (&o, 1e6) == 1e6);
  DP_CHECK (dp_wfm_source_fs (&o, 40e6) == 40e6);
  dp_wfm_source_t h = o; /* half a pair: the rate needs none */
  h.wlan            = 0;
  h.constellation   = 0;
  h.code_rate       = DP_WLAN_CODE_AUTO;
  DP_CHECK (dp_wfm_source_fs (&h, 1.0) == 20e6);
  dp_wfm_source_t n = o;
  n.bandwidth       = 10e6;
  n.wlan            = 0;
  DP_CHECK (dp_wfm_source_fs (&n, 1.0) == 10e6);

  /* a segment: every order of [tone, ofdm] reads the bandwidth */
  dp_wfm_source_t  pair[2] = { t, o };
  dp_wfm_segment_t g       = DP_WFM_SEGMENT_DEFAULTS;
  g.sources                = pair;
  g.n_sources              = 2;
  DP_CHECK (dp_wfm_segment_fs (&g, 1.0) == 20e6);
  pair[0] = o;
  pair[1] = t;
  DP_CHECK (dp_wfm_segment_fs (&g, 1.0) == 20e6);
  DP_CHECK (dp_wfm_segment_fs (&g, 40e6) == 40e6);
  /* two that disagree read the fs given, and the composer refuses them */
  pair[1] = n;
  DP_CHECK (dp_wfm_segment_fs (&g, 1.0) == 1.0);
  DP_CHECK (dp_wfm_scene_error (&g, 1, 0, 0) != NULL);
  g.n_sources = 0;
  DP_CHECK (dp_wfm_segment_fs (&g, 1.0) == 1.0);
  return 0;
}

/* A live ofdm source's pair stays whole through every setter
   (dp_wfm_source_set_constellation()'s table): a half beside an auto other
   fixes the other at its read, in either order; auto returns both halves;
   a half beside wlan and wlan beside a given pair are each refused with
   the struct untouched; a pair the table lacks is written and refused at
   build; another type stores a half as given. */
static int
test_a_live_pair_stays_whole (void)
{
  dp_wfm_source_t o = DP_WFM_SOURCE_DEFAULTS;
  o.type            = DP_WFM_SYNTH_FRAMES;
  o.wlan            = 0;

  /* either order: the other half is fixed at the default pair's */
  dp_wfm_source_t a = o;
  DP_CHECK (dp_wfm_source_set_constellation (&a, 0) == NULL);
  DP_CHECK (a.constellation == 0 && a.code_rate == DP_WLAN_CODE_3_4);
  DP_CHECK (dp_wfm_source_error (&a) == NULL); /* whole: it builds */
  dp_wfm_source_t b = o;
  DP_CHECK (dp_wfm_source_set_code_rate (&b, DP_WLAN_CODE_1_2) == NULL);
  DP_CHECK (b.code_rate == DP_WLAN_CODE_1_2 && b.constellation == 2);
  DP_CHECK (dp_wfm_source_error (&b) == NULL);

  /* auto is the pair's: a given pair, one half to auto, both stored auto
     and read as the default pair; then a half fixes the other at its
     read (3/4), not at the 1/2 it held before */
  dp_wfm_source_t p = o;
  p.constellation   = 0;
  p.code_rate       = DP_WLAN_CODE_1_2;
  DP_CHECK (dp_wfm_source_set_code_rate (&p, DP_WLAN_CODE_AUTO) == NULL);
  DP_CHECK (p.constellation == DP_WLAN_CONSTELLATION_AUTO
            && p.code_rate == DP_WLAN_CODE_AUTO);
  DP_CHECK (dp_wfm_source_constellation (&p, 1.0) == 2
            && dp_wfm_source_code_rate (&p, 1.0) == DP_WLAN_CODE_3_4);
  DP_CHECK (dp_wfm_source_set_constellation (&p, 1) == NULL);
  DP_CHECK (p.constellation == 1 && p.code_rate == DP_WLAN_CODE_3_4);

  /* a half beside wlan: refused, untouched */
  dp_wfm_source_t w = o, w0;
  w.wlan            = 54;
  w0                = w;
  const char *why   = dp_wfm_source_set_constellation (&w, 0);
  DP_CHECK (why && strstr (why, "the rate is set by wlan") != NULL);
  DP_CHECK (memcmp (&w, &w0, sizeof w) == 0);
  why = dp_wfm_source_set_code_rate (&w, DP_WLAN_CODE_1_2);
  DP_CHECK (why && strstr (why, "the rate is set by wlan") != NULL);
  DP_CHECK (memcmp (&w, &w0, sizeof w) == 0);
  /* auto beside wlan is the pair it already is: written */
  DP_CHECK (dp_wfm_source_set_code_rate (&w, DP_WLAN_CODE_AUTO) == NULL);

  /* wlan beside a given pair: refused, untouched; 0 always written */
  dp_wfm_source_t g = o, g0;
  g.constellation   = 0;
  g.code_rate       = DP_WLAN_CODE_1_2;
  g0                = g;
  why               = dp_wfm_source_set_wlan (&g, 54);
  DP_CHECK (why
            && strstr (why, "the rate is set by constellation and code_rate")
                   != NULL);
  DP_CHECK (memcmp (&g, &g0, sizeof g) == 0);
  DP_CHECK (dp_wfm_source_set_wlan (&g, 0) == NULL && g.wlan == 0);

  /* a given pair the table lacks: written, refused at build */
  dp_wfm_source_t q = o;
  q.constellation   = 2;
  q.code_rate       = DP_WLAN_CODE_3_4;
  DP_CHECK (dp_wfm_source_set_code_rate (&q, DP_WLAN_CODE_5_6) == NULL);
  DP_CHECK (q.constellation == 2 && q.code_rate == DP_WLAN_CODE_5_6);
  why = dp_wfm_source_error (&q);
  DP_CHECK (why && strstr (why, "no SIGNAL RATE bits") != NULL);

  /* another type: stored as given, the other half left alone */
  dp_wfm_source_t t = DP_WFM_SOURCE_DEFAULTS;
  DP_CHECK (dp_wfm_source_set_constellation (&t, 0) == NULL);
  DP_CHECK (t.constellation == 0 && t.code_rate == DP_WLAN_CODE_AUTO);
  DP_CHECK (dp_wfm_source_set_wlan (&t, 54) == NULL && t.wlan == 54);
  return 0;
}

/* No write leaves a source that reads as a valid pair and is refused when
   it builds: the type, wlan and bandwidth setters write through the same
   check as the halves (dp_wfm_source_rate_why), each refusal leaving the
   struct byte-for-byte as it was, and the check is the build's own. */
static int
test_every_write_keeps_the_rate_buildable (void)
{
  const char *why;

  /* tone -> ofdm with half a pair: refused, still tone */
  dp_wfm_source_t h = DP_WFM_SOURCE_DEFAULTS, h0;
  DP_CHECK (dp_wfm_source_set_constellation (&h, 0) == NULL);
  h0  = h;
  why = dp_wfm_source_set_type (&h, DP_WFM_SYNTH_FRAMES);
  DP_CHECK (why && strstr (why, "are one rate: give both") != NULL);
  DP_CHECK (memcmp (&h, &h0, sizeof h) == 0);
  /* the build says the same thing: the check is the build's */
  h0.type = DP_WFM_SYNTH_FRAMES;
  DP_CHECK (dp_wfm_source_rate_why (&h0) == why);

  /* tone -> ofdm with a whole pair: written, and the rate builds */
  dp_wfm_source_t w = DP_WFM_SOURCE_DEFAULTS;
  DP_CHECK (dp_wfm_source_set_constellation (&w, 0) == NULL);
  DP_CHECK (dp_wfm_source_set_code_rate (&w, DP_WLAN_CODE_1_2) == NULL);
  DP_CHECK (dp_wfm_source_set_type (&w, DP_WFM_SYNTH_FRAMES) == NULL);
  DP_CHECK (w.type == DP_WFM_SYNTH_FRAMES && w.constellation == 0
            && w.code_rate == DP_WLAN_CODE_1_2);
  DP_CHECK (dp_wfm_source_rate_why (&w) == NULL);

  /* tone -> ofdm with wlan beside a pair: the resolver's second spelling */
  dp_wfm_source_t s = w, s0;
  s.type            = DP_WFM_SYNTH_TONE;
  DP_CHECK (dp_wfm_source_set_wlan (&s, 36) == NULL); /* tone: as given */
  s0  = s;
  why = dp_wfm_source_set_type (&s, DP_WFM_SYNTH_FRAMES);
  DP_CHECK (why && strstr (why, "is a spelling of constellation") != NULL);
  DP_CHECK (memcmp (&s, &s0, sizeof s) == 0);

  /* ofdm -> another type is always written */
  DP_CHECK (dp_wfm_source_set_type (&w, DP_WFM_SYNTH_TONE) == NULL);

  /* a wlan no row names, on a live ofdm source: refused at the write */
  dp_wfm_source_t n = DP_WFM_SOURCE_DEFAULTS, n0;
  n.type            = DP_WFM_SYNTH_FRAMES;
  n0                = n;
  why               = dp_wfm_source_set_wlan (&n, 7);
  DP_CHECK (why && strstr (why, "the data rate is one of") != NULL);
  DP_CHECK (memcmp (&n, &n0, sizeof n) == 0);
  DP_CHECK (dp_wfm_source_set_wlan (&n, 36) == NULL && n.wlan == 36);

  /* wlan beside a bandwidth other than 20 MHz: refused at the bandwidth
     write, and 20 MHz (or 0, its spelling) is written */
  n0  = n;
  why = dp_wfm_source_set_bandwidth (&n, 10e6);
  DP_CHECK (why && strstr (why, "wlan is the data rate at 20 MHz") != NULL);
  DP_CHECK (memcmp (&n, &n0, sizeof n) == 0);
  DP_CHECK (dp_wfm_source_set_bandwidth (&n, 0.0) == NULL);
  /* and the mirror: wlan set at 10 MHz */
  dp_wfm_source_t b = DP_WFM_SOURCE_DEFAULTS, b0;
  b.type            = DP_WFM_SYNTH_FRAMES;
  DP_CHECK (dp_wfm_source_set_bandwidth (&b, 10e6) == NULL);
  b0  = b;
  why = dp_wfm_source_set_wlan (&b, 36);
  DP_CHECK (why && strstr (why, "wlan is the data rate at 20 MHz") != NULL);
  DP_CHECK (memcmp (&b, &b0, sizeof b) == 0);
  return 0;
}

/* ---- lte and nr: a radio frame of dp_cellular's carrier ------------------

   The source is the Downlink's frame per data frame, so every pin below is
   held against dp_cellular_create()'s own object, never a restated rule. */

#define CELL_FS 1.92e6 /* 1.4 MHz LTE: 6 RB, n_fft 128 */

/* A 1.4 MHz LTE source, clean, with `frames` radio frames of PN15 data at
   the Downlink `d` names. */
static uint8_t *cell_bits;
static dp_wfm_source_t
cell_source (const dp_cellular_state_t *d, size_t frames)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.standard        = d->standard + 1;
  s.bandwidth       = d->standard == DP_CELLULAR_LTE ? 1.4e6 : 5e6;
  s.cell_id         = (int)d->cell_id;
  s.control_symbols = (int)d->control_symbols;
  s.constellation
      = d->constellation == DP_CELLULAR_QAM256 ? 5 : d->constellation + 1;
  s.window = d->window;
  s.data   = (dp_wfm_seq_t){ .kind     = DP_WFM_SEQ_PN,
                             .len      = frames * d->data_bits,
                             .reg_bits = 15u };
  return s;
}

/* The generator plays the Downlink's frames back to back, and the synth
   adds each frame's window tail onto the next: the samples are
   dp_cellular_frame_tail's, summed at the seam, bit for bit. */
static int
test_cell_renders_the_downlinks_frames (void)
{
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 7u, DP_CELLULAR_QAM256, 0u, 3u, 4u, NULL);
  DP_REQUIRE (d && d->fs == CELL_FS);
  const size_t    L = d->frame_len, W = d->window, B = d->data_bits;
  dp_wfm_source_t s = cell_source (d, 2u);
  cell_bits         = malloc (2u * B);
  DP_REQUIRE (cell_bits
              && dp_wfm_seq_bits (&s.data, cell_bits, 2u * B) == 2u * B);
  cf *r0 = malloc ((L + W) * sizeof *r0), *r1 = malloc ((L + W) * sizeof *r1);
  DP_REQUIRE (r0 && r1);
  DP_REQUIRE (dp_cellular_frame_tail (d, cell_bits, B, r0, L + W, NULL)
              == (int64_t)(L + W));
  DP_REQUIRE (dp_cellular_frame_tail (d, cell_bits + B, B, r1, L + W, NULL)
              == (int64_t)(L + W));
  cf *x = render (&s, CELL_FS, 2u * L);
  DP_REQUIRE (x);
  DP_CHECK (memcmp (x, r0, L * sizeof *x) == 0);
  int seam = 1;
  for (size_t k = 0; k < W; k++)
    seam &= x[L + k] == r1[k] + r0[L + k];
  DP_CHECK (seam);
  DP_CHECK (memcmp (x + L + W, r1 + W, (L - W) * sizeof *x) == 0);
  /* controls: the seam is not the next frame alone (the tail is there), and
     the two frames differ (each is its own bits) */
  DP_CHECK (x[L] != r1[0]);
  DP_CHECK (memcmp (r0, r1, L * sizeof *r0) != 0);
  free (x);
  free (r0);
  free (r1);
  free (cell_bits);
  dp_cellular_destroy (d);
  return 0;
}

/* Unset, fs is n_fft's default times 15 kHz, the constellation reads
   64-QAM, the window none, the code rate and MAC as given (auto), and the
   data is one radio frame of PN15, at data_len data_bits. */
static int
test_cell_defaults_resolve (void)
{
  static const struct
  {
    int    std;
    double bw, fs;
  } t[] = {
    { 1, 1.4e6, 1.92e6 }, { 1, 0.0, 30.72e6 },  { 1, 20e6, 30.72e6 },
    { 2, 5e6, 7.68e6 },   { 2, 20e6, 30.72e6 }, { 2, 50e6, 61.44e6 },
  };
  for (size_t k = 0; k < sizeof t / sizeof *t; k++)
    {
      dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
      s.type            = DP_WFM_SYNTH_FRAMES;
      s.standard        = t[k].std;
      s.bandwidth       = t[k].bw;
      DP_CHECK (dp_wfm_source_fs (&s, DP_WFM_SEGMENT_FS_DEFAULT) == t[k].fs);
      DP_CHECK (dp_wfm_source_fs (&s, DP_WFM_SYNTH_FS_DEFAULT) == t[k].fs);
      /* a given fs is the fs */
      DP_CHECK (dp_wfm_source_fs (&s, 2.0 * t[k].fs) == 2.0 * t[k].fs);
    }
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.standard        = DP_CELLULAR_LTE + 1;
  s.bandwidth       = 1.4e6;
  DP_CHECK (dp_wfm_source_constellation (&s, 0.0) == 3);
  DP_CHECK (dp_wfm_source_code_rate (&s, 0.0) == DP_WLAN_CODE_AUTO);
  DP_CHECK (dp_wfm_source_mac (&s, 0.0) == DP_WLAN_MAC_AUTO);
  DP_CHECK (dp_wfm_source_window (&s, CELL_FS) == 0u);
  /* the control region reads, and the defaults hold, LTE's 2; NR's is 1 */
  DP_CHECK (dp_wfm_source_control_symbols (&s, 0.0) == 2);
  dp_wfm_source_t nr = s;
  nr.standard        = DP_CELLULAR_NR + 1;
  DP_CHECK (dp_wfm_source_control_symbols (&nr, 0.0) == 1);
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 0u, DP_CELLULAR_QAM64, 0u, 0u, 0u, NULL);
  DP_REQUIRE (d);
  dp_wfm_source_t out;
  double          fs = 0.0;
  DP_CHECK (dp_wfm_source_ofdm_defaults (&s, 1.0, &out, &fs) == NULL);
  DP_CHECK (fs == CELL_FS);
  DP_CHECK (out.data_len == d->data_bits);
  /* one PN15 period and its fill, each within a Field's bound: the frame
     (above a period here) is the sequence continued */
  DP_CHECK (d->data_bits > 32767u);
  DP_CHECK (out.data.kind == DP_WFM_SEQ_PN && out.data.len == 32767u
            && out.data.reg_bits == 15u);
  DP_CHECK (out.fill.kind == DP_WFM_SEQ_PN && out.fill.len == 32767u
            && out.fill.reg_bits == 15u);
  DP_CHECK (out.constellation == 3);
  DP_CHECK (out.control_symbols == 2);
  /* the zero-config source renders the Downlink's frame of the PN15
     m-sequence, data_bits long */
  const dp_wfm_seq_t pn
      = { .kind = DP_WFM_SEQ_PN, .len = d->data_bits, .reg_bits = 15u };
  uint8_t *bits = malloc (d->data_bits);
  cf      *ref  = malloc (d->frame_len * sizeof *ref);
  DP_REQUIRE (bits && ref
              && dp_wfm_seq_bits (&pn, bits, d->data_bits) == d->data_bits);
  DP_REQUIRE (
      dp_cellular_frame (d, bits, d->data_bits, ref, d->frame_len, NULL)
      == (int64_t)d->frame_len);
  cf *x = render (&s, 1.0, d->frame_len);
  DP_REQUIRE (x);
  DP_CHECK (memcmp (x, ref, d->frame_len * sizeof *x) == 0);
  /* control: a source at another cell is another frame */
  s.cell_id = 1;
  cf *y     = render (&s, 1.0, d->frame_len);
  DP_REQUIRE (y);
  DP_CHECK (memcmp (y, ref, d->frame_len * sizeof *y) != 0);
  free (x);
  free (y);
  free (bits);
  free (ref);
  dp_cellular_destroy (d);
  return 0;
}

static dp_wfm_source_t
cell_base (void)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.standard        = DP_CELLULAR_LTE + 1;
  s.bandwidth       = 1.4e6;
  return s;
}
static void
c_wlan (dp_wfm_source_t *s)
{
  s->wlan = 36;
}
static void
c_rate (dp_wfm_source_t *s)
{
  s->code_rate = DP_WLAN_CODE_3_4;
}
static void
c_scr (dp_wfm_source_t *s)
{
  s->scrambler_init = 5;
}
static void
c_mac (dp_wfm_source_t *s)
{
  s->mac = DP_WLAN_MAC_FCS;
}
static void
c_hdr (dp_wfm_source_t *s)
{
  set_hdr (s, 8u * 24u);
}
static void
c_gap (dp_wfm_source_t *s)
{
  s->gap = 10u;
}
static void
c_bpsk (dp_wfm_source_t *s)
{
  s->constellation = 0;
}
static void
c_c7 (dp_wfm_source_t *s)
{
  s->constellation = 7;
}
static void
c_bw (dp_wfm_source_t *s)
{
  s->bandwidth = 2e6;
}
static void
c_bwneg (dp_wfm_source_t *s)
{
  s->bandwidth = -1.4e6;
}
static void
c_nr3 (dp_wfm_source_t *s)
{
  s->standard  = DP_CELLULAR_NR + 1;
  s->bandwidth = 3e6;
}
static void
c_cell (dp_wfm_source_t *s)
{
  s->cell_id = 504;
}
static void
c_cellneg (dp_wfm_source_t *s)
{
  s->cell_id = -1;
}
static void
c_nrcell (dp_wfm_source_t *s)
{
  s->standard  = DP_CELLULAR_NR + 1;
  s->bandwidth = 5e6;
  s->cell_id   = 1008;
}
static void
c_ctrl (dp_wfm_source_t *s)
{
  s->control_symbols = 5;
}
/* TS 36.211 V19.3.0 Table 6.7-1: at 10 resource blocks or fewer (1.4 MHz
   is 6) the control region is 2 to 4 symbols, so 1 is refused; at 3 MHz
   (15) it is 1 to 3, so 4 is. */
static void
c_ctrl1 (dp_wfm_source_t *s)
{
  s->control_symbols = 1;
}
static void
c_ctrl4_3mhz (dp_wfm_source_t *s)
{
  s->bandwidth       = 3e6;
  s->control_symbols = 4;
}
static void
c_len (dp_wfm_source_t *s)
{
  s->data_len = 8u;
}
static void
c_std (dp_wfm_source_t *s)
{
  s->standard = 3;
}
static void
c_win (dp_wfm_source_t *s)
{
  s->window = 10u;
}
static void
c_esno (dp_wfm_source_t *s)
{
  s->snr_mode = 3;
}
static void
c_sps (dp_wfm_source_t *s)
{
  s->sps = 2;
}
static void
c_auto_cell (dp_wfm_source_t *s)
{
  s->standard = 0;
  s->cell_id  = 1;
}
static void
c_auto_ctrl (dp_wfm_source_t *s)
{
  s->standard        = 0;
  s->control_symbols = 2;
}
/* A tone at its own defaults: the 20 MHz a tone's bandwidth is unset at,
   so the tone branch refuses the cellular field and nothing else. */
static void
c_tone (dp_wfm_source_t *s)
{
  s->type      = DP_WFM_SYNTH_TONE;
  s->bandwidth = 20e6;
}
static void
c_tone_cell (dp_wfm_source_t *s)
{
  c_tone (s);
  s->standard = 0;
  s->cell_id  = 1;
}
static void
c_tone_ctrl (dp_wfm_source_t *s)
{
  c_tone (s);
  s->standard        = 0;
  s->control_symbols = 2;
}
static void
c_ctrlneg (dp_wfm_source_t *s)
{
  s->control_symbols = -1;
}

/* Each 802.11 field and each out-of-range value is refused beside lte or
   nr in its own words, and the edge beside it is accepted. */
static int
test_cell_each_refusal_names_its_field (void)
{
  static const refusal_t t[] = {
    { "wlan", c_wlan, "wlan is an 802.11 data rate" },
    { "code_rate", c_rate, "are 802.11's" },
    { "scrambler_init", c_scr, "are 802.11's" },
    { "mac", c_mac, "are 802.11's" },
    { "mac_header", c_hdr, "are 802.11's" },
    { "gap", c_gap, "are 802.11's" },
    { "bpsk", c_bpsk, "(bpsk is 802.11's)" },
    { "a constellation with no name", c_c7, "qam64 or qam256 for lte" },
    { "a bandwidth lte's table lacks", c_bw, "for lte (TS 36.101" },
    { "a negative bandwidth", c_bwneg, "not negative" },
    { "nr at 3 MHz", c_nr3, "cannot hold the SS/PBCH block" },
    { "cell_id 504 at lte", c_cell, "cell_id is 0 to 503 for lte" },
    { "a negative cell_id", c_cellneg, "cell_id is 0 to 503 for lte" },
    { "cell_id 1008 at nr", c_nrcell, "cell_id is 0 to 1007 for nr" },
    { "control_symbols 5", c_ctrl, "control_symbols is 1 to 3" },
    { "control_symbols 1 at 6 rb", c_ctrl1,
      "2 to 4 for lte at 10 resource blocks or fewer" },
    { "control_symbols 4 at 15 rb", c_ctrl4_3mhz,
      "control_symbols is 1 to 3" },
    { "a data_len not data_bits", c_len, "one radio frame of data_bits" },
    { "a standard with no name", c_std, "standard is auto, lte or nr" },
    { "a window past the prefix", c_win, "no longer than the shorter" },
    { "esno", c_esno, "snr_mode ebno and esno" },
    { "sps", c_sps, "ofdm renders finished samples" },
    { "cell_id at 802.11", c_auto_cell, "are an lte or nr carrier's" },
    { "control_symbols at 802.11", c_auto_ctrl, "are an lte or nr" },
    { "standard on a tone", c_tone, "are fields of an ofdm source" },
    { "cell_id on a tone", c_tone_cell, "are fields of an ofdm source" },
    { "control_symbols on a tone", c_tone_ctrl,
      "are fields of an ofdm source" },
    { "a negative control_symbols", c_ctrlneg, "control_symbols is 1 to 3" },
  };
  make_data ();
  for (size_t k = 0; k < sizeof t / sizeof *t; k++)
    {
      dp_wfm_source_t s = cell_base ();
      t[k].edit (&s);
      if (t[k].edit == c_tone || t[k].edit == c_tone_cell
          || t[k].edit == c_tone_ctrl)
        s.data = (dp_wfm_seq_t){ 0 };
      const char *why = dp_wfm_source_to_synth_error (&s, CELL_FS);
      if (!why || !strstr (why, t[k].phrase))
        DP_TEST_ERR ("%s: got \"%s\"", t[k].name, why ? why : "(accepted)");
      DP_CHECK (why && strstr (why, t[k].phrase));
      DP_CHECK (dp_wfm_source_to_synth (&s, CELL_FS) == NULL);
    }
  /* the fs rules: not a whole n_fft, then a whole one that is not a
     multiple of 128 */
  dp_wfm_source_t s   = cell_base ();
  const char     *why = dp_wfm_source_to_synth_error (&s, 2e6);
  DP_CHECK (why && strstr (why, "fs is n_fft * 15 kHz"));
  why = dp_wfm_source_to_synth_error (&s, 130 * 15e3);
  DP_CHECK (why && strstr (why, "n_fft is a multiple of 128"));
  /* the edges, each accepted: the base itself, lte at 3 MHz, cell 503 and
     1007, data_len data_bits, the longest window (9 at n_fft 128),
     control 2 and 4 at 1.4 MHz and 1 and 3 at 3 MHz (Table 6.7-1),
     qam256, and a 256-point transform at 1.4 MHz */
  DP_CHECK (dp_wfm_source_to_synth_error (&s, CELL_FS) == NULL);
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 256 * 15e3) == NULL);
  s.bandwidth = 3e6;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  s.control_symbols = 1;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  s.control_symbols = 3;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  s                 = cell_base ();
  s.cell_id         = 503;
  s.window          = 9u;
  s.constellation   = 5;
  s.control_symbols = 2;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, CELL_FS) == NULL);
  s.control_symbols      = 4;
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 503u, DP_CELLULAR_QAM256, 0u, 4u, 9u, NULL);
  DP_REQUIRE (d);
  s.data_len = d->data_bits;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, CELL_FS) == NULL);
  dp_cellular_destroy (d);
  s           = cell_base ();
  s.standard  = DP_CELLULAR_NR + 1;
  s.bandwidth = 5e6;
  s.cell_id   = 1007;
  DP_CHECK (dp_wfm_source_to_synth_error (&s, 1.0) == NULL);
  return 0;
}

/* A resume anywhere in a radio frame continues byte for byte, the window's
   tail included: just past a seam, where the synth has added it, and just
   before one, where it holds it for the next frame. */
static int
test_cell_a_resume_across_the_seam_continues (void)
{
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 7u, DP_CELLULAR_QAM16, 0u, 0u, 4u, NULL);
  DP_REQUIRE (d);
  const dp_wfm_source_t s = cell_source (d, 3u);
  const size_t          L = d->frame_len;
  dp_cellular_destroy (d);
  int rc = check_resume (&s, CELL_FS, L, L + 1u);
  rc |= check_resume (&s, CELL_FS, L, L + 3u);
  rc |= check_resume (&s, CELL_FS, L, 2u * L - 1u);
  return rc;
}

/* cell_id decides a frame's samples at an equal bit count and length, so
   the renderer's configuration refuses a blob from another cell: the one
   key no synth key holds. */
static int
test_cell_the_cell_is_a_key (void)
{
  dp_cellular_state_t *d = dp_cellular_create (
      DP_CELLULAR_LTE, 6u, 7u, DP_CELLULAR_QAM16, 0u, 0u, 4u, NULL);
  DP_REQUIRE (d);
  dp_wfm_source_t s = cell_source (d, 2u);
  dp_cellular_destroy (d);
  dp_wfm_source_t o       = s;
  o.cell_id               = 8;
  dp_wfm_synth_state_t *a = dp_wfm_source_to_synth (&s, CELL_FS);
  dp_wfm_synth_state_t *b = dp_wfm_source_to_synth (&o, CELL_FS);
  dp_wfm_synth_state_t *c = dp_wfm_source_to_synth (&s, CELL_FS);
  DP_REQUIRE (a && b && c);
  cf x[100];
  dp_wfm_synth_steps (a, x, 100u);
  const size_t nb = dp_wfm_synth_state_bytes (a);
  DP_REQUIRE (nb && dp_wfm_synth_state_bytes (b) == nb);
  uint8_t *blob = malloc (nb);
  DP_REQUIRE (blob);
  dp_wfm_synth_get_state (a, blob);
  DP_CHECK (dp_wfm_synth_set_state (c, blob) == DP_OK); /* the control */
  DP_CHECK (dp_wfm_synth_set_state (b, blob) == DP_ERR_INVALID);
  free (blob);
  dp_wfm_synth_destroy (a);
  dp_wfm_synth_destroy (b);
  dp_wfm_synth_destroy (c);
  return 0;
}

/* The least a C caller gives: a zeroed source with a type and a standard.
   code_rate 0 and mac 0 are 1/2 and none, which an lte or nr carrier has no
   use for, so they read as not given, as on every other type. constellation
   0 is bpsk, which an lte or nr carrier cannot carry, so that one is refused
   by its own sentence; given auto, the source builds. */
static int
test_cell_a_zeroed_source_needs_only_its_constellation (void)
{
  dp_wfm_source_t s;
  memset (&s, 0, sizeof s);
  s.type          = DP_WFM_SYNTH_FRAMES;
  s.standard      = DP_CELLULAR_LTE + 1;
  s.bandwidth     = 1.4e6;
  const char *why = dp_wfm_source_to_synth_error (&s, 1.0);
  /* the sentence names constellation as the field to give */
  static const char want[] = "constellation is qpsk, qam16, qam64 or qam256 "
                             "for lte and nr (bpsk is 802.11's)";
  if (!why || strcmp (why, want) != 0)
    DP_TEST_ERR ("zeroed: got \"%s\"", why ? why : "(accepted)");
  DP_CHECK (why && strcmp (why, want) == 0);
  s.constellation = DP_WLAN_CONSTELLATION_AUTO;
  why             = dp_wfm_source_to_synth_error (&s, 1.0);
  if (why)
    DP_TEST_ERR ("zeroed, constellation auto: got \"%s\"", why);
  DP_CHECK (why == NULL);
  dp_wfm_synth_state_t *g = dp_wfm_source_to_synth (&s, 1.0);
  DP_CHECK (g != NULL);
  dp_wfm_synth_destroy (g);
  /* control: a code rate other than 0 is still 802.11's, and refused */
  s.code_rate = DP_WLAN_CODE_3_4;
  why         = dp_wfm_source_to_synth_error (&s, 1.0);
  DP_CHECK (why && strstr (why, "are 802.11's"));
  return 0;
}

/* A live ofdm source given a constellation has its code rate fixed beside
   it (the pair stays whole); moved to lte or nr, that half is 802.11's and
   returns to auto, so the source builds. The constellation stays. */
static int
test_cell_a_standard_set_after_a_constellation_builds (void)
{
  dp_wfm_source_t s = DP_WFM_SOURCE_DEFAULTS;
  s.type            = DP_WFM_SYNTH_FRAMES;
  s.snr             = 100.0;
  s.bandwidth       = 1.4e6;
  DP_REQUIRE (dp_wfm_source_set_constellation (&s, 2) == NULL); /* qam16 */
  /* control: the setter fixed the code rate, which lte refuses */
  DP_CHECK (s.code_rate != DP_WLAN_CODE_AUTO);
  dp_wfm_source_t direct = s;
  direct.standard        = DP_CELLULAR_LTE + 1;
  const char *why        = dp_wfm_source_to_synth_error (&direct, 1.0);
  DP_CHECK (why && strstr (why, "are 802.11's"));
  DP_CHECK (dp_wfm_source_set_standard (&s, DP_CELLULAR_LTE + 1) == NULL);
  DP_CHECK (s.standard == DP_CELLULAR_LTE + 1);
  DP_CHECK (s.code_rate == DP_WLAN_CODE_AUTO);
  DP_CHECK (s.constellation == 2);
  why = dp_wfm_source_to_synth_error (&s, 1.0);
  if (why)
    DP_TEST_ERR ("set_standard lte: got \"%s\"", why);
  DP_CHECK (why == NULL);
  /* back to 802.11: qam16 with code rate auto is half a pair, refused with
     the struct untouched */
  why = dp_wfm_source_set_standard (&s, 0);
  DP_CHECK (why != NULL);
  DP_CHECK (s.standard == DP_CELLULAR_LTE + 1);
  return 0;
}

int
main (void)
{
  make_data ();
  int rc = 0;
  rc |= test_renders_the_ppdu_wlan_builds ();
  rc |= test_every_write_keeps_the_rate_buildable ();
  rc |= test_the_default_window_is_the_standards_100_ns ();
  rc |= test_mac_data_renders_header_body_and_fcs ();
  rc |= test_each_name_is_its_value ();
  rc |= test_wlan_n_is_its_pair_for_all_eight ();
  rc |= test_each_refusal_names_its_field ();
  rc |= test_each_range_accepts_its_edge ();
  rc |= test_the_fs_rules_answer_only_an_accepted_ofdm_source ();
  rc |= test_the_frame_has_unit_power_over_its_useful_samples ();
  rc |= test_the_gap_carries_noise_at_the_noise_variance ();
  rc |= test_a_resume_mid_ppdu_continues ();
  rc |= test_the_longest_psdu_renders ();
  rc |= test_each_clock_plays_every_rate_in_its_own_time ();
  rc |= test_each_key_decides_a_restore_alone ();
  rc |= test_the_mac_header_is_a_key ();
  rc |= test_step_is_steps ();
  rc |= test_the_attach_refuses_what_the_validator_refuses ();
  rc |= test_a_data_file_gone_between_validation_and_build ();
  rc |= test_the_zero_config_source_is_36_mbps_with_its_fcs ();
  rc |= test_each_preset_is_the_reference_chain ();
  rc |= test_the_defaults_read_back_resolved_and_resolve_once ();
  rc |= test_a_blob_of_the_old_defaults_is_refused ();
  rc |= test_no_bandwidth_makes_the_default_fs_legal ();
  rc |= test_the_read_back_fs_is_the_rate_rendered_at ();
  rc |= test_a_live_pair_stays_whole ();
  rc |= test_cell_renders_the_downlinks_frames ();
  rc |= test_cell_defaults_resolve ();
  rc |= test_cell_each_refusal_names_its_field ();
  rc |= test_cell_a_resume_across_the_seam_continues ();
  rc |= test_cell_a_zeroed_source_needs_only_its_constellation ();
  rc |= test_cell_a_standard_set_after_a_constellation_builds ();
  rc |= test_cell_the_cell_is_a_key ();
  if (rc)
    return 1;
  DP_TEST_END ("wfm_ofdm_bridge");
  return 0;
}
