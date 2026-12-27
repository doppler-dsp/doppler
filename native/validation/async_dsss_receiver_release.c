/**
 * @file async_dsss_receiver_release.c
 * @brief When does the tracking receiver say its emitter is gone -- and how
 *        often does it say so falsely?
 *
 * The continuous async-DSSS design (docs/design/async-dsss-receiver.md §10,
 * §11.2) releases a tracking receiver on a lock-flag rule: without
 * `reacquire`, both flags down for a hold time, one flag down being
 * a degrade; with it, symbol lock alone. This validator runs the first.
 * The rule rests on two claims about the receiver as built, neither of
 * which anything measured: that code lock is the flag that follows PRESENCE
 * (an emitter that leaves takes its code with it, promptly), and that it
 * rides through what only disturbs the carrier -- a phase step, a deep fade
 * -- which symbol lock does not. And the hold time is sized from a
 * false-release budget, which needs the per-block miss probability of each
 * flag while the emitter is simply on.
 *
 * Method. The operating point: a 1023-chip Gold code at 5 Mcps, two samples
 * per chip, asynchronous BPSK data at 2700 sym/s from the shipped synth
 * (`wfm_synth` continuous DSSS with its own PRBS data -- the generator
 * wfmgen renders the waveform with), rendered clean and block by block;
 * noise from the shipped awgn generator, sized by dp_awgn_amplitude_for_snr()
 * from the C/N0. Nothing here builds a chip, a bit or a sigma by hand. The
 * events are edits to the rendered SIGNAL block before the noise is added:
 * a switch-off drops it, a fade scales it, a phase step rotates it -- the
 * composer cannot express a fade of a continuing emitter (it rebuilds the
 * source at a segment boundary, which would restart the code), so the
 * scalar is applied here and named for what it is. The receiver is fed one
 * epoch (2046 samples) at a time and both flags are read after every block.
 * Once the receiver is tracking and symbol lock has held for SETTLE_BLOCKS
 * consecutive blocks, an event is applied at a block boundary. (Settling was
 * first keyed on both flags; the first sweep showed code lock dips for a block
 * or two about three times a second on a healthy signal, so no trial at 40
 * dB-Hz ever held it for 200 blocks -- the criterion was measuring the flag's
 * chatter, not lock.) The two crossing events are the exception: their
 * neighbour is scheduled against T_OFF_S, so their event fires at T_OFF_S
 * exactly, and a receiver that has not settled by then is not settled. They
 * used to wait for symbol lock past T_OFF_S, and symbol lock is what the
 * approaching neighbour disturbs. cross-on's event then landed 0.23-1.64 s
 * late, after the crossing on 29 of 30 seeds, and a change that moved
 * symbol lock moved the watch with it (#2513).
 *
 *   off      the emitter stops (signal amplitude 0, noise continues)
 *   fade10   the signal is 10 dB down for FADE_S seconds, then back; the
 *            receiver is told its carrier, as in every fade it is claimed
 *            to come back from
 *   fade20   20 dB down for FADE_S seconds, then back; told as well
 *   fade10-u, fade20-u   the same two, the receiver not told its carrier.
 *            Its loop's own rate is then all it can hold, and early in a
 *            lock that rate still swings: some of these stay lost, and the
 *            table says how many (doppler#4090)
 *   phase    the carrier phase steps by pi/2 and stays there
 *   cross    the emitter stops at T_OFF_S, and a second emitter -- same
 *            code, CROSS_PPM of the carrier through the shipped
 *            doppler_channel, CROSS_PPM * 5 = 4 chips per second
 *            relative -- has been on the air all along with its burn-in
 *            chosen so its code phase crosses the departed receiver's
 *            CROSS_AFTER_S later. Measured: the flags' returns over the
 *            watch and the receiver's chip rate over the watch's last
 *            two seconds -- a receiver that captured the neighbour runs
 *            at its chips per second (#1271: a departed receiver in the
 *            pool followed a neighbour at 44.8 for fourteen seconds, its
 *            code flag flickering sixteen times); one that coasts stands
 *            still, its code flag blipping a few times as the neighbour
 *            passes through the held phase and then no more
 *   cross-on the same neighbour at CROSS_ON_PPM (475 Hz, under a chip per
 *            second) crosses the receiver's phase CROSS_ON_AFTER_S after
 *            the event while its emitter STAYS on -- the ten-minute soak's
 *            one slow crossing of two live emitters, which degraded both
 *            receivers. The neighbour is 1.9 chips away when the watch
 *            opens, so the watch holds its approach, the crossing and the
 *            separation. Watched for OFF_WATCH_S: whether the flags drop,
 *            the longest both-off run, whether they are back by the end,
 *            and the chip rate at the end (its own emitter's, zero here,
 *            or the neighbour's)
 *   on       nothing happens; the flags are watched for ON_S seconds
 *
 * Measured per trial: samples from the event to the first block with each
 * flag off (or "held" if it never dropped within the watch), whether each
 * flag is back on at the end (recovered), and -- for `off`, watched for
 * OFF_WATCH_S, several release intervals -- how many times each flag came
 * back on noise after its drop: a return restarts the receiver's release
 * clock (§10), and the aided code flag returned about once a second until
 * #1264 (a look whose window overlapped the last look's read the same
 * noise again). For `on`: the fraction of blocks
 * with each flag off, and the count of separate drop episodes -- the
 * per-look miss probability the hold time is sized from.
 *
 * At the CCSDS 415.1-B-1 point (`--leaves`, doppler#982): what the receiver
 * does when its signal goes, for both carriers and both links, at 4 and 10 dB,
 * with the view's own hold time and its search again. The signals are
 * dp_s415_test.h's, so code and carrier always move together, at the link's
 * steepest rate where a run is short.
 *
 *   other       the signal stops and another one, drawn afresh in code phase,
 *               Doppler, symbol phase and data, starts a gap later
 *   same        the signal itself is gone for a gap and returns
 *   code        no data for a while, after data or from the arrival on: the
 *               receiver stays on it
 *   steady      nothing happens, for ten minutes at 4 dB
 *   held-phase  the false lock, printed and not claimed: another signal takes
 *               over at once, on the held code phase, half the symbol rate off
 *
 * A row says whether the receiver ends `locked` on the signal that is there,
 * the time to that from the signal's arrival, how often it left tracking, and
 * the symbols that came out with every flag and the sign up against the bits
 * sent. A run of LV_RUN symbols with half of them wrong is an inverted one.
 * And the carrier flag: how long after the hand-over it first came up, and the
 * longest it was down after that, which is what the 415 carrier hold times
 * (doppler#4180). A signal that stays keeps it up.
 *
 * Usage:
 *   validate_async_dsss_receiver_release            full table
 *   validate_async_dsss_receiver_release --leaves KIND DRAWS [i/n [twin]]
 *                                                   the rows above; KIND is
 *                                                   one of them or `all`. With
 *                                                   `twin` a second receiver
 *                                                   takes the same input in
 *                                                   calls of a second and
 *                                                   gives the same symbols
 *   validate_async_dsss_receiver_release --check    two switch-off trials:
 *                                                   code lock must drop
 *                                                   within CHECK_MAX_S
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/clib_common.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"
#include "doppler/gold/gold_core.h"
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SF 1023u
#define SPC 2u
#define TE (SF * SPC) /* one epoch, the feed block: 2046 samples */
#define CHIP_RATE 5.0e6
#define FS (CHIP_RATE * (double)SPC)
#define SYM_RATE 2700.0

