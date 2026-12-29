/**
 * @file test_dp_air.c
 * @brief dp_air_test.h's self-test: the scene's rate, level and truth.
 *
 * Every 415.1-B-1 measurement stands on this scene, so each of its claims
 * is checked against the shipped objects' own output:
 *
 *   1. the noise is the reference C/N0's, both rails counted;
 *   2. a clean emitter's power is the chip spectrum's fraction inside the
 *      front end's band (the sinc^2 integral, an equation, to within 0.15
 *      dB: the resampler's transition band is not a brickwall), and two
 *      emitters 10 dB apart in C/N0 are 10 dB apart in power;
 *   3. the truth's code and carrier phase despread the received stream:
 *      one code period against the truth's own chips and carrier gives a
 *      real, near-full correlation, and the same one chip off gives
 *      almost none -- at the 415.1 rate (2.69 samples a chip) on a ramp;
 *   4. the drawn frame start is honored: every symbol the truth places in
 *      the code-only window carries one sign, and the data symbols both;
 *   8. the truth's symbol is the one the synth sends on that whole chip,
 *      through the whole of the last chip before an edge: the clock against
 *      integers, then each chip of the rendered stream (doppler#3498);
 *   0. dp_s415_test.h states the point the design page tabulates
 *      (async-dsss-receiver.md §1): its chip and epoch rates at both band
 *      ends and its floor's C/N0 reproduce the table's derived rows to the
 *      table's own rounding.
 *
 * Sabotage (each red): the converter's delay left out of the truth, the
 * frame-start chips left out, the carrier's sign flipped, the emitter's
 * level not scaled to its C/N0; for 0, the chip rate at 31/(221 x 69),
 * which the control below also shows failing.
 */
#include "doppler/ber/ber_core.h"
#include "dp_air_test.h"
#include "dp_dsss_test.h" /* dp_dsss_gold_1023 */
#include "dp_edge_test.h"
#include "dp_pass_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <stdio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define FS DP_CCSDS_415_FS
#define SYM DP_CCSDS_415_SYM_TEST

static double
mean_power (const float _Complex *x, size_t n)
{
  double s = 0.0;
  for (size_t i = 0; i < n; i++)
    s += (double)crealf (x[i]) * crealf (x[i])
         + (double)cimagf (x[i]) * cimagf (x[i]);
  return s / (double)n;
}

/* The fraction of a rectangular chip's power inside +-b, b in chip rates:
   the integral of sinc^2 from -b to b, by the midpoint rule. */
static double
in_band (double b)
{
  const int n = 200000;
  double    s = 0.0;
  for (int i = 0; i < n; i++)
    {
      const double f = -b + (2.0 * b) * ((double)i + 0.5) / (double)n;
      const double x = M_PI * f;
      s += f == 0.0 ? 1.0 : (sin (x) / x) * (sin (x) / x);
    }
  return s * (2.0 * b) / (double)n;
}

/* The point's derived rows against async-dsss-receiver.md §1's table, each
   to half the table's last digit: chip rate 3.2146 to 4.0913 Mcps, epoch
   rate 3,142.3 to 3,999.3 Hz, the floor's C/N0 38.8 dB-Hz. `chip_at` is
   the chip rate under test, so the control can hand in another. */
static int
s415_matches_table (double (*chip_at) (double), double floor_cn0)
{
  const double lo = chip_at (DP_CCSDS_415_FC_LO),
               hi = chip_at (DP_CCSDS_415_FC_HI);
  return fabs (lo / 1e6 - 3.2146) <= 0.5e-4
         && fabs (hi / 1e6 - 4.0913) <= 0.5e-4
         && fabs (lo / DP_CCSDS_415_SF - 3142.3) <= 0.05
         && fabs (hi / DP_CCSDS_415_SF - 3999.3) <= 0.05
         && fabs (floor_cn0 - 38.8) <= 0.05;
}

/* The certification's retired point, 3.069 Mcps whatever the carrier: the
   control. */
static double
chip_3069 (double fc)
{
  (void)fc;
  return 3.069e6;
}

static dp_air_emitter_t
emitter (const uint8_t *code, double fc, double f0, double rate, double cn0,
         size_t frame_off, uint32_t seed)
{
  /* on the edge: these tests place the truth's own edges, and set the lag
     themselves where they move it */
  dp_air_emitter_t e
      = dp_s415_emitter (code, fc, f0, rate, cn0, DP_S415_START_ON_EDGE, seed);
  e.frame_off = frame_off;
  return e;
}

/* 8a. dp_air_chip_symbol() on the chips about an edge, against integers
   (dp_edge_stored()), and the generator's edge itself at each k. 4,000,000
   symbols (1,333 s) at both carriers, at the nominal rate and 1 ppm either
   side, at the rate each BUILT synth saved ("saved"). The same expression
   formed here may differ from it in its last bit under -ffast-math, and at a
   tie that is another edge: where it does, it is run as an extra
   ("formed"). Then a few small and large ratios. The ties and all six
   near-ties of doppler#3497 are checked by name. What an edge there does is
   what the stored double does, and two doubles a bit apart can differ there.
   So nothing is pinned about which ties are late or early. */
static void
check_symbol_clock (const uint8_t *code)
{
  const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  double       cps[24];
  size_t       n_cps = 0;
  for (int c = 0; c < 2; c++)
    for (int p = -1; p <= 1; p++)
      {
        dp_air_emitter_t e = emitter (code, fcs[c], 0.0, 0.0, 50.0, 0, 1u);
        e.sym_rate         = SYM * (1 + p * 1e-6);
        dp_air_t a;
        DP_CHECK_MSG (dp_air_init (&a, &e, 1, FS, NAN, 0u, 16),
                      "the synth is built");
        if (a.syn[0])
          cps[n_cps++] = a.syn[0]->chips_per_symbol;
        dp_air_free (&a);
      }
  const size_t n_saved = n_cps;
  DP_CHECK (n_saved == 6);
  for (int c = 0; c < 2; c++)
    for (int p = -1; p <= 1; p++)
      {
        const double formed
            = dp_ccsds_415_chip_rate (fcs[c]) / (SYM * (1 + p * 1e-6));
        int known = 0;
        for (size_t i = 0; i < n_saved; i++)
          known |= cps[i] == formed;
        if (!known)
          cps[n_cps++] = formed;
      }
  const size_t n_415 = n_cps;
  cps[n_cps++]       = 1.0;
  cps[n_cps++]       = nextafter (1.0, 2.0);
  cps[n_cps++]       = 1.5;
  cps[n_cps++]       = 6138000.0 / 2.0 / 2700.0; /* doppler#1725's */
  cps[n_cps++]       = 12345.678;
  for (size_t q = 0; q < n_cps; q++)
    {
      size_t         edge_bad = 0, sym_bad = 0, guess_bad = 0;
      size_t         old_ok = 0, guesses = 0;
      const uint64_t n_sym = q < n_415 ? 4000000u : 20000u;
      uint64_t       open  = dp_edge_stored (1, cps[q]);
      for (uint64_t k = 1; k < n_sym; k++)
        {
          const uint64_t next = dp_edge_stored (k + 1u, cps[q]);
          edge_bad += dp_wfm_dsss_cont_edge (k, cps[q]) != open;
          /* every edge, both sides of it: the last chip of k - 1 and the
             first of k */
          sym_bad += dp_air_chip_symbol ((int64_t)open - 1, cps[q])
                     != (int64_t)k - 1;
          sym_bad += dp_air_chip_symbol ((int64_t)open, cps[q]) != (int64_t)k;
          /* the control: the chip before the edge is not symbol k's */
          old_ok
              += dp_air_chip_symbol ((int64_t)open - 1, cps[q]) == (int64_t)k;
          /* at every tie, power of two, near-tie and one symbol in 97, from
             a guess that is right, 1 and 20 symbols off either way, and (to
             symbol 3000) 0 and 2000 past: the same answers */
          if (k % 1989 == 0 || (k & (k - 1)) == 0 || k % 97 == 0
              || k == 1187775u || k == 2375550u || k == 3563325u
              || k == 1765001u || k == 3530002u || k == 3774347u)
            {
              const uint64_t from[7] = { k,
                                         k - 1u,
                                         k + 1u,
                                         k > 20u ? k - 20u : 0u,
                                         k + 20u,
                                         k < 3000u ? 0u : k,
                                         k < 3000u ? k + 2000u : k };
              for (int g = 0; g < 7; g++, guesses++)
                guess_bad
                    += dp_air_chip_symbol_from ((int64_t)open - 1, cps[q],
                                                (int64_t)from[g])
                           != (int64_t)k - 1
                       || dp_air_chip_symbol_from ((int64_t)open, cps[q],
                                                   (int64_t)from[g])
                              != (int64_t)k
                       || dp_air_chip_symbol_from ((int64_t)next - 1, cps[q],
                                                   (int64_t)from[g])
                              != (int64_t)k;
            }
          open = next;
        }
      printf ("  symbol clock at %a chips (%s): %zu edges wrong, %zu symbols "
              "wrong, %zu of %zu guesses wrong\n",
              cps[q],
              q < n_saved ? "saved"
              : q < n_415 ? "formed"
                          : "other",
              edge_bad, sym_bad, guess_bad, guesses);
      DP_CHECK_MSG (edge_bad == 0, "the synth's edge is the stored rate's");
      DP_CHECK_MSG (sym_bad == 0, "each chip has its symbol");
      DP_CHECK_MSG (guess_bad == 0, "the guess cannot change the symbol");
      DP_CHECK (old_ok == 0 && guesses > 0);
    }
  DP_CHECK (dp_air_chip_symbol (0, cps[0]) == 0);
  DP_CHECK (dp_air_chip_symbol_from (0, cps[0], 5) == 0);
  /* Its domain, both sides of each limit, in 64 bits: the answers are never
     converted to a narrower type. Outside it there is no symbol (and no
     search), which is neither a symbol nor "before the first chip". */
  const int64_t none = DP_AIR_SYMBOL_NONE, top = DP_AIR_CHIP_MAX - 1;
  DP_CHECK (none != DP_AIR_SYMBOL_BEFORE && none < 0);
  DP_CHECK_MSG (dp_air_chip_symbol (top, 1.0) == top,
                "the largest answer is itself");
  DP_CHECK (dp_air_chip_symbol_from (top, 1.0, top) == top);
  DP_CHECK (dp_air_chip_symbol_from (top, 1.0, top - 3) == top);
  DP_CHECK (dp_air_chip_symbol_from (top, 1.0, top + 3) == top);
  DP_CHECK_MSG (dp_air_chip_symbol (DP_AIR_CHIP_MAX, 1.0) == none
                    && dp_air_chip_symbol (INT64_MAX, 1.0) == none
                    && dp_air_chip_symbol (-1, 1.0) == none,
                "a chip outside the domain is refused");
  DP_CHECK (dp_air_chip_symbol (5, 1.0) == 5);
  DP_CHECK (dp_air_chip_symbol (5, (double)DP_AIR_CHIP_MAX) == 0);
  DP_CHECK (dp_air_chip_symbol (top, (double)DP_AIR_CHIP_MAX) == 0);
  DP_CHECK_MSG (dp_air_chip_symbol (5, nextafter (1.0, 0.0)) == none
                    && dp_air_chip_symbol (
                           5, nextafter ((double)DP_AIR_CHIP_MAX, INFINITY))
                           == none
                    && dp_air_chip_symbol (5, 0.0) == none
                    && dp_air_chip_symbol (5, NAN) == none
                    && dp_air_chip_symbol (5, INFINITY) == none,
                "a rate outside the domain is refused");
  /* the guess, at the rate whose 2^11 symbols reach 2^61 chips: the
     largest that is allowed still finds the symbol, the next is refused */
  DP_CHECK (dp_air_chip_symbol_from (5, 0x1p50, INT64_C (1) << 11) == 0);
  DP_CHECK (dp_air_chip_symbol_from (5, 0x1p50, (INT64_C (1) << 11) + 1)
            == none);
  DP_CHECK (dp_air_chip_symbol_from (5, 1.0, -1) == none);
  DP_CHECK (dp_air_chip_symbol_from (5, 1.0, INT64_MAX) == none);

  /* the truth's field: a long, 32 bits on some platforms. The limit is an
     argument, so the 32-bit one is tested on every build. */
  const int64_t m32 = INT64_C (2147483647);
  DP_CHECK (dp_air_symbol_fit (0, m32) == 0);
  DP_CHECK_MSG (dp_air_symbol_fit (m32, m32) == m32
                    && dp_air_symbol_fit (m32 + 1, m32) == none
                    && dp_air_symbol_fit (top, m32) == none,
                "a symbol a 32-bit field can't hold is refused");
  DP_CHECK (dp_air_symbol_fit (top, INT64_MAX) == top);
  DP_CHECK (dp_air_symbol_fit (none, m32) == none
            && dp_air_symbol_fit (DP_AIR_SYMBOL_BEFORE, m32) == none);
}