#define SETTLE_BLOCKS 200 /* tracking with symbol lock up this long first */
#define MAX_LOCK_S 6.0    /* give up on a trial that never settles      */
#define POST_S 1.5        /* watch this long after a fade or a step     */
#define OFF_WATCH_S                                                           \
  8.0              /* after a switch-off: the flags' returns on               \
                      noise over several release intervals        */
#define FADE_S 1.0 /* the fade's duration                        */
#define CARRIER_HZ                                                            \
  2.5e9 /* the crossing emitter's ppm -> Hz and chips,                        \
           and what a receiver told its carrier is told */
#define CROSS_PPM                                                             \
  0.8                     /* 2 kHz off, 4 chips/s: captured without the       \
                             coast on every seed, 231 flickers on one    */
#define T_OFF_S 2.0       /* cross, cross-on: the event, settled by then */
#define CROSS_AFTER_S 0.6 /* cross: the neighbour's phase meets ours    */
#define CROSS_ON_PPM                                                          \
  0.19 /* cross-on: 475 Hz, 0.95 chips/s -- the soak's                        \
          slow crossing of two live emitters           */
#define CROSS_ON_AFTER_S                                                      \
  2.0 /* cross-on: the phases meet; 1.9 chips apart                           \
         at the event, 3.8 when the rate window opens */
#define START_SYM                                                             \
  100.0 /* the emitter's start is drawn over these many                       \
           symbols: every code phase, and every place of                      \
           a symbol against the code                    */
#define NB_BITS                                                               \
  40000u                /* the neighbour's payload: more symbols than a       \
                           crossing trial and its burn-in hold           */
#define ON_S 3.0        /* the on-time watched for false drops        */
#define CHECK_MAX_S 0.5 /* --check: code lock must drop within this   */
#define CHECK_FADES 4u  /* --check: 20 dB fades, from the table's seeds */

enum
{
  EV_OFF,
  EV_FADE10,
  EV_FADE20,
  EV_PHASE,
  EV_CROSS,
  EV_CROSS_ON,
  EV_FADE10_U,
  EV_FADE20_U,
  EV_ON,
  N_EV
};
static const char *ev_name[N_EV]
    = { "off",      "fade10",   "fade20",   "phase", "cross",
        "cross-on", "fade10-u", "fade20-u", "on" };

/* How far down a fade takes the signal, dB; 0 for any other event. */
static double
fade_db (int ev)
{
  return ev == EV_FADE10 || ev == EV_FADE10_U   ? 10.0
         : ev == EV_FADE20 || ev == EV_FADE20_U ? 20.0
                                                : 0.0;
}

/* A crossing event's neighbour, chosen once for the trial, the --check
   geometry and every caption: its carrier offset in ppm (CHIP_RATE * ppm
   * 1e-6 chips per second relative), and how long after the event the two
   code phases meet. */
static double
crossing_ppm (int ev)
{
  return ev == EV_CROSS_ON ? CROSS_ON_PPM : CROSS_PPM;
}

static double
crossing_after_s (int ev)
{
  return ev == EV_CROSS_ON ? CROSS_ON_AFTER_S : CROSS_AFTER_S;
}

typedef struct
{
  int    settled;      /* tracking + symbol lock on before MAX_LOCK_S  */
  double t_code_s;     /* event -> code lock off, s; <0 = held         */
  double t_sym_s;      /* event -> symbol lock off, s; <0 = held       */
  double t_both_s;     /* event -> both flags off at once; <0 = never  */
  double both_max_s;   /* longest run of both-off during the watch, s  */
  int    code_back;    /* code lock on at the end of the watch         */
  int    sym_back;     /* symbol lock on at the end of the watch       */
  double p_code_off;   /* `on` only: fraction of blocks code lock off  */
  double p_sym_off;    /* `on` only: fraction of blocks symbol lock off */
  double p_both_off;   /* `on` only: fraction of blocks both flags off  */
  size_t code_drops;   /* `on` only: separate code-lock drop episodes  */
  size_t sym_drops;    /* `on` only: separate symbol-lock drop episodes */
  size_t code_returns; /* `off`: code lock back on after its drop, times */
  double rate_after;   /* `cross`: chip rate over the watch's last 2 s  */
  size_t sym_returns;  /* `off`: symbol lock back on after its drop     */
  double watch_s;      /* the watch, s                                  */
} trial_t;

/* The emitter: the shipped continuous-DSSS synth, clean (no AWGN child),
   PRBS data from its own PN register, seeded per trial (dp_dsss_test.h). */
static dp_wfm_synth_state_t *
make_emitter (const uint8_t *code, uint32_t seed)
{
  return dp_dsss_cont_emitter (code, SF, SPC, FS, 0.0, CHIP_RATE / SYM_RATE,
                               seed, DP_WFM_DSSS_DATA_PRBS, NULL, 0);
}

/* carrier_hz 0: the receiver is not told its carrier. */
static dp_async_dsss_receiver_state_t *
make_rx (const uint8_t *code, double cn0_dbhz, double carrier_hz)
{
  return dp_async_dsss_receiver_create (
      code, SF, CHIP_RATE, SYM_RATE, CHIP_RATE * (double)SPC, 2, cn0_dbhz,
      1e-2, 0.9, 500.0, 4, 8, 0, 100.0, 4, 14.0, 32, 8, false, 100000,
      carrier_hz, 0.0, false, 0.0, 0.0, true);
}

static int
run_trial (const uint8_t *code, int ev, double cn0_dbhz, uint32_t seed,
           trial_t *out)
{
  memset (out, 0, sizeof *out);
  out->t_code_s = out->t_sym_s = out->t_both_s = -1.0;

  const double watch_s = ev == EV_ON ? ON_S
                         : ev == EV_OFF || ev == EV_CROSS || ev == EV_CROSS_ON
                             ? OFF_WATCH_S
                             : POST_S;
  const size_t watch_blocks = (size_t)(watch_s * FS / (double)TE);
  out->watch_s              = watch_s;
  const size_t lock_blocks  = (size_t)(MAX_LOCK_S * FS / (double)TE);
  const size_t fade_blocks  = (size_t)(FADE_S * FS / (double)TE);
  const size_t max_blocks   = lock_blocks + watch_blocks + 2;

  dp_wfm_synth_state_t *syn = make_emitter (code, seed);
  /* C/N0 to SNR over fs is the one conversion; the amplitude is the
     library's answer to "per rail or total", not a sigma derived here. */
  dp_awgn_state_t *g = dp_awgn_create (
      seed * 7919u + 1u,
      dp_awgn_amplitude_for_snr ((float)(cn0_dbhz - 10.0 * log10 (FS)), 1.0f));
  const int                       told = ev == EV_FADE10 || ev == EV_FADE20;
  dp_async_dsss_receiver_state_t *rx
      = make_rx (code, cn0_dbhz, told ? CARRIER_HZ : 0.0);
  float complex *sig  = malloc (TE * sizeof *sig);
  float complex *blk  = malloc (TE * sizeof *blk);
  size_t         cap  = dp_async_dsss_receiver_steps_max_out (rx, TE);
  float complex *syms = malloc (cap * sizeof *syms);
  if (!syn || !g || !rx || !sig || !blk || !syms)
    return 1;

  /* Where the emitter is in its code and its symbol at the receiver's first
     sample is the trial's draw. Every trial used to start both at 0, a
     phase the search's grid hits exactly, and never measured the
     hand-over's error (doppler#4055). */
  uint32_t     draw = 2654435761u * seed + 1u;
  const size_t lag  = (size_t)(dp_uni (&draw) * START_SYM * FS / SYM_RATE);
  for (size_t left = lag; left > 0;)
    {
      const size_t n = left < TE ? left : TE;
      dp_wfm_synth_steps (syn, sig, n);
      left -= n;
    }

  /* The crossing neighbour (EV_CROSS, EV_CROSS_ON): its own synth through
     the channel at its ppm, burnt in so that its code phase meets the first
     emitter's at k_c = (T_OFF_S + after) * FS. The first emitter
     is the synth `lag` samples in (chip (k + lag)/SPC at sample k); the
     channel's output k carries its input at k(1+d) - delay (its documented
     mapping), so the burn is delay + lag - k_c * d, modulo a code period.
     Its payload is its own: two synths' PRBS are one sequence at two
     shifts, and the pair would send the same data some time apart. The
     channel's output length varies by the resampler, so it is carried in
     a small FIFO and taken one block at a time. */
  dp_wfm_synth_state_t       *synb  = NULL;
  uint8_t                    *bitsb = NULL;
  dp_doppler_channel_state_t *chb   = NULL;
  float complex              *bfifo = NULL, *bin = NULL, *btmp = NULL;
  size_t                      bfill = 0, bcap = 0;
  const double                xppm     = crossing_ppm (ev);
  const int                   crossing = ev == EV_CROSS || ev == EV_CROSS_ON;
  if (crossing)
    {
      bitsb = dp_xmalloc (NB_BITS);
      for (size_t i = 0; i < NB_BITS; i++)
        bitsb[i] = dp_bit (&draw) > 0;
      synb = dp_dsss_cont_emitter (code, SF, SPC, FS, 0.0,
                                   CHIP_RATE / SYM_RATE, seed + 1000u,
                                   DP_WFM_DSSS_DATA_BITS, bitsb, NB_BITS);
      chb  = dp_doppler_channel_create (FS, CARRIER_HZ, xppm, 0.0);
      if (!synb || !chb)
        return 1;
      bcap               = dp_doppler_channel_execute_max_out (chb);
      bin                = dp_xmalloc (TE * sizeof *bin);
      btmp               = dp_xmalloc (bcap * sizeof *btmp);
      bfifo              = dp_xmalloc ((bcap + 2 * TE) * sizeof *bfifo);
      const double k_c   = (T_OFF_S + crossing_after_s (ev)) * FS;
      const double delay = dp_doppler_channel_get_delay_samples (chb);
      double burn = fmod (delay + (double)lag - k_c * xppm * 1e-6, (double)TE);
      if (burn < 0.0)
        burn += (double)TE;
      size_t to_burn = (size_t)(burn + 0.5);
      while (to_burn > 0)
        {
          dp_wfm_synth_steps (synb, bin, TE);
          size_t n = dp_doppler_channel_execute (chb, bin, TE, btmp, bcap);
          size_t d = n < to_burn ? n : to_burn;
          memcpy (bfifo + bfill, btmp + d, (n - d) * sizeof *btmp);
          bfill += n - d;
          to_burn -= d;
        }
    }
  const size_t off_blocks = (size_t)(T_OFF_S * FS / (double)TE);
  double       chip_a     = 0.0;
  size_t       n_rate     = 0;

  size_t        held = 0, event_block = 0, b = 0;
  int           in_event = 0, was_settled = 0;
  int           prev_code = 1, prev_sym = 1;
  size_t        off_code = 0, off_sym = 0, off_both = 0, watched = 0;
  size_t        both_run = 0, both_run_max = 0;
  float complex rot = 1.0f;

  for (; b < max_blocks; b++)
    {
      /* Signal for this block, then the event's edit, then noise. */
      double amp = 1.0;
      if (in_event)
        {
          size_t since = b - event_block;
          if (ev == EV_OFF || ev == EV_CROSS)
            amp = 0.0;
          else if (fade_db (ev) > 0.0)
            amp = since < fade_blocks ? pow (10.0, -fade_db (ev) / 20.0) : 1.0;
          else if (ev == EV_PHASE)
            rot = (float complex) (0.0 + I * 1.0); /* a pi/2 step */
        }
      /* The emitter keeps rendering through every event -- its code and
         data never restart -- and the event is applied to what it rendered.
         The noise is a separate stream, so a fade scales the signal alone. */
      dp_wfm_synth_steps (syn, sig, TE);
      dp_awgn_generate (g, TE, blk, TE);
      const float complex gain = (float)amp * rot;
      for (size_t i = 0; i < TE; i++)
        blk[i] += gain * sig[i];
      if (ev == EV_CROSS || ev == EV_CROSS_ON)
        {
          /* The neighbour, on the air throughout, at the same level. */
          while (bfill < TE)
            {
              dp_wfm_synth_steps (synb, bin, TE);
              size_t n = dp_doppler_channel_execute (chb, bin, TE, btmp, bcap);
              memcpy (bfifo + bfill, btmp, n * sizeof *btmp);
              bfill += n;
            }
          for (size_t i = 0; i < TE; i++)
            blk[i] += bfifo[i];
          memmove (bfifo, bfifo + TE, (bfill - TE) * sizeof *bfifo);
          bfill -= TE;
        }

      (void)dp_async_dsss_receiver_steps (rx, blk, TE, syms, cap);
      int code_on = dp_async_dsss_receiver_get_code_locked (rx) == 1;
      int sym_on  = dp_async_dsss_receiver_get_symbol_locked (rx) == 1;
      int trk     = dp_async_dsss_receiver_get_tracking (rx) == 1;

      if (!in_event)
        {
          held = (trk && sym_on) ? held + 1 : 0;
          if (held >= SETTLE_BLOCKS)
            was_settled = 1;
          /* A crossing fires at T_OFF_S and nowhere else: its neighbour is
             scheduled against T_OFF_S (header). Any other event fires once
             settled. */
          const int fire = crossing ? was_settled && b + 1 >= off_blocks
                                    : held >= SETTLE_BLOCKS;
          if (fire)
            {
              in_event     = 1;
              event_block  = b + 1;
              out->settled = 1;
            }
          else if (b + 1 >= (crossing ? off_blocks : lock_blocks))
            break; /* never settled */
          continue;
        }

      const double t = (double)(b + 1 - event_block) * (double)TE / FS;
      watched++;
      if (!code_on)
        {
          off_code++;
          if (out->t_code_s < 0.0)
            out->t_code_s = t;
          if (prev_code)
            out->code_drops++;
        }
      else if (!prev_code && out->t_code_s >= 0.0)
        out->code_returns++; /* back on, after it had dropped */
      if (!sym_on)
        {
          off_sym++;
          if (out->t_sym_s < 0.0)
            out->t_sym_s = t;
          if (prev_sym)
            out->sym_drops++;
        }
      else if (!prev_sym && out->t_sym_s >= 0.0)
        out->sym_returns++;
      if (!code_on && !sym_on)
        {
          off_both++;
          if (out->t_both_s < 0.0)
            out->t_both_s = t;
          both_run++;
          if (both_run > both_run_max)
            both_run_max = both_run;
        }
      else
        both_run = 0;
      prev_code = code_on;
      prev_sym  = sym_on;
      if ((ev == EV_CROSS || ev == EV_CROSS_ON)
          && watched + (size_t)(2.0 * FS / (double)TE) >= watch_blocks)
        {
          /* The watch's last two seconds: the receiver's chip rate. */
          const double c = dp_async_dsss_receiver_get_chip_phase (rx);
          if (n_rate == 0)
            chip_a = c;
          else
            {
              double dc = fmod (c - chip_a + 1.5 * SF, (double)SF) - 0.5 * SF;
              out->rate_after = dc / ((double)n_rate * (double)TE / FS);
            }
          n_rate++;
        }
      if (watched >= watch_blocks)
        {
          out->code_back = code_on;
          out->sym_back  = sym_on;
          break;
        }
    }
  out->p_code_off = watched ? (double)off_code / (double)watched : 0.0;
  out->p_sym_off  = watched ? (double)off_sym / (double)watched : 0.0;
  out->p_both_off = watched ? (double)off_both / (double)watched : 0.0;
  out->both_max_s = (double)both_run_max * (double)TE / FS;

  /* A payload is sent once: the neighbour had data to the end. */
  if (synb)
    DP_CHECK (!dp_wfm_synth_data_ended (synb));
  free (bitsb);
  free (bfifo);
  free (btmp);
  free (bin);
  if (chb)
    dp_doppler_channel_destroy (chb);
  if (synb)
    dp_wfm_synth_destroy (synb);
  free (syms);
  free (blk);
  free (sig);
  dp_async_dsss_receiver_destroy (rx);
  dp_awgn_destroy (g);
  dp_wfm_synth_destroy (syn);
  return 0;
}