/* 8b. Two separate checks on the stream the scene renders through the real
   channel. Alternating bits make every symbol an edge, and the sign sent names
   the symbol's parity.

   - The truth's SYMBOL, at the chip the truth itself gives. At every sample
     of six chips each side of an edge, through the whole of the last chip
     before it and with nothing left out, it is the symbol of the integer
     edges (dp_edge_stored(), on the synth's own rate). The receive time's
     error cannot enter this: the chip it is asked about is the truth's.
   - What is SENT. The same chips are despread on the truth in their middle,
     and the sign turns on the integer edge. The outer 15% of a chip is mixed
     with its neighbor by the band filter, so a sign there says nothing, and
     how many samples that leaves unread is printed. These are 18 ms runs, at 1
     and 4 samples a chip. Of the drifts in doppler#3499, the converter's is
     at most 3.8e-5 chip by their end (1 sample a chip, 2.2 GHz) and the
     channel's bound 1.8e-5. Both are far below what a sign can show, so
     THIS DOES NOT TEST THEM, and the rest have no bound.

   The controls each name a wrong symbol: the formula this replaced
   (doppler#3498), a ceiling and a chip's shift. */
static void
check_truth_symbol (const uint8_t *code)
{
  enum
  {
    NB = 12000
  };
  const double         fcs[2]  = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  const size_t         n       = 200000;            /* 18 ms: 54 symbols */
  const size_t         offs[3] = { 0, 1980, 9940 }; /* ties: 1989 and 9945 */
  static const double  kt[3]   = { 0.0, 0.01, 1.0 };
  static const double  kf[3]   = { -1500.0, 1500.0, 1500.0 };
  static const double  kl[3]   = { 0.0, 0.0, 0.0 };
  const dp_air_track_t track   = { kt, kf, kl, 3 };
  const double dop[3] = { 0.0, DP_CCSDS_415_SPAN_HZ, -DP_CCSDS_415_SPAN_HZ };
  uint8_t     *alt    = malloc (NB);
  float _Complex *x   = malloc (n * sizeof *x);
  size_t          old_wrong = 0, ceil_wrong = 0, shift_wrong = 0;
  DP_CHECK (alt && x);
  if (!alt || !x)
    {
      free (alt);
      free (x);
      return;
    }
  for (size_t i = 0; i < NB; i++)
    alt[i] = (uint8_t)(i & 1u);
  for (int c = 0; c < 2; c++)
    for (int p = -1; p <= 1; p++)
      for (int spc = 1; spc <= 4; spc += 3)
        for (int o = 0; o < 3; o++)
          {
            size_t edges = 0, ties = 0, chips = 0, unread = 0, samples = 0;
            size_t bad_sent = 0, bad_truth = 0, unsigned_ = 0;
            for (int q = 0; q < 4; q++)
              {
                dp_air_emitter_t e
                    = emitter (code, fcs[c], q < 3 ? dop[q] : 0.0, 0.0, 50.0,
                               offs[o], 7u);
                e.frame_sym = e.code_only_sym = 0;
                e.sym_rate                    = SYM * (1 + p * 1e-6);
                e.bits                        = alt;
                e.n_bits                      = NB;
                e.spc                         = (unsigned)spc;
                e.track                       = q == 3 ? &track : NULL;
                dp_air_t a;
                if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, n))
                  {
                    DP_CHECK_MSG (0, "the scene is built");
                    continue;
                  }
                DP_CHECK (dp_air_next (&a, x, n));
                const double cps = a.syn[0]->chips_per_symbol;
                const double end = dp_air_truth (&a, 0, n - 1).tx_chips;
                size_t       j   = 2000; /* past the filters' fill */
                for (uint64_t k = offs[o] + 1;; k++)
                  {
                    const uint64_t edge = dp_edge_stored (k, cps);
                    const double   from = (double)edge - 6.0;
                    if ((double)edge + 6.0 > end)
                      break;
                    if (dp_air_truth (&a, 0, j).tx_chips > from)
                      continue; /* it opened before the first sample */
                    size_t lo = j, hi = n - 1; /* the chips only grow */
                    while (hi - lo > 1)
                      {
                        const size_t mid = lo + (hi - lo) / 2;
                        if (dp_air_truth (&a, 0, mid).tx_chips < from)
                          lo = mid;
                        else
                          hi = mid;
                      }
                    double sum[12] = { 0.0 };
                    size_t got[12] = { 0 };
                    for (j = hi; j < n; j++)
                      {
                        const dp_air_truth_t t = dp_air_truth (&a, 0, j);
                        const double         r = t.tx_chips - from;
                        if (r >= 12.0)
                          break;
                        const int    at = (int)floor (r);
                        const double in = r - (double)at;
                        /* the chip the truth gives, as it gave it */
                        const int64_t want
                            = (int64_t)k - ((uint64_t)t.tx_chips < edge);
                        samples++;
                        bad_truth += t.symbol != want;
                        old_wrong += (int64_t)floor (t.tx_chips / cps) != want;
                        ceil_wrong += dp_air_chip_symbol (
                                          (int64_t)ceil (t.tx_chips), cps)
                                      != want;
                        shift_wrong += dp_air_chip_symbol (
                                           (int64_t)t.tx_chips - 1, cps)
                                       != want;
                        if (in < 0.15 || in > 0.85)
                          {
                            unsigned_++;
                            continue;
                          }
                        const double _Complex wipe
                            = cexp (-2.0 * M_PI * I
                                    * (t.car_cycles - floor (t.car_cycles)));
                        sum[at] += creal ((double _Complex)x[j] * wipe
                                          * (code[(size_t)floor (t.code_chips)]
                                                 ? -1.0
                                                 : 1.0));
                        got[at]++;
                      }
                    for (int at = 0; at < 12; at++)
                      {
                        const uint64_t sym = k - (uint64_t)(at < 6);
                        unread += !got[at];
                        /* bit 0 is sent as +1 */
                        bad_sent += (sum[at] > 0.0) != ((sym & 1u) == 0);
                        chips++;
                      }
                    edges++;
                    ties += k % 1989 == 0;
                  }
                DP_CHECK (!dp_air_data_ended (&a));
                dp_air_free (&a);
              }
            printf ("  symbol truth at carrier %d, %+d ppm, %d samples a "
                    "chip, from %zu: %zu edges (%zu at a multiple of 1989), "
                    "%zu chips (%zu unread), %zu sent wrong; %zu samples, "
                    "%zu truth wrong, %zu in no sign\n",
                    c, p, spc, offs[o], edges, ties, chips, unread, bad_sent,
                    samples, bad_truth, unsigned_);
            DP_CHECK (edges > 4 * 45 && chips == 12 * edges && unread == 0);
            DP_CHECK_MSG (bad_sent == 0, "what is sent turns on the edge");
            DP_CHECK_MSG (bad_truth == 0, "the truth turns on that chip");
            DP_CHECK_MSG (!o || ties == 4, "a tie was rendered");
          }
  printf ("  controls: the old formula misnames %zu samples, a ceiling %zu, "
          "a chip's shift %zu\n",
          old_wrong, ceil_wrong, shift_wrong);
  DP_CHECK (old_wrong > 1000 && ceil_wrong > 1000 && shift_wrong > 1000);
  free (x);
  free (alt);
}

/* 8d. The two drifts the header states for the received position
   (doppler#3499), on the objects themselves. The renders above are too short
   to show either.

   The converter: at 10, 11 and 12 MHz, both carriers and 1 to 8 samples a
   chip, the built plan is one Resampler. Its stored step is the exact one
   cut to 32 bits, worked out in integers: fs over spc chip rates is
   21216 fs / (31 fc spc), fs and fc in whole MHz. Over the inputs
   it runs, its phase word is exactly its steps times that stored one, and it
   took every input, so the step is the whole of its rate. What it is short by
   is the drift, its sign and the header's table, to the table's digits.
   Rejects: a rounded-up step, the other sign, one setting's drift for
   another's.

   The channel's resampler at a constant Doppler of 0 and both ends of the
   span: after n outputs its position is behind n requested steps by at most
   n 2^-32 inputs, never ahead, and at a nonzero Doppler here it is behind.
   Behind is older. Rejects: the other sign, a step that loses more, and no
   loss at all. A changing Doppler is not run here: its loss is not proven.

   Position noise: the positions are doubles near 2 million, so the bounds
   allow their spacing, 2^-32, at both ends. */