static void
fmt_t (double t, char *s, size_t n)
{
  if (t < 0.0)
    snprintf (s, n, "held");
  else
    snprintf (s, n, "%.1f ms", t * 1e3);
}

/* Whether a crossing lies wholly inside its watch (#2513): the neighbour
   more than a chip from the receiver's phase when the watch opens, before
   the phases meet, and again when the rate window -- the watch's last two
   seconds -- opens, so the watch holds the whole overlap and the rate reads
   one emitter, not the pair. */
static int
crossing_in_watch (int ev)
{
  const double chips_per_s = crossing_ppm (ev) * 1e-6 * CHIP_RATE;
  const double after       = crossing_after_s (ev);
  return after * chips_per_s > 1.0
         && (OFF_WATCH_S - 2.0 - after) * chips_per_s > 1.0;
}

/* ── A signal that leaves, at the 415.1-B-1 point ───────────────────────────
 */

#define LV_PUSH 4096u
#define LV_LOCK_S 10.0  /* the first signal's lock, or the draw is no draw */
#define LV_WATCH_S 5.0  /* the watch from the arrival, or the data's return */
#define LV_LIMIT_S 15.0 /* the known limit's: some take past ten */
#define LV_HOLD_S 0.2   /* `locked` this long is locked                      */
#define LV_ON_HZ 100.0  /* on the signal: its carrier and its chip */
#define LV_ON_CHIP 1.0
#define LV_RUN 32 /* symbols in a run                                  */
#define LV_RECS (1u << 14)

enum
{
  LV_OTHER,
  LV_SAME,
  LV_CODE,       /* after data */
  LV_CODE_FIRST, /* from the arrival */
  LV_STEADY,
  LV_HELD_PHASE
};

static const struct
{
  const char *name;
  int         kind;
  double      t_s;  /* the gap, or how long the stretch lasts */
  int         es10; /* 10 dB too */
} lv_row[] = {
  { "other", LV_OTHER, 0.0, 1 },
  { "other", LV_OTHER, 0.3, 1 },
  { "other", LV_OTHER, 1.0, 1 },
  { "same", LV_SAME, 0.05, 1 },
  { "same", LV_SAME, 0.1, 1 },
  { "same", LV_SAME, 0.2, 1 },
  { "same", LV_SAME, 0.3, 1 },
  { "same", LV_SAME, 0.5, 1 },
  { "same", LV_SAME, 1.0, 1 },
  { "code", LV_CODE, 1.0, 1 },
  { "code", LV_CODE, 10.0, 1 },
  { "code", LV_CODE, 60.0, 1 },
  { "code", LV_CODE_FIRST, 1.0, 1 },
  { "code", LV_CODE_FIRST, 10.0, 1 },
  { "code", LV_CODE_FIRST, 60.0, 1 },
  { "steady", LV_STEADY, 600.0, 0 },
  { "held-phase", LV_HELD_PHASE, 0.0, 1 },
};

/* The runs of wrong symbols, of those scored one after another. */
typedef struct
{
  unsigned char bad[LV_RUN];
  size_t        n, wrong, scored, runs;
} lv_sense_t;

static void
lv_sense (lv_sense_t *s, int wrong)
{
  s->bad[s->n++ % LV_RUN] = (unsigned char)wrong;
  s->scored++;
  s->wrong += (size_t)wrong;
  size_t in = 0;
  for (size_t i = 0; i < LV_RUN; i++)
    in += s->bad[i];
  s->runs += s->n >= LV_RUN && in >= LV_RUN / 2;
}

/* An emitter's data: frames as the point has them, written out so that a
   stretch without data can be laid in: code only is bit 0. */
static uint8_t *
lv_bits (uint64_t *rng, size_t n, size_t from, size_t to)
{
  uint8_t *bits = dp_xmalloc (n);
  for (size_t i = 0; i < n; i++)
    {
      const int bit = dp_uni64 (rng) < 0.5;
      bits[i]
          = (uint8_t)(i % DP_CCSDS_415_FRAME_SYM >= DP_CCSDS_415_CODE_ONLY_SYM
                      && !(i >= from && i < to) && bit);
    }
  return bits;
}

static dp_air_emitter_t
lv_emitter (const uint8_t *code, double fc, double f, double rate, double cn0,
            double lag_s, uint32_t seed, const uint8_t *bits, size_t n_bits)
{
  dp_air_emitter_t e = dp_s415_emitter (code, fc, f, rate, cn0, lag_s, seed);
  e.code_only_sym = e.frame_sym = 0;
  e.frame_off                   = dp_s415_start_sym (seed);
  e.bits                        = bits;
  e.n_bits                      = n_bits;
  return e;
}

static int
lv_on (const dp_async_dsss_receiver_status_t *q, const dp_air_t *air)
{
  const dp_air_truth_t t = dp_air_truth (air, 0, air->n_out);
  double               c = q->chip_phase - t.code_chips;
  c -= DP_CCSDS_415_SF * round (c / DP_CCSDS_415_SF);
  return fabs (q->doppler_hz - t.car_hz) <= LV_ON_HZ && fabs (c) <= LV_ON_CHIP;
}

/* The same input in calls of a second: the symbols are the first receiver's,
   byte for byte. */
typedef struct
{
  dp_async_dsss_receiver_state_t *rx;
  float _Complex                 *x, *want, *y;
  size_t                          n, len, n_want, cap;
  int                             same;
} lv_twin_t;