static void
check_position_drift (void)
{
  static const uint64_t fs_mhz[3] = { 10u, 11u, 12u };
  const double          fcs[2]    = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  /* the header's one copy, 1e-4 chip a second, + older */
  static const double table[3][8][2] = DP_AIR_CONVERTER_DRIFT;
  const size_t        n = 2000000, block = 10000;
  float _Complex     *x = calloc (block, sizeof *x);
  float _Complex     *y = malloc (4 * block * sizeof *y);
  double             *u = malloc (block * sizeof *u);
  double             *p = malloc (2 * block * sizeof *p);
  DP_CHECK (x && y && u && p);
  for (int g = 0; x && y && u && p && g < 6; g++)
    for (unsigned spc = 1; spc <= 8; spc++)
      {
        const int      c = g % 2, m = g / 2; /* carrier, rate */
        const double   chip  = dp_ccsds_415_chip_rate (fcs[c]);
        const double   fs    = (double)fs_mhz[m] * 1e6;
        const uint64_t num   = 21216u * fs_mhz[m];
        const uint64_t den   = 31u * (c ? 2800u : 2200u) * spc;
        const int      up    = num >= den; /* inputs an output, or the other */
        const uint64_t top   = (up ? den : num) << 32;
        const uint64_t under = up ? num : den;
        const uint64_t whole = top / under, cut = top % under;
        dp_RateConverter_state_t *rc
            = dp_RateConverter_create (fs / (spc * chip), 0);
        const int one = rc && rc->n_stages == 1
                        && rc->stage_types[0] == DP_RC_STAGE_RESAMP;
        DP_CHECK_MSG (one, "the plan is one Resampler");
        if (one)
          {
            const dp_resamp_state_t *r = rc->stage_ptrs[0];
            DP_CHECK_MSG (r->phase_inc == whole && cut > 0,
                          "the converter's step is cut, never raised");
            const size_t   runs  = spc == DP_AIR_SPC ? n : n / 10;
            const uint32_t start = r->phase;
            size_t         out   = 0;
            for (size_t i = 0; i < runs; i += block)
              out += dp_RateConverter_execute (rc, x, block, y, 4 * block);
            /* each step is an output when it goes up, an input when down;
               a wrap is an input taken, or an output made */
            const uint64_t steps = up ? out : runs;
            DP_CHECK_MSG ((uint32_t)(r->phase - start)
                              == (uint32_t)(steps * whole),
                          "its phase is its steps times its stored step");
            DP_CHECK ((size_t)((steps * whole + start) >> 32)
                      == (up ? runs : out));
            /* short by cut / top of itself, as signed chips a second */
            const double rel   = (double)cut / (double)top;
            const double drift = (up ? 1.0 : -1.0) * rel * chip;
            const double want  = table[m][spc - 1][c] * 1e-4;
            printf ("  converter at %.0f MHz, carrier %d, %u samples a chip: "
                    "step %u, "
                    "%zu inputs, %+.3e chip a second (+ older), %+.4f chip "
                    "at 20 s, %+.4f at 60, %+.4f at 1,200\n",
                    fs / 1e6, c, spc, r->phase_inc, runs, drift, drift * 20.0,
                    drift * 60.0, drift * 1200.0);
            /* the table's own rounding: half its last digit */
            const double half = fabs (want) >= 1e-3 ? 0.005e-4 : 0.0005e-4;
            DP_CHECK_MSG (fabs (drift - want) <= half,
                          "the drift is the header's, with its sign");
          }
        dp_RateConverter_destroy (rc);
      }

  const double ppm[3] = { 0.0, 1500.0 / 2.2e3, -1500.0 / 2.2e3 };
  for (int q = 0; x && y && u && p && q < 3; q++)
    {
      const double       ratio = 1.0 / (1.0 + ppm[q] * 1e-6);
      dp_resamp_state_t *r     = dp_resamp_create (ratio);
      DP_CHECK (r != NULL);
      if (!r)
        continue;
      memset (u, 0, block * sizeof *u);
      size_t out   = 0;
      double first = 0.0, last = 0.0;
      for (size_t i = 0; i < n; i += block)
        {
          const size_t got
              = dp_resamp_execute_ctrl_pos (r, x, u, block, y, p, 2 * block);
          DP_CHECK (got > 0 && r->consumed == block);
          if (!out && got)
            first = p[0];
          if (got)
            last = (double)i + p[got - 1];
          out += got;
        }
      const double steps  = (double)(out - 1);
      const double behind = steps / ratio - (last - first);
      const double bound  = steps / 4294967296.0;
      const double noise  = 2.0 / 4294967296.0;
      printf ("  channel resampler at %+.6f ppm: %.0f steps, %.3e input "
              "behind, at most %.3e\n",
              ppm[q], steps, behind, bound);
      DP_CHECK_MSG (behind >= -noise && behind <= bound + noise,
                    "the channel is behind, by at most 2^-32 a step");
      DP_CHECK_MSG (q ? behind > noise : fabs (behind) <= noise,
                    "it is behind at a Doppler, and exact at none");
      dp_resamp_destroy (r);
    }
  free (p);
  free (u);
  free (y);
  free (x);
}

/* Move emitter 0's start time on a scene nothing has been rendered from.
   dp_air_truth() reads `lag_s` from the scene's emitter. Only dp_air_next()
   uses the silence set up from it when the scene was built, so a moved
   scene must never be rendered. same_truth() holds the truth to a newly
   built scene's. */
static void
move_start (dp_air_t *a, double lag_s)
{
  DP_CHECK (a->n_out == 0);
  a->em[0].lag_s = lag_s;
}

/* Whether emitter 0's truth is the same in both scenes at sample `k`, bit
   for bit (so a NaN equals itself), field by field: a struct's padding is
   not its value. */
static int
same_truth (const dp_air_t *a, const dp_air_t *b, uint64_t k)
{
  const dp_air_truth_t s = dp_air_truth (a, 0, k);
  const dp_air_truth_t t = dp_air_truth (b, 0, k);
  return memcmp (&s.car_cycles, &t.car_cycles, sizeof s.car_cycles) == 0
         && memcmp (&s.car_hz, &t.car_hz, sizeof s.car_hz) == 0
         && memcmp (&s.code_chips, &t.code_chips, sizeof s.code_chips) == 0
         && memcmp (&s.tx_chips, &t.tx_chips, sizeof s.tx_chips) == 0
         && memcmp (&s.level_db, &t.level_db, sizeof s.level_db) == 0
         && s.symbol == t.symbol && s.on == t.on;
}

/* 8c. The first chip on the air begins half a synth sample before the first
   sample, as every chip does, and the truth says so on both sides of that
   edge: the frame's symbol and a code phase from there, neither before it.
   Start times a fraction of a generator sample apart put receive samples on
   both sides, at both carriers, at no Doppler, both ends of the span and a
   changing track, starting the frame at symbol 0, inside its code-only window
   and on its first data symbol.

   The rendered signal says where the chip starts. At no Doppler, its mean
   in the half sample centered on -0.5 is nearer half strength than in the
   one centered on 0, so the chip starts at -0.5, not at the first sample.
   Those two cases build a scene for each start time. The others render
   nothing, so each moves one scene's start; at the last start, the farthest
   from where the scene was built, its truth is a new scene's.
   Rejects: off the air until the first sample itself (s < 0); a truth that
   uses the start its scene was built with. */
static void
check_first_chip (const uint8_t *code)
{
  static const double  kt[3] = { 0.0, 0.0012, 1.0 };
  static const double  kf[3] = { -1500.0, 1500.0, 1500.0 };
  static const double  kl[3] = { 0.0, 0.0, 0.0 };
  const dp_air_track_t track = { kt, kf, kl, 3 };
  const double dop[3] = { 0.0, DP_CCSDS_415_SPAN_HZ, -DP_CCSDS_415_SPAN_HZ };
  const size_t frames[3] = { 0, 7, DP_CCSDS_415_CODE_ONLY_SYM };
  const size_t n         = 7000;
  float _Complex *x      = malloc (n * sizeof *x);
  DP_CHECK (x != NULL);
  for (int c = 0; x && c < 2; c++)
    for (int f = 0; f < 3; f++)
      for (int q = 0; q < 4; q++)
        {
          const int    plain = f == 0 && q == 0;
          const double fc    = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
          size_t       first = 0, before = 0, wrong = 0, cnt[2] = { 0, 0 };
          double       sum[2] = { 0.0, 0.0 };
          const int    starts = plain ? 400 : 60;
          dp_air_t     a;
          for (int v = 0; v < starts; v++)
            {
              dp_air_emitter_t e = emitter (code, fc, q < 3 ? dop[q] : 0.0,
                                            0.0, 50.0, frames[f], 1u);
              e.track            = q == 3 ? &track : NULL;
              e.lag_s = 0.0005 + v * (plain ? 0.37e-7 : 0.37e-7 * 400 / 60);
              if (!plain && v)
                move_start (&a, e.lag_s);
              else if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, n)
                       || (plain && !dp_air_next (&a, x, n)))
                {
                  DP_CHECK_MSG (0, "the scene is built");
                  dp_air_free (&a);
                  if (!plain)
                    break; /* there is no scene to move */
                  continue;
                }
              for (size_t k = 5000; k < 6000; k++)
                {
                  const dp_air_truth_t t = dp_air_truth (&a, 0, k);
                  /* from the first chip's start, in synth samples */
                  const double s = (t.tx_chips - a.skip_chips[0]) * a.spc[0];
                  if (s >= 0.0 && s < 0.5)
                    {
                      first++;
                      wrong += t.symbol != (int64_t)frames[f]
                               || isnan (t.code_chips);
                    }
                  else if (s < 0.0 && s > -2.0)
                    {
                      before++;
                      wrong += t.symbol != -1 || !isnan (t.code_chips);
                    }
                  /* the signal about s = 0 (the chip's start) and 0.5 (the
                     first sample), a half sample wide each */
                  for (int b = 0; plain && b < 2; b++)
                    if (fabs (s - 0.5 * b) < 0.25)
                      {
                        sum[b] += (code[0] ? -1.0 : 1.0) * crealf (x[k]);
                        cnt[b]++;
                      }
                }
              if (!plain && v == starts - 1)
                {
                  dp_air_t fresh;
                  size_t   differ = 0;
                  if (dp_air_init (&fresh, &e, 1, FS, NAN, 0u, n))
                    {
                      DP_CHECK (fresh.lag[0] != a.lag[0]);
                      DP_CHECK (fresh.skip_chips[0] == a.skip_chips[0]
                                && fresh.spc[0] == a.spc[0]);
                      for (size_t k = 5000; k < 6000; k++)
                        differ += !same_truth (&a, &fresh, k);
                      DP_CHECK_MSG (differ == 0,
                                    "a moved scene's truth is a new one's");
                      dp_air_free (&fresh);
                    }
                  else
                    DP_CHECK_MSG (0, "the new scene is built");
                }
              if (plain || v == starts - 1)
                dp_air_free (&a);
            }
          printf ("  first chip at carrier %d, frame start %zu, Doppler %d: "
                  "%zu samples in its first half sample, %zu just before it, "
                  "%zu wrong\n",
                  c, frames[f], q, first, before, wrong);
          DP_CHECK (first > 10 && before > 10);
          DP_CHECK_MSG (wrong == 0, "on the air from the first chip's start");
          if (plain)
            {
              DP_CHECK (cnt[0] > 50 && cnt[1] > 50);
              const double at0 = sum[0] / (double)cnt[0];
              const double at1 = sum[1] / (double)cnt[1];
              printf ("    the signal is %.3f about the chip's start and "
                      "%.3f about the first sample\n",
                      at0, at1);
              DP_CHECK_MSG (fabs (at0 - 0.5) < fabs (at1 - 0.5),
                            "the signal's half strength is at the chip's "
                            "start");
            }
        }
  free (x);
}