static int
lv_twin_feed (lv_twin_t *w, const float _Complex *x, size_t n,
              const float _Complex *y, size_t n_y)
{
  if (n)
    memcpy (w->x + w->n, x, n * sizeof *x);
  w->n += n;
  DP_REQUIRE (w->n_want + n_y <= w->cap);
  if (n_y)
    memcpy (w->want + w->n_want, y, n_y * sizeof *y);
  w->n_want += n_y;
  if (w->n == 0 || (n && w->n < w->len))
    return 0;
  const size_t k
      = dp_async_dsss_receiver_steps (w->rx, w->x, w->n, w->y, w->cap);
  w->same &= k == w->n_want && memcmp (w->y, w->want, k * sizeof *y) == 0;
  w->n = w->n_want = 0;
  return 0;
}

typedef struct
{
  int        settled, ends_on;
  double     back_ms; /* INFINITY: never */
  size_t     left;    /* times it left tracking after the event */
  double     false_ms, false_run_ms; /* `locked`, not on the signal */
  double     car_up_ms;   /* hand-over to the carrier flag's first up */
  double     car_down_ms; /* its longest time down after that */
  lv_sense_t sense[2];               /* under `locked`; and the sign known */
} lv_out_t;

static int
lv_draw (const uint8_t *code, double fc, double es, int raw, size_t row,
         uint32_t draw, int twin, lv_out_t *o)
{
  const double   fs = DP_CCSDS_415_FS, cn0 = dp_ccsds_415_cn0 (es);
  const double   rc   = dp_ccsds_415_chip_rate (fc);
  const int      kind = lv_row[row].kind;
  const double   len = lv_row[row].t_s, dt = LV_PUSH / fs;
  const double   watch = kind == LV_HELD_PHASE ? LV_LIMIT_S : LV_WATCH_S;
  uint64_t       rng   = (0x4c56u + 1000u * row + draw) * 0x9e3779b97f4a7c15u;
  const uint32_t seed  = 1u + (uint32_t)row * 10007u + draw * 31u;
  for (int i = 0; i < 4; i++)
    (void)dp_uni64 (&rng);
  memset (o, 0, sizeof *o);
  o->back_ms   = INFINITY;
  o->car_up_ms = -1.0;

  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, DP_CCSDS_415_SF, fc, DP_CCSDS_415_FADE_HOLD_S, true, fs, !raw,
      NULL);
  dp_tlm_t *tlm = dp_tlm_create (LV_RECS);
  DP_REQUIRE (rx != NULL && tlm != NULL && rx->reacquire);
  DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1)
              == DP_OK);
  const int    id = dp_tlm_probe_id (tlm, "rx.sym.t");
  const double unc
      = raw ? DP_CCSDS_415_RAW_SPAN_PPM * 1e-6 * fc : DP_CCSDS_415_SPAN_HZ;
  /* A run over ten seconds cannot move at the steepest rate and stay in the
     range, so those stand still. */
  const double rmax = len >= 10.0 ? 0.0
                      : raw       ? DP_CCSDS_415_RAW_RATE_PPM_S * 1e-6 * fc
                                  : DP_CCSDS_415_R_ENV_HZ_S;
  double       fa   = (2.0 * dp_uni64 (&rng) - 1.0) * unc;
  double       fb   = (2.0 * dp_uni64 (&rng) - 1.0) * unc;
  double       ra = fa > 0.0 ? -rmax : rmax, rb = fb > 0.0 ? -rmax : rmax;
  if (kind == LV_HELD_PHASE)
    {
      const double side = draw & 1u ? 1.0 : -1.0;
      fa                = -side * 0.25 * DP_CCSDS_415_SYM;
      fb                = fa + side * 0.5 * DP_CCSDS_415_SYM;
      ra = rb = 0.0;
    }
  /* The data of both; the stretch without data begins 3 s after the first
     symbol, past the lock, or with it. */
  const size_t s0   = dp_s415_start_sym (seed);
  const size_t from = kind == LV_CODE ? s0 + 3 * (size_t)DP_CCSDS_415_SYM : 0;
  const size_t to = kind == LV_CODE || kind == LV_CODE_FIRST
                        ? (from ? from : s0) + (size_t)(len * DP_CCSDS_415_SYM)
                        : 0;
  const size_t n_bits
      = (size_t)((len + LV_LOCK_S + watch + 4.0) * DP_CCSDS_415_SYM) + 4096;
  uint8_t         *ba = lv_bits (&rng, n_bits, from, to);
  uint8_t         *bb = lv_bits (&rng, n_bits, 0, 0);
  dp_air_t         a, b, *air = &a;
  dp_air_emitter_t ea = lv_emitter (code, fc, fa, ra, cn0, DP_S415_START_DRAWN,
                                    seed, ba, n_bits);
  DP_REQUIRE (dp_air_init (&a, &ea, 1, fs, NAN, 0u, LV_PUSH));
  dp_awgn_state_t *g = dp_awgn_create (
      seed * 7919u + 1u,
      dp_awgn_amplitude_for_snr ((float)(cn0 - 10.0 * log10 (fs)), 1.0f));
  const size_t    cap  = dp_async_dsss_receiver_steps_max_out (rx, LV_PUSH);
  float _Complex *x    = dp_xmallocn (LV_PUSH, sizeof *x);
  float _Complex *w    = dp_xmallocn (LV_PUSH, sizeof *w);
  float _Complex *y    = dp_xmallocn (cap, sizeof *y);
  dp_tlm_rec_t   *recs = dp_xmallocn (LV_RECS, sizeof *recs);
  DP_REQUIRE (g != NULL);

  lv_twin_t tw = { 0 };
  if (twin)
    {
      tw.same = 1;
      tw.len  = (size_t)(fs / LV_PUSH) * LV_PUSH;
      tw.rx   = dp_async_dsss_receiver_create_ccsds415 (
          code, DP_CCSDS_415_SF, fc, DP_CCSDS_415_FADE_HOLD_S, true, fs, !raw,
          NULL);
      DP_REQUIRE (tw.rx != NULL);
      tw.cap  = dp_async_dsss_receiver_steps_max_out (tw.rx, tw.len);
      tw.x    = dp_xmallocn (tw.len, sizeof *tw.x);
      tw.want = dp_xmallocn (tw.cap, sizeof *tw.want);
      tw.y    = dp_xmallocn (tw.cap, sizeof *tw.y);
    }

  /* When: the event (a signal goes, a stretch or the watch begins), the
     arrival the times count from, and the end; seconds of the input. */
  const double jitter = dp_uni64 (&rng);
  double       ev = INFINITY, arrives = INFINITY, end = LV_LOCK_S;
  double       since = -1.0, false_run = 0.0, car_run = 0.0;
  uint64_t     b_at = 0; /* the input sample the second scene starts at */
  int          was = rx->state, sign_was = 0;
  for (;;)
    {
      const uint64_t at     = rx->samples_in;
      const double   t      = (double)at / fs;
      const int      tracks = rx->state == DP_ASYNC_DSSS_RX_TRACKING;
      if (isinf (ev)
          && (kind == LV_CODE_FIRST ? tracks
                                    : dp_async_dsss_receiver_get_locked (rx)))
        {
          o->settled = 1;
          ev         = t;
          arrives    = t;
          if (kind == LV_CODE || kind == LV_CODE_FIRST)
            /* the data's return */
            arrives = (double)(to - s0) / DP_CCSDS_415_SYM;
          else if (kind == LV_STEADY)
            arrives = t + len - watch;
          else
            {
              ev      = t + 0.5 + 0.5 * jitter;
              arrives = ev + len;
            }
          end = arrives + watch;
        }
      if (t >= end)
        break;
      const int quiet
          = t >= ev && t < arrives && (kind == LV_OTHER || kind == LV_SAME);
      if (air == &a && t >= arrives
          && (kind == LV_OTHER || kind == LV_HELD_PHASE))
        {
          double lag = 1e-4 + dp_uni64 (&rng) * DP_CCSDS_415_SF / rc;
          for (int k = 0; k < 2; k++)
            {
              dp_air_emitter_t eb = lv_emitter (code, fc, fb, rb, cn0, lag,
                                                seed + 5u, bb, n_bits);
              DP_REQUIRE (dp_air_init (&b, &eb, 1, fs, NAN, 0u, LV_PUSH));
              if (k || kind == LV_OTHER)
                break;
              /* Its start moved so that it is on the code phase of the one
                 that left, within a quarter of a chip. */
              const uint64_t off  = (uint64_t)(8e-3 * fs);
              const double   held = dp_air_truth (&a, 0, a.n_out).code_chips
                                    + (double)off / fs * rc * (1.0 + fa / fc);
              const double   d    = dp_air_truth (&b, 0, off).code_chips - held
                                    + 0.5 * dp_uni64 (&rng) - 0.25;
              lag += dp_fmod_pos (d, DP_CCSDS_415_SF) / rc;
              dp_air_free (&b);
            }
          air  = &b;
          b_at = at;
        }
      DP_REQUIRE (dp_air_next (air, x, LV_PUSH));
      dp_awgn_generate (g, LV_PUSH, w, LV_PUSH);
      for (size_t i = 0; i < LV_PUSH; i++)
        x[i] = (quiet ? 0.0f : x[i]) + w[i];
      dp_tlm_set_now (tlm, at);
      const size_t n = dp_async_dsss_receiver_steps (rx, x, LV_PUSH, y, cap);
      if (twin)
        DP_REQUIRE (lv_twin_feed (&tw, x, LV_PUSH, y, n) == 0);
      const dp_async_dsss_receiver_status_t q
          = dp_async_dsss_receiver_status (rx);
      const int sign = dp_async_dsss_receiver_get_polarity_known (rx);
      const int on   = !quiet && lv_on (&q, air);
      if (t >= ev)
        o->left += was == DP_ASYNC_DSSS_RX_TRACKING
                   && q.state != DP_ASYNC_DSSS_RX_TRACKING;
      was = q.state;
      /* The carrier flag, while it tracks: what the carrier hold times. */
      if (q.state == DP_ASYNC_DSSS_RX_TRACKING)
        {
          car_run = q.carrier_locked ? 0.0 : car_run + 1e3 * dt;
          if (o->car_up_ms < 0.0 && q.carrier_locked)
            o->car_up_ms = 1e3 * (double)q.state_samples / fs;
          else if (o->car_up_ms >= 0.0)
            o->car_down_ms = fmax (o->car_down_ms, car_run);
        }
      if (t >= arrives)
        {
          false_run = q.locked && !on ? false_run + dt : 0.0;
          o->false_ms += q.locked && !on ? 1e3 * dt : 0.0;
          o->false_run_ms = fmax (o->false_run_ms, 1e3 * false_run);
          since = q.locked && on ? (since < 0.0 ? t + dt : since) : -1.0;
          if (since >= 0.0 && isinf (o->back_ms)
              && t + dt >= since + LV_HOLD_S)
            o->back_ms = 1e3 * (since - arrives);
        }
      o->ends_on         = q.locked && on;
      size_t       k_sym = 0;
      const size_t nr    = dp_tlm_read (tlm, LV_RECS, recs, LV_RECS);
      for (size_t j = 0; j < nr; j++)
        {
          if ((int)recs[j].probe != id)
            continue;
          const size_t k = k_sym++;
          const double T
              = (double)recs[j].n + (double)recs[j].value - (double)b_at;
          if (!(q.locked && on) || k >= n || !(T >= 0.0))
            continue;
          const long sym = dp_air_truth (air, 0, (uint64_t)T).symbol;
          if (sym < 0)
            continue;
          const int wrong = (crealf (y[k]) < 0.0f)
                            != (dp_air_symbol_bit (air, 0, sym) > 0);
          lv_sense (&o->sense[0], wrong);
          if (sign && sign_was)
            lv_sense (&o->sense[1], wrong);
        }
      sign_was = sign;
    }
  DP_CHECK_MSG (!dp_air_data_ended (air), "the payload covered the run");
  if (twin)
    {
      /* the last part of a second */
      DP_REQUIRE (lv_twin_feed (&tw, NULL, 0, NULL, 0) == 0);
      const dp_async_dsss_receiver_status_t p
          = dp_async_dsss_receiver_status (rx),
          q = dp_async_dsss_receiver_status (tw.rx);
      DP_CHECK_MSG (tw.same && p.state == q.state
                        && p.state_samples == q.state_samples
                        && p.both_down_samples == q.both_down_samples,
                    "calls of a second give the same symbols and end");
      free (tw.x);
      free (tw.want);
      free (tw.y);
      dp_async_dsss_receiver_destroy (tw.rx);
    }
  free (recs);
  free (y);
  free (w);
  free (x);
  dp_awgn_destroy (g);
  dp_air_free (&a);
  if (air == &b)
    dp_air_free (&b);
  free (ba);
  free (bb);
  dp_tlm_destroy (tlm);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