/* The first of the first `n` receive samples at or past chip `chips` (the
   chips only grow). */
static size_t
sample_at (const dp_air_t *a, size_t n, double chips)
{
  size_t lo = 0, hi = n - 1;
  DP_CHECK (dp_air_truth (a, 0, hi).tx_chips > chips);
  while (hi - lo > 1)
    {
      const size_t mid = lo + (hi - lo) / 2;
      if (dp_air_truth (a, 0, mid).tx_chips < chips)
        lo = mid;
      else
        hi = mid;
    }
  return hi;
}

/* The truth about symbol `k`'s edge: at every sample of the 6 chips each
   side, the symbol of the integer edge. Counts them, and the wrong ones. */
static void
edge_truth (const dp_air_t *a, uint64_t k, size_t n, size_t *samples,
            size_t *wrong)
{
  const double edge = (double)dp_edge_stored (k, a->syn[0]->chips_per_symbol);
  DP_CHECK (dp_air_truth (a, 0, n - 1).tx_chips > edge + 6.0);
  for (size_t j = sample_at (a, n, edge - 6.0); j < n; j++)
    {
      const dp_air_truth_t t = dp_air_truth (a, 0, j);
      if (t.tx_chips >= edge + 6.0)
        break;
      (*samples)++;
      *wrong
          += t.symbol != (int64_t)k - ((uint64_t)t.tx_chips < (uint64_t)edge);
    }
}

/* Every change dp_ber_lock_transitions() finds, as pull-in lists them: each
   call starts at the last change. */
static size_t
change_list (const uint8_t *up, const uint8_t *data, size_t n, int64_t *list,
             size_t cap)
{
  size_t  from = 0, m = 0;
  int64_t at = -1;
  while (dp_ber_lock_transitions (up, data, n, from, &at) > 0 && at >= 0)
    {
      if (m < cap)
        list[m] = at;
      m++;
      from = (size_t)at;
    }
  return m;
}

/* 8f. The decision a pull-in block makes on `symbol`: is the block's middle
   sample in the frame's data, or in its code-only window? The old and new
   truth read the same samples of one scene, and each is checked against its
   own expected answer. The OLD rule is the formula this replaced, on the
   truth's own chip. No receiver and no trial signal.

   Three cases at both carriers, each with blocks of pull-in's 4,096 samples
   and one block's middle placed by the start time:
   - "edge": past symbol 275's unrounded start and before the chip it opens
     on. Old data, new code-only (what is sent): one flag differs. A lock
     flag down on that block alone is then one change to the old rule, on
     the next block (the old rule's first data block is the one that is
     down, and the next is up), and none to the new.
   - "before" and "after": aimed 3.5 chips before and after that chip, and
     taken from 2 to 5 chips from it. The rules agree
     on every block, and so do the counts and the lists.

   pi_works() needs a count of 0 and a fixed list, and is static in pull-in
   with a whole draw's inputs. So this shows that the count and list it reads
   can change, and DOES NOT run or prove a changed verdict. */
static void
check_window_decision (const uint8_t *code)
{
  enum
  {
    PUSH   = 4096,
    AROUND = 8 /* blocks each side of the one that is placed */
  };
  static const char *const name[3] = { "edge", "before", "after" };
  const uint64_t           k       = DP_CCSDS_415_CODE_ONLY_SYM;
  const size_t             n       = (size_t)(0.2 * FS);
  for (int c = 0; c < 2; c++)
    for (int w = 0; w < 3; w++)
      {
        /* one scene finds the edge's sample, then moves its start later by
           what puts a block's middle there, plus a fraction. A new scene
           built at that start gives the answers, and its truth is the moved
           scene's at every block. Rejects: a truth that uses the start its
           scene was built with. */
        int              placed = 0;
        dp_air_emitter_t e
            = emitter (code, c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO, 0.0,
                       0.0, 50.0, 0, 1u);
        dp_air_t seek, a;
        if (!dp_air_init (&seek, &e, 1, FS, NAN, 0u, 16))
          {
            DP_CHECK_MSG (0, "the scene is built");
            continue;
          }
        const double cps  = seek.syn[0]->chips_per_symbol;
        const double edge = (double)dp_edge_stored (k, cps);
        const double aim  = w == 0   ? edge - 0.2
                            : w == 1 ? edge - 3.5
                                     : edge + 3.5;
        const size_t j    = sample_at (&seek, n, aim);
        const size_t b    = j / PUSH + 1;
        const size_t mid  = b * PUSH + PUSH / 2;
        for (int v = 0; v < 400 && !placed; v++)
          {
            e.lag_s = ((double)(mid - j) + (v - 200) * 0.01) / FS;
            move_start (&seek, e.lag_s);
            const double tx = dp_air_truth (&seek, 0, mid).tx_chips;
            placed          = w == 0   ? tx > (double)k * cps && tx < edge
                              : w == 1 ? tx > edge - 5.0 && tx < edge - 2.0
                                       : tx > edge + 2.0 && tx < edge + 5.0;
            if (placed)
              {
                if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, 16))
                  {
                    DP_CHECK_MSG (0, "the new scene is built");
                    break;
                  }
                size_t moved = 0; /* samples where the two truths differ */
                for (size_t q = 0; q < 2 * AROUND + 1; q++)
                  moved += !same_truth (&seek, &a,
                                        (b + q - AROUND) * PUSH + PUSH / 2);
                DP_CHECK (a.lag[0] != seek.lag[0]);
                DP_CHECK_MSG (moved == 0,
                              "a moved scene's truth is a new one's, "
                              "at each block");
                uint8_t old_d[2 * AROUND + 1], new_d[2 * AROUND + 1];
                uint8_t up[2 * AROUND + 1];
                size_t  differ = 0, at = 0;
                for (size_t q = 0; q < 2 * AROUND + 1; q++)
                  {
                    const dp_air_truth_t t = dp_air_truth (
                        &a, 0, (b + q - AROUND) * PUSH + PUSH / 2);
                    const int64_t was = (int64_t)floor (t.tx_chips / cps);
                    old_d[q]          = was % DP_CCSDS_415_FRAME_SYM
                                        >= DP_CCSDS_415_CODE_ONLY_SYM;
                    new_d[q]          = t.symbol >= 0
                                        && t.symbol % DP_CCSDS_415_FRAME_SYM
                                               >= DP_CCSDS_415_CODE_ONLY_SYM;
                    /* the flag is down on the placed block alone */
                    up[q] = q != AROUND;
                    if (old_d[q] != new_d[q])
                      {
                        differ++;
                        at = q;
                      }
                  }
                int64_t      lo[4] = { -9, -9, -9, -9 };
                int64_t      ln[4] = { -9, -9, -9, -9 };
                const size_t no
                    = change_list (up, old_d, 2 * AROUND + 1, lo, 4);
                const size_t nn
                    = change_list (up, new_d, 2 * AROUND + 1, ln, 4);
                int64_t      fo = -9, fn = -9;
                const size_t co = dp_ber_lock_transitions (
                    up, old_d, 2 * AROUND + 1, 0, &fo);
                const size_t cn = dp_ber_lock_transitions (
                    up, new_d, 2 * AROUND + 1, 0, &fn);
                printf ("  %s block at carrier %d: chip %.3f, the edge "
                        "%.0f; %zu flags differ; old count %zu list [%lld], "
                        "new count %zu list [%lld]\n",
                        name[w], c, tx, edge, differ, co, (long long)lo[0], cn,
                        (long long)ln[0]);
                if (w == 0)
                  {
                    DP_CHECK_MSG (differ == 1 && at == AROUND
                                      && old_d[AROUND] == 1
                                      && new_d[AROUND] == 0,
                                  "old data, new code-only, on that block");
                    DP_CHECK_MSG (co == 1 && fo == AROUND + 1 && no == 1
                                      && lo[0] == AROUND + 1,
                                  "the old rule counts and lists one change");
                    DP_CHECK_MSG (cn == 0 && fn == -1 && nn == 0
                                      && ln[0] == -9,
                                  "the new rule counts and lists none");
                  }
                else
                  {
                    /* before: the block is in the window (not looked at);
                       after: it is the first data block, down, then up */
                    const size_t  want  = w == 1 ? 0 : 1;
                    const int64_t where = w == 1 ? -9 : AROUND + 1;
                    DP_CHECK_MSG (differ == 0 && new_d[AROUND] == (w == 2),
                                  "an ordinary block has one answer");
                    DP_CHECK_MSG (co == want && cn == want && fo == fn
                                      && no == want && nn == want
                                      && lo[0] == where && ln[0] == where,
                                  "and one count and list");
                  }
                dp_air_free (&a);
              }
          }
        dp_air_free (&seek);
        DP_CHECK_MSG (placed, "a block's middle was placed");
      }
}