static int
lv_rows (const uint8_t *code, const char *what, unsigned draws, unsigned shard,
         unsigned shards, int twin)
{
  static const double fcs[] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double ess[] = { 4.0, 10.0 };
  unsigned            at    = 0;
  printf ("case,t_s,fc_ghz,esn0_db,link,draw,settled,ends_on,back_ms,left,"
          "false_ms,false_run_ms,locked_sym,locked_wrong,locked_runs,"
          "known_sym,known_wrong,known_runs,car_up_ms,car_down_ms\n");
  for (size_t r = 0; r < sizeof lv_row / sizeof lv_row[0]; r++)
    for (int c = 0; c < 8; c++)
      for (unsigned d = 0; d < draws; d++)
        {
          const double es = ess[c >> 1 & 1];
          if ((strcmp (what, "all") && strcmp (what, lv_row[r].name))
              || (es > 4.0 && !lv_row[r].es10) || at++ % shards != shard)
            continue;
          lv_out_t o;
          DP_REQUIRE (lv_draw (code, fcs[c & 1], es, c >> 2, r, d, twin, &o)
                      == 0);
          printf ("%s%s,%g,%.1f,%.0f,%s,%u,%d,%d,%.1f,%zu,%.1f,%.1f,%zu,%zu,"
                  "%zu,%zu,%zu,%zu,%.1f,%.1f\n",
                  lv_row[r].name,
                  lv_row[r].kind == LV_CODE_FIRST ? "-first" : "",
                  lv_row[r].t_s, fcs[c & 1] / 1e9, es, c >> 2 ? "raw" : "pre",
                  d, o.settled, o.ends_on, o.back_ms, o.left, o.false_ms,
                  o.false_run_ms, o.sense[0].scored, o.sense[0].wrong,
                  o.sense[0].runs, o.sense[1].scored, o.sense[1].wrong,
                  o.sense[1].runs, o.car_up_ms, o.car_down_ms);
          (void)fflush (stdout);
          if (lv_row[r].kind == LV_HELD_PHASE)
            continue;
          DP_CHECK_MSG (o.settled && o.ends_on,
                        "it ends locked on the signal that is there");
          DP_CHECK_MSG (lv_row[r].kind < LV_CODE || o.left == 0,
                        "a signal that stays is not let go");
          DP_CHECK_MSG (lv_row[r].kind < LV_CODE
                            || (o.car_up_ms >= 0.0
                                && o.car_down_ms
                                       < 1e3 * DP_CCSDS_415_FADE_HOLD_S),
                        "a signal that stays keeps its carrier flag up");
          DP_CHECK_MSG (o.sense[1].runs == 0,
                        "no run is inverted with every flag and the sign up");
        }
  return 0;
}