/* 8e. Where the stream changes: the truth's symbol at the frame's edges
   (the code-only window's end, the frame's, the next window's) and around a
   Doppler track's knot, at each Doppler. Then the two ends.

   - An emitter that sets (`off_s`) is off from that sample on and renders
     silence there. That flag is all it changes: the symbol and the chips
     are the ones of the same emitter that never sets.
   - A payload sent once (30 bits) ends on its last symbol's last chip:
     sign before it, silence after, and no bit for symbol 30. The truth still
     counts symbols past it.
   Rejects: an edge a chip off, an end a sample off, an end that moves a
   symbol. */
static void
check_frame_track_and_ends (const uint8_t *code)
{
  static const double  kt[3] = { 0.0, 0.1, 1.0 };
  static const double  kf[3] = { -1500.0, 1500.0, -1500.0 };
  static const double  kl[3] = { 0.0, 0.0, 0.0 };
  const dp_air_track_t track = { kt, kf, kl, 3 };
  const double dop[3] = { 0.0, DP_CCSDS_415_SPAN_HZ, -DP_CCSDS_415_SPAN_HZ };
  /* the knot at 0.1 s is at symbol 300 */
  const uint64_t ks[] = { 1,   2,   274, 275,  276,  298,  299,  300,
                          301, 302, 999, 1000, 1001, 1274, 1275, 1276 };
  for (int c = 0; c < 2; c++)
    for (int q = 0; q < 4; q++)
      {
        const double     fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
        dp_air_emitter_t e
            = emitter (code, fc, q < 3 ? dop[q] : 0.0, 0.0, 50.0, 0, 1u);
        e.track = q == 3 ? &track : NULL;
        dp_air_t a;
        if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, 16))
          {
            DP_CHECK_MSG (0, "the scene is built");
            continue;
          }
        size_t samples = 0, wrong = 0;
        for (size_t i = 0; i < sizeof ks / sizeof *ks; i++)
          edge_truth (&a, ks[i], (size_t)(0.5 * FS), &samples, &wrong);
        printf ("  frame and track edges at carrier %d, Doppler %d: %zu "
                "samples, %zu wrong\n",
                c, q, samples, wrong);
        DP_CHECK (samples > 30 * (sizeof ks / sizeof *ks));
        DP_CHECK_MSG (wrong == 0, "the truth turns on each edge's chip");
        dp_air_free (&a);
      }

  const size_t    n = 140000; /* 38 symbols */
  float _Complex *x = malloc (n * sizeof *x);
  float _Complex *y = malloc (n * sizeof *y);
  DP_CHECK (x && y);
  for (int c = 0; x && y && c < 2; c++)
    {
      const double     fc  = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      const size_t     ks0 = 60000; /* the first sample it is off */
      dp_air_emitter_t e = emitter (code, fc, 0.0, 0.0, 50.0, 0, 1u), g = e;
      g.off_s = ((double)ks0 - 0.5) / FS;
      dp_air_t  a, b;
      const int ok = dp_air_init (&a, &e, 1, FS, NAN, 0u, n);
      if (!ok || !dp_air_init (&b, &g, 1, FS, NAN, 0u, n))
        {
          DP_CHECK_MSG (0, "the scenes are built");
          if (ok)
            dp_air_free (&a);
          continue;
        }
      DP_CHECK (dp_air_next (&a, x, n) && dp_air_next (&b, y, n));
      size_t moved = 0, flag = 0, loud = 0, same = 0;
      for (size_t k = ks0 - 2000; k < ks0 + 2000; k++)
        {
          const dp_air_truth_t t = dp_air_truth (&a, 0, k);
          const dp_air_truth_t u = dp_air_truth (&b, 0, k);
          moved += t.symbol != u.symbol || t.tx_chips != u.tx_chips
                   || t.code_chips != u.code_chips;
          flag += !t.on || u.on != (k < ks0);
          same += k < ks0 && x[k] == y[k];
          loud += k >= ks0 && (crealf (y[k]) != 0.0f || cimagf (y[k]) != 0.0f);
        }
      printf ("  emitter's end at carrier %d: %zu moved, %zu flags wrong, "
              "%zu of 2000 samples before it the same, %zu after it heard\n",
              c, moved, flag, same, loud);
      DP_CHECK_MSG (moved == 0, "setting moves no symbol or chip");
      DP_CHECK_MSG (flag == 0, "off from its set sample on, and not before");
      DP_CHECK_MSG (same == 2000 && loud == 0,
                    "the signal stops on that sample");
      dp_air_free (&a);
      dp_air_free (&b);

      /* the payload's end */
      uint8_t bits[30];
      for (int i = 0; i < 30; i++)
        bits[i] = (uint8_t)(i & 1);
      e.frame_sym = e.code_only_sym = 0;
      e.bits                        = bits;
      e.n_bits                      = 30;
      if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, n))
        {
          DP_CHECK_MSG (0, "the scene is built");
          continue;
        }
      DP_CHECK (dp_air_next (&a, x, n));
      DP_CHECK (dp_air_symbol_bit (&a, 0, 29) == 1
                && dp_air_symbol_bit (&a, 0, 30) == -1);
      const double end
          = (double)dp_edge_stored (30, a.syn[0]->chips_per_symbol);
      double sum[2]  = { 0.0, 0.0 };
      size_t got[2]  = { 0, 0 };
      size_t samples = 0, wrong = 0;
      for (size_t k = 0; k < n; k++)
        {
          const dp_air_truth_t t    = dp_air_truth (&a, 0, k);
          const double         r    = t.tx_chips - end;
          const int            side = r >= 2.0 && r < 6.0     ? 1
                                      : r >= -6.0 && r < -2.0 ? 0
                                                              : -1;
          if (side < 0)
            continue;
          sum[side] += cabsf (x[k]);
          got[side]++;
        }
      edge_truth (&a, 30, n, &samples, &wrong);
      DP_CHECK (got[0] > 5 && got[1] > 5 && samples > 20);
      const double was = sum[0] / (double)got[0];
      const double is  = sum[1] / (double)got[1];
      printf ("  payload's end at carrier %d: %.3f before it, %.4f after; %zu "
              "truth samples, %zu wrong\n",
              c, was, is, samples, wrong);
      DP_CHECK_MSG (was > 0.5 && is < 0.1 * was,
                    "the payload stops on its last chip");
      DP_CHECK_MSG (wrong == 0, "the truth counts on past it");
      DP_CHECK (dp_air_data_ended (&a));
      dp_air_free (&a);
    }
  free (y);
  free (x);
}

/* 8g. dp_air_truth() takes its rate from the synth that sends the data. In
   the same scene, one thing changes: the synth's stored chips a symbol, by
   one unit in the last place, up or down. At a tie or a near-tie, that moves
   a symbol's edge by a chip (dp_edge_stored(), in integers). So on the chip
   between the two edges, the symbol must be one with the first value and
   another with the second. Each scene is used for nothing else, and its
   saved value goes back after each case. Nothing is rendered, so the only
   error in which chip a sample is on is the truth's own arithmetic. The
   sample taken is the one deepest in the chip, and it must be farther from
   both of the chip's edges than that case's limit: the header's 1.5e-11
   chip, plus 64 spacings of doubles at that position. Every build finds its
   own cases from its stored rate. A carrier and direction with none is
   printed as 0 and isn't covered.

   Every other check here passes if the truth works the rate out again as
   chip_rate / sym_rate, because the two often have the same value. That
   never follows the synth's, so it fails here. Rejects: a rate formed
   again, whatever its value. */
static void
check_stored_rate (const uint8_t *code)
{
  enum
  {
    TAKE = 8 /* cases a carrier and direction at most */
  };
  const size_t n     = (size_t)(70.0 * FS); /* 70 s: past the last symbol */
  size_t       total = 0;
  for (int c = 0; c < 2; c++)
    for (int up = 0; up < 2; up++)
      {
        dp_air_emitter_t e
            = emitter (code, c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO, 0.0,
                       0.0, 50.0, 0, 1u);
        dp_air_t a;
        if (!dp_air_init (&a, &e, 1, FS, NAN, 0u, 16))
          {
            DP_CHECK_MSG (0, "the scene is built");
            continue;
          }
        const double saved = a.syn[0]->chips_per_symbol;
        const double moved = nextafter (saved, up ? INFINITY : 0.0);
        size_t       cases = 0, wrong_saved = 0, wrong_moved = 0;
        double       least = INFINITY; /* from a chip's edge, over the cases */
        for (uint64_t k = 1; k <= 200000u && cases < TAKE; k++)
          {
            const uint64_t was = dp_edge_stored (k, saved);
            const uint64_t is  = dp_edge_stored (k, moved);
            if (was == is)
              continue;
            /* the first chip of the earlier edge's symbol: k there, and k - 1
               under the other value */
            const uint64_t chip     = was < is ? was : is;
            const int64_t  by_saved = (int64_t)k - (chip < was);
            const int64_t  by_moved = (int64_t)k - (chip < is);
            size_t         j        = 0;
            double         deep     = -1.0;
            for (size_t i = sample_at (&a, n, (double)chip); i < n; i++)
              {
                const double in
                    = dp_air_truth (&a, 0, i).tx_chips - (double)chip;
                if (in >= 1.0)
                  break;
                if (fmin (in, 1.0 - in) > deep)
                  {
                    deep = fmin (in, 1.0 - in);
                    j    = i;
                  }
              }
            const double tx = (double)chip;
            const double limit
                = 1.5e-11 + 64.0 * (nextafter (tx, INFINITY) - tx);
            least = fmin (least, deep);
            DP_CHECK_MSG (deep > limit && by_saved != by_moved,
                          "a sample surely on the chip between the edges");
            wrong_saved += dp_air_truth (&a, 0, j).symbol != by_saved;
            a.syn[0]->chips_per_symbol = moved;
            wrong_moved += dp_air_truth (&a, 0, j).symbol != by_moved;
            a.syn[0]->chips_per_symbol = saved;
            cases++;
          }
        printf ("  stored rate at carrier %d, one step %s: %zu cases (stored "
                "%a, moved %a), the nearest %.3f chip from an edge; %zu "
                "wrong with the stored value, %zu with the moved one%s\n",
                c, up ? "up" : "down", cases, saved, moved,
                cases ? least : 0.0, wrong_saved, wrong_moved,
                cases ? "" : " (NOT COVERED on this build)");
        DP_CHECK_MSG (wrong_saved == 0, "the stored rate's own edges");
        DP_CHECK_MSG (wrong_moved == 0,
                      "the truth follows the synth's stored rate");
        DP_CHECK (a.syn[0]->chips_per_symbol == saved);
        total += cases;
        dp_air_free (&a);
      }
  DP_CHECK_MSG (total > 0, "a moved stored rate changed a symbol");
}

/* The track's segment search (dp_air_track_seg) against the linear scan it
   replaced, which is kept here verbatim as the reference: dp_air_track_f()
   and dp_air_track_lvl() must return the SAME BITS as the scan's versions at
   every knot, a hair either side of each, the middle of each segment, before
   the first and past the last, and at a quarter of a million random times, on
   a 2,000-knot track. They are all the scene calls, so a stream rendered
   through them is the same stream. Sabotage, each red: the comparison `>=`
   made `>` (a time exactly on a knot lands in the segment before it), and
   the search's upper end one knot short. */
static double
ref_track_f (const dp_air_track_t *k, double t)
{
  if (t >= k->t[k->n - 1])
    return k->f_hz[k->n - 1];
  size_t j = 0;
  while (j + 1 < k->n && t >= k->t[j + 1])
    j++;
  const double w = (t - k->t[j]) / (k->t[j + 1] - k->t[j]);
  return k->f_hz[j] + w * (k->f_hz[j + 1] - k->f_hz[j]);
}

static double
ref_track_lvl (const dp_air_track_t *k, double t)
{
  if (t >= k->t[k->n - 1])
    return k->lvl_db[k->n - 1];
  size_t j = 0;
  while (j + 1 < k->n && t >= k->t[j + 1])
    j++;
  const double w = (t - k->t[j]) / (k->t[j + 1] - k->t[j]);
  return k->lvl_db[j] + w * (k->lvl_db[j + 1] - k->lvl_db[j]);
}

static int
same_bits (double a, double b)
{
  return memcmp (&a, &b, sizeof a) == 0;
}

/* Both functions at one time, the bits compared. */
static size_t
track_differs_at (const dp_air_track_t *k, double q)
{
  return (size_t)!same_bits (dp_air_track_f (k, q), ref_track_f (k, q))
         + (size_t)!same_bits (dp_air_track_lvl (k, q), ref_track_lvl (k, q));
}

/* Every time the search could be asked about on one track; the number of
   times is added to *calls, the bit differences returned. */
static size_t
track_identity (const dp_air_track_t *k, uint64_t *st, size_t randoms,
                size_t *calls)
{
  size_t bad = track_differs_at (k, -1.0)
               + track_differs_at (k, k->t[k->n - 1] + 1.0);
  *calls += 2;
  for (size_t i = 0; i < k->n; i++)
    {
      bad += track_differs_at (k, k->t[i]);
      bad += track_differs_at (k, nextafter (k->t[i], -INFINITY));
      bad += track_differs_at (k, nextafter (k->t[i], INFINITY));
      *calls += 3;
      if (i + 1 < k->n)
        {
          bad += track_differs_at (k, 0.5 * (k->t[i] + k->t[i + 1]));
          *calls += 1;
        }
    }
  for (size_t i = 0; i < randoms; i++)
    {
      bad += track_differs_at (k, dp_uni64 (st) * (k->t[k->n - 1] + 0.1));
      *calls += 1;
    }
  return bad;
}

static void
test_track_segment (void)
{
  enum
  {
    NK = 2000
  };
  static double t[NK], f[NK], l[NK];
  uint64_t      st    = 0x9E3779B97F4A7C15ull;
  size_t        calls = 0, bad = 0;
  /* the smallest shapes callers use (2 and 3 knots) and a pass's (2,000) */
  static const size_t shapes[] = { 2, 3, NK };
  for (size_t s = 0; s < sizeof shapes / sizeof shapes[0]; s++)
    {
      double at = 0.0;
      for (size_t i = 0; i < shapes[s]; i++)
        {
          at += 0.001 + 0.04 * dp_uni64 (&st);
          t[i] = at;
          f[i] = 4000.0 * (dp_uni64 (&st) - 0.5);
          l[i] = 6.0 * (dp_uni64 (&st) - 0.5);
        }
      dp_air_track_t k = { t, f, l, shapes[s] };
      bad += track_identity (&k, &st, shapes[s] == NK ? 250000u : 20000u,
                             &calls);
    }
  printf ("  track segment search: %zu times, %zu bit differences from the "
          "scan\n",
          calls, bad);
  DP_CHECK_MSG (bad == 0,
                "the segment search returns the scan's bits at every time");
}

/* Two emitters on the synth's PRBS send one sequence at two shifts, so a
 * scene of them is refused whatever their seeds; each with its own payload,
 * or one of the two, is not, and neither are two of code alone, which have
 * no data. Sabotage: the count's limit at 2 -> the refusals go red; the
 * code-only case left out -> the last check goes red. */
static int
test_shared_prbs_refused (const uint8_t *code, const uint8_t *bits,
                          size_t n_bits)
{
  dp_air_emitter_t e[3];
  dp_air_t         a;
  for (int i = 0; i < 3; i++)
    e[i] = emitter (code, DP_CCSDS_415_FC_LO, 200.0 * i, 0.0, 50.0, 0,
                    11u + (uint32_t)i);
  DP_CHECK (!dp_air_init (&a, e, 2, FS, NAN, 0u, 4096));
  DP_CHECK (!dp_air_init (&a, e, 3, FS, NAN, 0u, 4096));
  e[1].bits   = bits;
  e[1].n_bits = n_bits;
  DP_CHECK (!dp_air_init (&a, e, 3, FS, NAN, 0u, 4096)); /* 0 and 2 */
  DP_CHECK (dp_air_init (&a, e, 2, FS, NAN, 0u, 4096));
  dp_air_free (&a);
  e[0].code_only_sym = e[2].code_only_sym = e[0].frame_sym;
  e[1]                                    = e[2];
  DP_REQUIRE (e[0].frame_sym > 0);
  DP_CHECK (dp_air_init (&a, e, 2, FS, NAN, 0u, 4096));
  dp_air_free (&a);
  return 0;
}

/* The truth follows a track's channel over a long pass (#1856, #3499): 60 s
   about the peak of the fastest pass at 350 km, at 2.8 GHz, as a plain tone
   (one code of +1 chips, no data), so the stream over the truth's carrier is
   a constant. The channel's step is cut to 2^-32 of an input sample whatever
   the sample rate, so the rate here is low and the drift is the real one.
   The control is the truth without dp_air_note_lag()'s reading, the track's
   own integral: it ends 33 cycles off. */
static int
check_track_lag (void)
{
  enum
  {
    BLK = 4000
  };
  const double   fs = 100e3, dur = 60.0, fc = DP_CCSDS_415_FC_HI;
  static uint8_t ones[1023]; /* 0 is a +1 chip */
  static float _Complex x[BLK];
  dp_pass_t      p;
  dp_air_track_t tr;
  DP_REQUIRE (dp_pass_worst (&p, 350.0, 10.0));
  dp_pass_track (&p, fc, -30.0, dur, NAN, &tr);
  dp_air_emitter_t e = { .code          = ones,
                         .code_len      = 1023,
                         .chip_rate     = 24e3,
                         .sym_rate      = 100.0,
                         .carrier_hz    = fc,
                         .cn0_dbhz      = 50.0,
                         .code_only_sym = 1000,
                         .frame_sym     = 1000,
                         .seed          = 1u,
                         .track         = &tr };
  dp_air_t         a;
  DP_REQUIRE (dp_air_init (&a, &e, 1, fs, NAN, 0u, BLK));
  double worst = 0.0, off = 0.0, prev = 0.0;
  for (size_t b = 0; b < (size_t)(dur * fs) / BLK; b++)
    {
      DP_REQUIRE (dp_air_next (&a, x, BLK));
      for (size_t j = b ? 0 : 100; j < BLK; j += 100)
        {
          const uint64_t k   = (uint64_t)b * BLK + j;
          const double   got = carg ((double _Complex)x[j]) / (2.0 * M_PI);
          const double   r   = got - dp_air_truth (&a, 0, k).car_cycles;
          const double   c   = got - dp_air_track_phase (&tr, (double)k / fs);
          worst              = fmax (worst, fabs (r - floor (r + 0.5)));
          off += c - prev - floor (c - prev + 0.5);
          prev = c;
        }
    }
  printf ("  a pass's truth over %.0f s at 2.8 GHz: within %.2e cycles of "
          "the signal; the track's own integral ends %.2f cycles off\n",
          dur, worst, off);
  DP_CHECK_MSG (worst < 1e-3, "the truth is the signal's carrier phase");
  DP_CHECK_MSG (fabs (off) > 10.0,
                "control: without the channel's reading the truth is off");
  dp_air_free (&a);
  dp_pass_track_free (&tr);
  return 0;
}