int
main (int argc, char **argv)
{
  int     check = (argc > 1 && strcmp (argv[1], "--check") == 0);
  uint8_t code[SF];
  dp_dsss_gold_1023 (code);

  if (argc > 3 && strcmp (argv[1], "--leaves") == 0)
    {
      unsigned i = 0, n = 1;
      if (argc > 4)
        DP_REQUIRE (sscanf (argv[4], "%u/%u", &i, &n) == 2 && i < n);
      DP_REQUIRE (lv_rows (code, argv[2], (unsigned)atoi (argv[3]), i, n,
                           argc > 5 && strcmp (argv[5], "twin") == 0)
                  == 0);
      DP_TEST_END ("validate_async_dsss_receiver_release");
    }

  if (check)
    {
      size_t returns = 0;
      for (uint32_t sd = 1; sd <= 2; sd++)
        {
          trial_t t;
          DP_REQUIRE (run_trial (code, EV_OFF, 45.0, sd, &t) == 0);
          DP_CHECK (t.settled);
          /* After a switch-off both flags must be down within CHECK_MAX_S
             and stay down: `held` (< 0) is as much a failure as late. */
          DP_CHECK (t.t_code_s >= 0.0 && t.t_code_s <= CHECK_MAX_S);
          DP_CHECK (t.t_sym_s >= 0.0 && t.t_sym_s <= CHECK_MAX_S);
          DP_CHECK (!t.code_back && !t.sym_back);
          printf ("  trial %u: code lock off at %.1f ms, symbol lock off at "
                  "%.1f ms; over %.0f s of noise code lock returned %zu "
                  "time(s), symbol lock %zu\n",
                  sd, t.t_code_s * 1e3, t.t_sym_s * 1e3, t.watch_s,
                  t.code_returns, t.sym_returns);
          returns += t.code_returns + t.sym_returns;
        }
      /* The flags' returns on noise over the two watches -- eight release
         intervals. The aided code flag used to return about once a second
         (#1264: a look whose window overlapped the last look's read the
         same noise again), 6 and 11 times per trial here, and restarted
         the receiver's release clock. Fixed, the full table measures
         0.004 per second (one in 240 s), so two watches expect 0.06 and a
         bound of two is three decades under the defect and a fluke-proof
         ceiling on the rate -- one seed here does draw two. */
      DP_CHECK_MSG (returns <= 2, "the flags all but never return on noise "
                                  "within the watches");
      /* A fade that starts soon after the lock comes back, from every start
         (doppler#4055): four of the table's 20 dB trials, the receiver told
         its carrier. Held at a rate the code loop had not settled on, some
         of them did not. */
      for (uint32_t sd = 100; sd < 100 + CHECK_FADES; sd++)
        {
          trial_t t;
          DP_REQUIRE (run_trial (code, EV_FADE20, 45.0, sd, &t) == 0);
          DP_CHECK (t.settled);
          printf ("  fade20 trial %u: code lock %s, symbol lock %s %.1f s "
                  "after it began\n",
                  sd, t.code_back ? "back" : "down",
                  t.sym_back ? "back" : "down", t.watch_s);
          DP_CHECK_MSG (t.code_back && t.sym_back,
                        "a 20 dB fade soon after the lock comes back");
        }
      /* The neighbour crossing a departed receiver's phase (#1271): the
         loops coast, so the receiver neither follows it (its chip rate
         over the watch's last two seconds stays at the departed
         emitter's, zero here) nor flickers its code flag on it. Without
         the coast the receiver captures the neighbour and runs at its
         4 chips per second. */
      DP_CHECK_MSG (crossing_in_watch (EV_CROSS)
                        && crossing_in_watch (EV_CROSS_ON),
                    "each crossing lies inside its watch, the neighbour more "
                    "than a chip away at both ends");
      {
        trial_t t;
        DP_REQUIRE (run_trial (code, EV_CROSS, 45.0, 3u, &t) == 0);
        DP_CHECK (t.settled);
        printf ("  cross: code lock off at %.1f ms; over %.0f s with the "
                "neighbour crossing at +%.1f s: code lock returned %zu "
                "time(s), symbol lock %zu; chip rate over the last 2 s "
                "%+.2f chips/s (the neighbour's is %+.2f)\n",
                t.t_code_s * 1e3, t.watch_s, crossing_after_s (EV_CROSS),
                t.code_returns, t.sym_returns, t.rate_after,
                crossing_ppm (EV_CROSS) * 1e-6 * CHIP_RATE);
        /* The chip rate tells a receiver that follows from one that does
           not (docs/design/async-dsss-receiver-measurements.md §12.34):
           under 0.60 chips per second on all of 2,757 settled trials, and
           3.93 or more on all of 846 with the coast taken out, so a limit
           of 1 is passed by neither: under 0.11 % and 0.36 % at 95 %
           confidence. The code flag's returns do not: a receiver that stays
           has up to 26 as the neighbour passes, over 20 on 9 trials, and
           one that follows had none or one on 2. */
        DP_CHECK_MSG (fabs (t.rate_after) < 1.0,
                      "a departed receiver does not follow a neighbour "
                      "crossing its code phase");
        /* The crossing's witness, read from the run: crossing_in_watch()
           above is arithmetic on the constants, and a neighbour that never
           reached the held phase would leave the rate at 0 too. This seed's
           flag comes back 19 times; on 8 of the 2,757 it never does. */
        DP_CHECK_MSG (t.code_returns >= 1,
                      "the neighbour reached the held phase: the code flag "
                      "came back at least once as it passed");
      }
      /* The live crossing (docs/design/async-dsss-receiver-measurements.md
         §12.19): the emitter stays on and a neighbour 475 Hz off crosses its
         phase at 0.95 chips per second. The loops run on one flag down, so the
         receiver rides it out; held on the symbol flag alone (the rejected
         rule) both flags stayed down for the rest of the watch. */
      {
        trial_t t;
        DP_REQUIRE (run_trial (code, EV_CROSS_ON, 45.0, 3u, &t) == 0);
        DP_CHECK (t.settled);
        printf ("  cross-on: code lock off at %.1f ms, symbol lock off at "
                "%.1f ms, both off at %.1f ms (longest run %.0f ms); back "
                "at the end: code %d, symbol %d; chip rate over the last "
                "2 s %+.2f chips/s\n",
                t.t_code_s * 1e3, t.t_sym_s * 1e3, t.t_both_s * 1e3,
                t.both_max_s * 1e3, t.code_back, t.sym_back, t.rate_after);
        /* Which of the two it ends on is not the hold's to decide: two
           equal signals within half a chip and 475 Hz are one peak to the
           loops, and a trial can end on the neighbour with both flags up
           throughout (#1275). What the hold owns is that the flags do not
           drop together and stay down. */
        /* The crossing's witness, read from the run: at --check's seed a
           flag dips as the neighbour passes (the symbol flag, at 1.26 s,
           measured 2026-11-28). With no neighbour on the phase, the flags
           would stay up and the check below would pass on nothing. The
           sweep's seeds may ride it out with both flags up (#1275), so it
           holds for --check only. */
        if (check)
          DP_CHECK_MSG (t.t_code_s >= 0.0 || t.t_sym_s >= 0.0,
                        "the live neighbour reached the held phase: a flag "
                        "dipped as it passed");
        DP_CHECK_MSG (t.code_back && t.sym_back && t.both_max_s < 1.0,
                      "a receiver whose emitter is crossed by a live "
                      "neighbour keeps its flags through the crossing");
      }
      DP_TEST_END ("validate_async_dsss_receiver_release");
    }

  const double cn0s[]  = { 45.0, 40.0 };
  const int    n_trial = 30;
  const int    n_on    = 10;
  printf ("release: Gold-1023 at 5 Mcps, spc 2, 2700 sym/s async BPSK; "
          "block = one epoch (%.3f ms)\n\n",
          (double)TE / FS * 1e3);
  for (size_t ci = 0; ci < 2; ci++)
    {
      printf ("=== C/N0 %.0f dB-Hz (Es/N0 %.1f dB) ===\n", cn0s[ci],
              cn0s[ci] - 10.0 * log10 (SYM_RATE));
      printf ("  event    trials settled   code off: median  max   held   "
              "sym off: median  max   held   both off: median   longest "
              "both-off run max   code back   sym back\n");
      for (int ev = 0; ev < EV_ON; ev++)
        {
          double tc[64], ts[64], tb[64];
          int    nc = 0, ns = 0, nb = 0, settled = 0, held_c = 0, held_s = 0;
          int    back_c = 0, back_s = 0;
          double both_run_max = 0.0;
          size_t ret_c = 0, ret_s = 0;
          double watched = 0.0, rate_sum = 0.0;
          /* A crossing's trials that end at the neighbour's rate, within
             half of it: counted, not inferred from the mean. */
          const double nb_rate      = crossing_ppm (ev) * 1e-6 * CHIP_RATE;
          int          on_neighbour = 0;
          for (int k = 0; k < n_trial; k++)
            {
              trial_t t;
              if (run_trial (code, ev, cn0s[ci], 100u + (uint32_t)k, &t))
                return 1;
              if (!t.settled)
                continue;
              settled++;
              ret_c += t.code_returns;
              rate_sum += t.rate_after;
              if (fabs (t.rate_after - nb_rate) < 0.5 * nb_rate)
                on_neighbour++;
              ret_s += t.sym_returns;
              watched += t.watch_s;
              if (t.t_code_s < 0.0)
                held_c++;
              else
                tc[nc++] = t.t_code_s;
              if (t.t_sym_s < 0.0)
                held_s++;
              else
                ts[ns++] = t.t_sym_s;
              back_c += t.code_back;
              back_s += t.sym_back;
              if (t.t_both_s >= 0.0)
                tb[nb++] = t.t_both_s;
              if (t.both_max_s > both_run_max)
                both_run_max = t.both_max_s;
            }
          for (int i = 1; i < nb; i++)
            for (int j = i; j > 0 && tb[j - 1] > tb[j]; j--)
              {
                double x  = tb[j];
                tb[j]     = tb[j - 1];
                tb[j - 1] = x;
              }
          /* medians by insertion sort; n <= 64 */
          for (int i = 1; i < nc; i++)
            for (int j = i; j > 0 && tc[j - 1] > tc[j]; j--)
              {
                double x  = tc[j];
                tc[j]     = tc[j - 1];
                tc[j - 1] = x;
              }
          for (int i = 1; i < ns; i++)
            for (int j = i; j > 0 && ts[j - 1] > ts[j]; j--)
              {
                double x  = ts[j];
                ts[j]     = ts[j - 1];
                ts[j - 1] = x;
              }
          char mc[16], xc[16], ms[16], xs[16], mb[16], xb[16];
          fmt_t (nb ? tb[nb / 2] : -1.0, mb, sizeof mb);
          fmt_t (both_run_max, xb, sizeof xb);
          fmt_t (nc ? tc[nc / 2] : -1.0, mc, sizeof mc);
          fmt_t (nc ? tc[nc - 1] : -1.0, xc, sizeof xc);
          fmt_t (ns ? ts[ns / 2] : -1.0, ms, sizeof ms);
          fmt_t (ns ? ts[ns - 1] : -1.0, xs, sizeof xs);
          printf ("  %-8s %2d/%2d          %9s %9s  %2d/%2d   %9s %9s  "
                  "%2d/%2d   %16s   %22s   %2d/%2d       %2d/%2d\n",
                  ev_name[ev], settled, n_trial, mc, xc, held_c, settled, ms,
                  xs, held_s, settled, mb, xb, back_c, settled, back_s,
                  settled);
          /* §10's rule is sized on an emitter that comes back from a fade:
             at 10.7 dB the code lock does, from every start (#4055), when the
             receiver knows its carrier; without it, not every time (#4090),
             so those rows are printed and not claimed. */
          if (ci == 0 && (ev == EV_FADE10 || ev == EV_FADE20))
            DP_CHECK (settled > 0 && back_c == settled);
          if (ev == EV_CROSS || ev == EV_CROSS_ON)
            printf ("           the neighbour crossing at +%.1f s, %.2f "
                    "chips/s relative: code lock returned %zu time(s) over "
                    "%.0f s of watch, symbol lock %zu; chip rate over the "
                    "last 2 s, mean of the trials %+.2f chips/s, %d of %d "
                    "at the neighbour's\n",
                    crossing_after_s (ev), nb_rate, ret_c, watched, ret_s,
                    rate_sum / (settled ? settled : 1), on_neighbour, settled);
          if (ev == EV_OFF && watched > 0.0)
            printf (
                "           over %.0f s of noise after the switch-off: code "
                "lock returned %zu time(s) (%.3f per s), symbol lock %zu "
                "(%.3f per s)\n",
                watched, ret_c, (double)ret_c / watched, ret_s,
                (double)ret_s / watched);
        }
      /* The on-time: false drops. */
      double pc = 0.0, ps = 0.0, pb = 0.0, brun = 0.0;
      size_t dc = 0, ds = 0;
      int    settled = 0;
      for (int k = 0; k < n_on; k++)
        {
          trial_t t;
          if (run_trial (code, EV_ON, cn0s[ci], 500u + (uint32_t)k, &t))
            return 1;
          if (!t.settled)
            continue;
          settled++;
          pc += t.p_code_off;
          ps += t.p_sym_off;
          pb += t.p_both_off;
          if (t.both_max_s > brun)
            brun = t.both_max_s;
          dc += t.code_drops;
          ds += t.sym_drops;
        }
      if (settled)
        printf ("  on       %2d/%2d watched %.1f s each: code lock off "
                "%.2e of blocks, %zu drop episode(s); symbol lock off %.2e "
                "of blocks, %zu episode(s); both off %.2e of blocks, longest "
                "both-off run %.1f ms\n\n",
                settled, n_on, ON_S, pc / settled, dc, ps / settled, ds,
                pb / settled, brun * 1e3);
    }
  DP_TEST_END ("validate_async_dsss_receiver_release");
}