int
main (void)
{
  static uint8_t code[1023];
  dp_dsss_gold_1023 (code);
  const size_t    n = 1u << 20;
  float _Complex *x = malloc (n * sizeof *x);
  DP_REQUIRE (x != NULL);

  /* A payload for the second emitter of a pair: more bits than any pair
     below is on the air for. */
  static uint8_t own_bits[4096];
  uint32_t       st = 4055u;
  for (size_t i = 0; i < sizeof own_bits; i++)
    own_bits[i] = dp_bit (&st) > 0;

  test_track_segment ();
  DP_REQUIRE (test_shared_prbs_refused (code, own_bits, sizeof own_bits) == 0);

  /* 0. The point the header states is the one the design page tabulates;
     the retired 3.069 Mcps point fails the same predicate. */
  DP_CHECK_MSG (
      s415_matches_table (dp_ccsds_415_chip_rate,
                          dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB,
                                            DP_CCSDS_415_SYM_TEST)),
      "dp_s415_test.h reproduces the design table's derived rows");
  DP_CHECK_MSG (!s415_matches_table (
                    chip_3069, dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB,
                                                 DP_CCSDS_415_SYM_TEST)),
                "control: the retired 3.069 Mcps point does not");

  /* 1. Noise at the reference: 70.41 dB-Hz over 11 MSa/s is 0 dB a
     sample, so its power is 1.0 over both rails. */
  {
    dp_air_t a;
    DP_REQUIRE (dp_air_init (&a, NULL, 0, FS, 10.0 * log10 (FS), 5u, n));
    DP_REQUIRE (dp_air_next (&a, x, n));
    const double p = mean_power (x, n);
    printf ("  noise power at its reference: %.4f (1.0)\n", p);
    DP_CHECK (fabs (p - 1.0) < 0.01);
    dp_air_free (&a);
  }

  /* 2. A clean emitter at each 415.1 carrier: its power is what of the
     chip spectrum the front end's band keeps, +-fs/2 at 4 samples a chip
     decimated to fs, at each rate the point's tools run at. Two 10 dB
     apart are 10 dB apart. */
  for (int k = 0; k < 6; k++)
    {
      const int        c  = k % 2;
      const double     fs = 1e6 * (double)(10 + k / 2); /* 10, 11, 12 */
      const double     fc = c ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      dp_air_emitter_t e  = emitter (code, fc, 0.0, 0.0, 50.0, 0, 3u);
      dp_air_t         a;
      DP_REQUIRE (dp_air_init (&a, &e, 1, fs, NAN, 0u, n));
      DP_REQUIRE (dp_air_next (&a, x, n));
      const double p    = mean_power (x + 4096, n - 4096);
      const double want = in_band (0.5 * fs / e.chip_rate);
      printf ("  emitter power at %.0f MSa/s, %.1f GHz: %.4f, in-band "
              "sinc^2 %.4f\n",
              fs / 1e6, fc / 1e9, p, want);
      /* The equation is a brickwall at fs/2; the resampler's transition
         band passes a little past it, so the power sits at or above it, and
         within 0.2 dB (the most printed is 0.17, 12 MSa/s at 2.2 GHz). A
         scene that ignored fs reads the 11 MSa/s power and is red at 10
         MSa/s and 2.2 GHz. */
      DP_CHECK (p >= want - 0.002);
      DP_CHECK (10.0 * log10 (p / want) < 0.2);
      dp_air_free (&a);

      dp_air_emitter_t two[2] = { e, e };
      two[1].cn0_dbhz         = 40.0;
      two[1].seed             = 9u;
      two[1].bits             = own_bits;
      two[1].n_bits           = sizeof own_bits;
      DP_REQUIRE (dp_air_init (&a, two, 2, fs, 50.0, 0u, n));
      DP_CHECK (
          fabs (20.0 * log10 ((double)a.amp[1] / (double)a.amp[0]) + 10.0)
          < 1e-6);
      DP_CHECK (fabs ((double)a.amp[0] - 1.0) < 1e-6);
      dp_air_free (&a);
    }

  /* 3 and 4. One clean emitter at 2.8 GHz (2.69 samples a chip), 700 Hz
     off and ramping at 400 Hz/s, its frame start drawn at symbol 618.
     Despread whole code periods against the truth, rendered at the
     default 4 samples a chip and at 2 (the interpolating front end). */
  for (unsigned spc = 4; spc >= 2; spc -= 2)
    {
      dp_air_emitter_t e
          = emitter (code, DP_CCSDS_415_FC_HI, 700.0, 400.0, 50.0, 618, 7u);
      e.spc = spc;
      dp_air_t a;
      DP_REQUIRE (dp_air_init (&a, &e, 1, FS, NAN, 0u, n));
      DP_REQUIRE (dp_air_next (&a, x, n));
      const double spp     = FS / e.chip_rate * 1023.0; /* samples a period */
      size_t       periods = 0, real_ok = 0, full = 0, off_low = 0;
      long         sym_sign[DP_CCSDS_415_FRAME_SYM]
          = { 0 }; /* per frame position: +1/-1 seen, 0 none */
      size_t window_mixed = 0, data_pos = 0, data_neg = 0, balanced = 0;
      for (size_t p0 = 2000; p0 + (size_t)spp + 4 < n; p0 += (size_t)spp)
        {
          double _Complex on = 0, off = 0, early = 0, late = 0;
          double energy  = 0.0;
          long   sym0    = -2;
          int    one_sym = 1;
          for (size_t j = p0; j < p0 + (size_t)spp; j++)
            {
              const dp_air_truth_t t   = dp_air_truth (&a, 0, j);
              const double         ch  = t.code_chips;
              const size_t         c0  = (size_t)floor (ch);
              const size_t         c1  = (c0 + 1) % 1023;
              const double _Complex lo = cexp (
                  -2.0 * M_PI * I * (t.car_cycles - floor (t.car_cycles)));
              const double _Complex z = (double _Complex)x[j] * lo;
              on += z * (code[c0] ? -1.0 : 1.0);
              off += z * (code[c1] ? -1.0 : 1.0);
              /* Half a chip either side of the truth: on any band the
                 correlation peak is symmetric about the true phase. */
              const size_t ce = (size_t)floor (fmod (ch + 1022.5, 1023.0));
              const size_t cl = (size_t)floor (fmod (ch + 0.5, 1023.0));
              early += z * (code[ce] ? -1.0 : 1.0);
              late += z * (code[cl] ? -1.0 : 1.0);
              energy += cabs (z);
              if (sym0 == -2)
                sym0 = t.symbol;
              else if (t.symbol != sym0)
                one_sym = 0;
            }
          /* Only periods inside one symbol: a data edge would halve it. */
          if (!one_sym)
            continue;
          periods++;
          full += cabs (on) > 0.85 * energy;
          off_low += cabs (off) < 0.1 * energy;
          real_ok += fabs (cimag (on)) < 0.1 * fabs (creal (on));
          balanced += cabs (on) > cabs (early) && cabs (on) > cabs (late)
                      && fabs (cabs (early) - cabs (late)) < 0.1 * cabs (on);
          const long pos  = sym0 % DP_CCSDS_415_FRAME_SYM;
          const long sign = creal (on) > 0.0 ? 1 : -1;
          if (pos < DP_CCSDS_415_CODE_ONLY_SYM)
            {
              if (sym_sign[pos] && sym_sign[pos] != sign)
                window_mixed++;
              sym_sign[pos] = sign;
              window_mixed += sym_sign[0] && sign != sym_sign[0];
            }
          else
            {
              data_pos += sign > 0;
              data_neg += sign < 0;
            }
        }
      printf ("  despread on the truth at %u samples a chip: %zu periods, "
              "full %zu, real %zu, balanced %zu, one chip off near zero "
              "%zu; code-only window mixed %zu, data +%zu/-%zu\n",
              spc, periods, full, real_ok, balanced, off_low, window_mixed,
              data_pos, data_neg);
      DP_REQUIRE (periods > 50);
      DP_CHECK (real_ok == periods);
      DP_CHECK (balanced == periods);
      DP_CHECK (full == periods);
      DP_CHECK (off_low == periods);
      DP_CHECK (window_mixed == 0);
      DP_CHECK (data_pos > 5 && data_neg > 5);
      dp_air_free (&a);
    }
  /* 6. What the front end does to the despread signal, clean (no noise):
     every whole symbol despread on the truth's chips and carrier, its mean
     (the correlation the band keeps) and its spread about the mean (self-
     noise, from aliasing or anything else the front end adds), at the
     default four samples a chip and at two. Measured, 2026-11-17: the
     self-noise ceiling is near 60 dB at both settings and carriers, so
     folded energy does not limit the receiver; at 2.8 GHz the band keeps
     less of the correlation at four samples a chip than at two (0.913
     against 0.945, 0.30 dB), what the paired pull-in run lost there. At
     2.2 GHz four keeps slightly more (0.953 against 0.945). */
  for (int fci = 0; fci < 2; fci++)
    {
      double mean_at[2] = { 0.0, 0.0 };
      for (unsigned spc = 4; spc >= 2; spc -= 2)
        {
          const double     fc = fci ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
          dp_air_emitter_t e  = emitter (code, fc, 0.0, 0.0, 50.0, 300, 7u);
          e.spc               = spc;
          dp_air_t a;
          DP_REQUIRE (dp_air_init (&a, &e, 1, FS, NAN, 0u, n));
          DP_REQUIRE (dp_air_next (&a, x, n));
          double s1 = 0.0, s2 = 0.0, pw = 0.0;
          size_t ns = 0, cnt = 0;
          long   cur = -1;
          double acc = 0.0;
          for (size_t j = 4000; j < n; j++)
            {
              const dp_air_truth_t t   = dp_air_truth (&a, 0, j);
              const double _Complex lo = cexp (
                  -2.0 * M_PI * I * (t.car_cycles - floor (t.car_cycles)));
              const double v
                  = creal ((double _Complex)x[j] * lo)
                    * (code[(size_t)floor (t.code_chips)] ? -1.0 : 1.0);
              pw += (double)crealf (x[j]) * crealf (x[j])
                    + (double)cimagf (x[j]) * cimagf (x[j]);
              if (t.symbol != cur)
                {
                  if (cur >= 0 && cnt > 100)
                    {
                      const double m = fabs (acc) / (double)cnt;
                      s1 += m;
                      s2 += m * m;
                      ns++;
                    }
                  cur = t.symbol;
                  acc = 0.0;
                  cnt = 0;
                }
              acc += v;
              cnt++;
            }
          const double mean    = s1 / (double)ns;
          const double var     = s2 / (double)ns - mean * mean;
          const double ceil_db = 10.0 * log10 (mean * mean / var);
          printf ("  despread at %.1f GHz, %u samples a chip: %zu symbols, "
                  "mean %.4f, power %.4f, self-noise ceiling %.1f dB\n",
                  fc / 1e9, spc, ns, mean, pw / (double)(n - 4000), ceil_db);
          DP_REQUIRE (ns > 200);
          DP_CHECK (ceil_db > 45.0); /* no measurable self-noise */
          mean_at[spc == 4 ? 0 : 1] = mean;
          dp_air_free (&a);
        }
      if (fci)
        DP_CHECK (20.0 * log10 (mean_at[0] / mean_at[1]) < -0.2);
    }

  /* 5. An emitter given its payload: every whole-symbol half period
     despread on the truth carries the bit dp_air_symbol_bit() names for
     that symbol, window symbols and data alike, under one fixed sign
     convention -- the payload runs only through data symbols. */
  {
    const size_t nb   = 4000;
    uint8_t     *bits = malloc (nb);
    uint32_t     st   = 77u;
    DP_REQUIRE (bits != NULL);
    for (size_t i = 0; i < nb; i++)
      bits[i] = (uint8_t)(dp_xs32 (&st) & 1u);
    dp_air_emitter_t e
        = emitter (code, DP_CCSDS_415_FC_LO, -300.0, 0.0, 50.0, 940, 7u);
    e.bits   = bits;
    e.n_bits = nb;
    dp_air_t a;
    DP_REQUIRE (dp_air_init (&a, &e, 1, FS, NAN, 0u, n));
    DP_REQUIRE (dp_air_next (&a, x, n));
    /* Half a code period at a time: a whole one (318 us) is nearly a
       symbol (333 us) and seldom fits inside one. */
    const double spp   = 0.5 * FS / e.chip_rate * 1023.0;
    size_t       agree = 0, disagree = 0, window = 0;
    for (size_t p0 = 2000; p0 + (size_t)spp + 4 < n; p0 += (size_t)spp)
      {
        double _Complex on = 0;
        long sym0          = -2;
        int  one           = 1;
        for (size_t j = p0; j < p0 + (size_t)spp; j++)
          {
            const dp_air_truth_t t   = dp_air_truth (&a, 0, j);
            const double _Complex lo = cexp (
                -2.0 * M_PI * I * (t.car_cycles - floor (t.car_cycles)));
            on += (double _Complex)x[j] * lo
                  * (code[(size_t)floor (t.code_chips)] ? -1.0 : 1.0);
            if (sym0 == -2)
              sym0 = t.symbol;
            else if (t.symbol != sym0)
              one = 0;
          }
        if (!one)
          continue;
        const int b = dp_air_symbol_bit (&a, 0, sym0);
        DP_REQUIRE (b >= 0);
        window += sym0 % DP_CCSDS_415_FRAME_SYM < DP_CCSDS_415_CODE_ONLY_SYM;
        /* bit 0 -> +1 under the despread above */
        if ((creal (on) > 0.0) == (b == 0))
          agree++;
        else
          disagree++;
      }
    printf ("  payload on the truth: %zu periods agree with the named bit, "
            "%zu disagree (%zu in the window)\n",
            agree, disagree, window);
    DP_CHECK (agree > 50 && disagree == 0 && window > 5);
    DP_CHECK (!dp_air_data_ended (&a)); /* the payload outlasted the run */
    dp_air_free (&a);
    free (bits);
  }
  /* 5. The set time: an emitter that has set contributes nothing from its
     set sample on, so the stream is the one without it, byte for byte; before
     the set the two scenes differ. Sabotage: the gate removed -> the samples
     after the set still carry it, red. */
  {
    const double     t_set = 0.02; /* s: 220,000 receive samples in */
    dp_air_emitter_t ea
        = emitter (code, DP_CCSDS_415_FC_LO, 200.0, 0.0, 50.0, 0.0, 11u);
    dp_air_emitter_t eb
        = emitter (code, DP_CCSDS_415_FC_LO, -300.0, 0.0, 40.0, 0.0, 12u);
    ea.off_s                 = t_set;
    eb.bits                  = own_bits;
    eb.n_bits                = sizeof own_bits;
    dp_air_emitter_t both[2] = { ea, eb };
    dp_air_t         a, b;
    DP_REQUIRE (dp_air_init (&a, both, 2, FS, NAN, 0u, n));
    DP_REQUIRE (dp_air_init (&b, &eb, 1, FS, NAN, 0u, n));
    float _Complex *y = malloc (n * sizeof *y);
    DP_REQUIRE (y != NULL);
    DP_REQUIRE (dp_air_next (&a, x, n));
    DP_REQUIRE (dp_air_next (&b, y, n));
    const size_t js            = (size_t)llround (t_set * FS);
    size_t       differ_before = 0, differ_after = 0;
    for (size_t j = 0; j < n; j++)
      {
        if (j < js)
          differ_before += x[j] != y[j];
        else
          differ_after += x[j] != y[j];
      }
    printf ("  set at %.3f s: %zu samples differ before it, %zu after\n",
            t_set, differ_before, differ_after);
    DP_CHECK (differ_before > js / 2 && differ_after == 0);
    DP_CHECK (dp_air_truth (&a, 0, js + 5).on == 0);
    DP_CHECK (dp_air_truth (&a, 0, js - 5).on == 1);
    dp_air_free (&a);
    dp_air_free (&b);
    free (y);
  }

  /* 6. The level track: a -10 dB step at 0.2 s; the power in the window after
     it is 10 dB under the window before, to 0.2 dB, and the truth reports
     the level. Sabotage: the track's gain ignored -> the step is absent,
     red. */
  {
    const double     kt[4] = { 0.0, 0.2, 0.2001, 1.0 };
    const double     kf[4] = { 0.0, 0.0, 0.0, 0.0 };
    const double     kl[4] = { 0.0, 0.0, -10.0, -10.0 };
    dp_air_track_t   tr    = { kt, kf, kl, 4 };
    dp_air_emitter_t el
        = emitter (code, DP_CCSDS_415_FC_LO, 0.0, 0.0, 50.0, 0.0, 13u);
    el.track = &tr;
    dp_air_t a;
    DP_REQUIRE (dp_air_init (&a, &el, 1, FS, NAN, 0u, n));
    const size_t blk      = 1u << 16;
    double       p_before = 0.0, p_after = 0.0;
    size_t       n_before = 0, n_after = 0;
    for (size_t b0 = 0; (double)(b0 + blk) / FS < 0.9; b0 += blk)
      {
        DP_REQUIRE (dp_air_next (&a, x, blk));
        for (size_t j = 0; j < blk; j++)
          {
            const double ts = (double)(b0 + j) / FS;
            const double pw = (double)crealf (x[j]) * crealf (x[j])
                              + (double)cimagf (x[j]) * cimagf (x[j]);
            if (ts > 0.02 && ts < 0.18)
              p_before += pw, n_before++;
            else if (ts > 0.22 && ts < 0.88)
              p_after += pw, n_after++;
          }
      }
    const double step_db = 10.0
                           * log10 ((p_after / (double)n_after)
                                    / (p_before / (double)n_before));
    printf ("  level track: a %.3f dB step, measured %.3f dB\n", -10.0,
            step_db);
    DP_CHECK (fabs (step_db + 10.0) < 0.2);
    DP_CHECK (dp_air_truth (&a, 0, (size_t)(0.5 * FS)).level_db == -10.0);
    DP_CHECK (dp_air_truth (&a, 0, (size_t)(0.1 * FS)).level_db == 0.0);
    dp_air_free (&a);
  }

  /* 7. The carrier track: the truth's carrier phase and code phase, against
     the stream itself. A code-only emitter (no data symbol) on a track that
     ramps through zero is despread at the truth's own code chip and carrier
     phase, block by block; the residual carrier phase of each block is the
     truth's error there. Bound: printed below. Sabotage: the truth's phase
     sign flipped -> the residual is twice the truth's, red. */
  {
    const double     kt[4] = { 0.0, 0.5, 1.0, 1.5 };
    const double     kf[4] = { 300.0, -300.0, 400.0, 100.0 };
    const double     kl[4] = { 0.0, 0.0, 0.0, 0.0 };
    dp_air_track_t   tr    = { kt, kf, kl, 4 };
    dp_air_emitter_t ec
        = emitter (code, DP_CCSDS_415_FC_LO, 0.0, 0.0, 50.0, 0.0, 14u);
    ec.track         = &tr;
    ec.frame_sym     = 1000u; /* a window of code-only symbols */
    ec.code_only_sym = 1000u;
    dp_air_t a;
    DP_REQUIRE (dp_air_init (&a, &ec, 1, FS, NAN, 0u, n));
    const size_t blk    = (size_t)llround (1023.0 * FS / ec.chip_rate);
    double       worst  = 0.0;
    size_t       blocks = 0, bad = 0;
    for (size_t b0 = 0; b0 + blk <= (size_t)(1.4 * FS); b0 += blk)
      {
        DP_REQUIRE (dp_air_next (&a, x, blk));
        double _Complex on = 0;
        for (size_t j = 0; j < blk; j++)
          {
            const dp_air_truth_t t = dp_air_truth (&a, 0, b0 + j);
            if (!t.on || isnan (t.code_chips))
              continue;
            const double _Complex lo = cexp (
                -2.0 * M_PI * I * (t.car_cycles - floor (t.car_cycles)));
            on += (double _Complex)x[j] * lo
                  * (code[(size_t)floor (t.code_chips)] ? -1.0 : 1.0);
          }
        const double res = carg (on) / (2.0 * M_PI);
        /* The bound. The channel reads its carrier off its resampler's
           position, which steps in 2^-32 of an input interval, so the
           carrier it applies is within DP_CCSDS_415_FC_LO * 2^-32 Hz of the
           track's (test_doppler_channel_core.c, 8b). A frequency error of
           that size accumulates a phase of that many cycles per second, so
           at time t the residual is at most fc 2^-32 t cycles. */
        const double t_end = (double)(b0 + blk) / FS;
        const double bound
            = DP_CCSDS_415_FC_LO * 2.3283064365386963e-10 * t_end;
        if (fabs (res) > worst)
          worst = fabs (res);
        if (fabs (res) > bound)
          bad++;
        blocks++;
      }
    /* car_hz is the carrier the scorer classes on, in Hz. It must be the
       track's own offset, and the derivative of the carrier phase the truth
       reports: a flipped car_hz fails one or the other. The central
       difference of car_cycles is exact to h^2 inside a segment. */
    {
      double worst_hz = 0.0, worst_track = 0.0;
      for (size_t j = 1000; j < 1000 + 6000; j += 97)
        {
          const double         tj  = (double)j / FS;
          const dp_air_truth_t up  = dp_air_truth (&a, 0, j + 1);
          const dp_air_truth_t dn  = dp_air_truth (&a, 0, j - 1);
          const dp_air_truth_t mid = dp_air_truth (&a, 0, j);
          const double dphase = (up.car_cycles - dn.car_cycles) * FS / 2.0;
          worst_hz            = fmax (worst_hz, fabs (dphase - mid.car_hz));
          worst_track = fmax (worst_track,
                              fabs (mid.car_hz - dp_air_track_f (&tr, tj)));
        }
      printf ("  car_hz: %.2e Hz from the phase derivative, %.2e Hz from the "
              "track\n",
              worst_hz, worst_track);
      /* off the track by what the channel's step cuts and no more (#1856) */
      DP_CHECK (worst_hz < 1e-3 && worst_track < DP_CCSDS_415_FC_LO * 0x1p-32);
    }
    printf (
        "  carrier track: %zu blocks, worst residual %.4f cycles, %zu over "
        "the 2^-32 bound\n",
        blocks, worst, bad);
    DP_CHECK (blocks > 10);
    DP_CHECK (bad == 0);
    dp_air_free (&a);
  }

  /* 8. The truth's symbol. */
  check_symbol_clock (code);
  check_truth_symbol (code);
  check_first_chip (code);
  check_frame_track_and_ends (code);
  check_window_decision (code);
  check_stored_rate (code);
  check_position_drift ();
  DP_REQUIRE (check_track_lag () == 0);

  free (x);
  DP_TEST_END ("test_dp_air");
}
