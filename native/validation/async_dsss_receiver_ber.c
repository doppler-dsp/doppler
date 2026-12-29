/**
 * @file async_dsss_receiver_ber.c
 * @brief The receiver's bit error rate against the BPSK bound, at the
 *        certification's operating point.
 *
 * Nothing else ties the shipped AsyncDsssReceiver to `Q(sqrt(2 Es/N0))`:
 * the certification (`async_dsss_receiver_lock.c`) measures EVM, and
 * `ber_despreader.c` pins only the synchronous, aligned despread. This
 * measures the whole receiver -- its own search, refine, hand-over, the
 * pre-despread carrier loop, the code loop, the rate converter and the
 * demodulator -- and states how far its error rate sits from the bound as
 * an IMPLEMENTATION LOSS in dB: the Es/N0 the bound would need for the
 * measured rate, subtracted from the Es/N0 applied.
 *
 * The receiver, the geometry and the stimulus are the 415.1-B-1 point's
 * (native/tests/dp_s415_test.h): Gold-1023 at both carriers, 2.2 and
 * 2.8 GHz, asynchronous BPSK at 3,000 sym/s in 1,000-symbol frames with a
 * 275-symbol code-only window, at 11 MSa/s or --fs, through the 415.1 scene
 * (native/tests/dp_air_test.h) with the harness's own i.i.d. bits, and
 * the receiver a user of the link gets (dp_s415_rx_shipped()). Each burst
 * draws its carrier offset over +/-1,500 Hz, and moves at the point's Doppler
 * rate,
 * +/-DP_CCSDS_415_R_ENV_HZ_S, the sign alternating from burst to burst. A
 * point's bursts have seeds of their own, so no two points share a draw.
 *
 * The measurement is `native/tests/dp_ber_test.h`'s, never re-derived:
 *
 *   - LOCKED. The window opens at the latest of the receiver's five lock
 *     flags' sustained symbols (dp_ber_lock_all(), dp_s415_lock_flags()):
 *     the link observed locked, not an analytic settle budget
 *     (docs/design/async-dsss-receiver.md, "The error-rate window"). A
 *     burst runs until that opens and DP_S415_SCORE_S more, or stops at
 *     DP_CCSDS_415_LOCK_S without it: "not locked in 20 s", counted, never
 *     scored. So the loss is the loss OVER THE BURSTS THAT LOCKED, and the
 *     rest are counted on their own (as unsettled), and none may be one
 *     handed over inside the carrier loop's reliable pull-in, where the
 *     hand-over cannot be the reason. The analytic budget is kept as a
 *     check where it predicts, a hand-over inside the loop's worst-start
 *     edge: a window that opens before it is printed, EARLY LOCK.
 *   - ALIGNED. The lag and the BPSK phase are DETECTED once, against a
 *     marker of the burst's own truth, under a false-alarm gate, at the
 *     window's start; a failure there is its own verdict, UNALIGNED AT
 *     LOCK, never a silent nothing scored. The marker's symbols are not
 *     scored. A refusal moves on to the next position, up to
 * DP_BER_ALIGN_TRIES of them under one false-alarm budget. A second detection
 * at the scored stretch's end must find the same lag and phase: a timing slip
 * or a cycle slip in between would make every later symbol a coin toss, so a
 * burst that slipped is reported as one, never folded in quietly.
 *   - ENOUGH. Bursts run until the error target is reached (inverse
 *     binomial sampling), so the precision is fixed by the error count:
 *     the interval is exact, at DP_BER_CONF.
 *   - DATA SYMBOLS. A frame opens with 275 symbols of 1,000 that carry the
 *     code alone. With no transition, neither the timing nor the symbol's
 *     shape costs them anything, so they read close to the bound and a count
 *     that takes them in reads a smaller loss than a user's data has. Each
 *     burst is therefore scored whole and by kind (split_score()), and the
 *     errors counted to, the loss and its limit are the data symbols'.
 *   - WITHIN THE LIMIT. The upper end of the loss's DP_BER_CONF interval is
 *     at or below LOSS_LIMIT_DB at every point, the header's claim. The
 *     sweep holds all eight to it and --check the two 4 dB points; its
 *     7 dB point has too few errors to show it, and holds that the interval
 *     is not wholly above. --check then shows the limit can be missed: with
 *     1 dB taken from the signal and the score not told, the whole interval
 *     must lie above it, and the loss must read 1 dB more than it did with
 *     the signal whole. That holds the loss's scale and not its zero, since
 *     an offset common to both readings cancels. The zero is held elsewhere:
 *     test_dp_ber.c scores a stimulus that is the bound and requires its
 *     interval to contain theory, and test_dp_air.c holds the noise level.
 *   - SANE. dp_ber_report() cross-checks the rate against EVM, the blind
 *     M2M4 Es/N0 and theory over the same windows.
 *
 * The truth array is offset to the block where the receiver began to emit:
 * the first symbol out carries a bit from about then, so the lag left to
 * detect is the chain's own delay, inside the DP_BER_LAG_SPAN search. The
 * receiver lets go of a signal gone for DP_CCSDS_415_FADE_HOLD_S and searches
 * again, as shipped; a burst it let go of does not align at its end.
 *
 * Usage:
 *   validate_async_dsss_receiver_ber            the sweep, every Es/N0
 *   validate_async_dsss_receiver_ber --check    the regression point, and
 *                                               4 dB at both carriers
 *   ... --emit                                  CSV blocks on stdout for
 *                                               the record: `# ber`, one row
 *                                               a carrier and Es/N0 over
 *                                               every symbol; `# split`, a
 *                                               row a kind of symbol; and
 *                                               `# burst`, one row a burst
 *   ... --errors N                              the sweep to N errors on
 *                                               data symbols a point
 *                                               (default LOSS_ERRORS): the
 *                                               loss's interval narrows as
 *                                               1/sqrt(N)
 *   ... --point GHZ DB                          the sweep's one point alone,
 * so a long run splits by point; no pool rows. Neither with --check,
 *                                               --burst or --spec-only
 *   ... --burst GHZ DB SEED [--rate HZ_S]      one burst, its row and its
 *                                               alignment, at a Doppler rate
 *                                               (default 0; a `# burst` row
 *                                               names its own)
 *   ... --fs MSPS                               the capture's sample rate
 *                                               (default 11), for the sweep,
 *                                               --point and --burst; no pool
 *                                               rows, whose pool is the
 *                                               default's. Not with --check
 *   ... --raw                                   the link without
 *                                               pre-compensation: its own
 *                                               receiver and span, and an
 *                                               overhead pass's Doppler rate,
 *                                               each offset on its way to
 *                                               zero. For the sweep, --point
 *                                               and --burst; not with --check
 *   ... --rate HZ_S                             every burst's Doppler rate,
 *                                               the sign alternating, in place
 *                                               of the link's own; as --raw
 *   ... --spec-only                             the 415.1 pool rows alone
 *   ... --spc N                                 the 415.1 scene at N samples
 *                                               a chip (default 4; 2 is the
 *                                               interpolating front end)
 */
#include "async_dsss_receiver_common.h"
#include "carrier_edge.h"
#include "doppler/RateConverter/RateConverter_core.h"
#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/doppler_channel/doppler_channel_core.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "dp_air_test.h"
#include "dp_ber_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A burst runs until its five lock flags have all sustained, then
   DP_S415_SCORE_S more, and stops at DP_CCSDS_415_LOCK_S with none if they
   have not: at most this long, from the signal's first sample. */
#define BURST_S (DP_CCSDS_415_LOCK_S + DP_S415_SCORE_S)
#define MAX_BURSTS 400u /* a point's cap, so a clean receiver terminates  */
/* Symbols up in a row that open a flag's sustained run: dp_ber_lock_symbol()'s
   rule, as dp_ber_settle() took it. */
#define PI_SUSTAIN_SYMS 200u
#define MIN_OUT 1000u /* fewer symbols out than this cannot settle      */
#define PUSH 4096u    /* the feed block, samples                          */
#define OUT_CAP 256u  /* symbols a push may emit: about 1.1 at 415.1    */

/* The capture rate, --fs: the point's default unless given. */
static double g_fs = DP_CCSDS_415_FS;

/* --burst FC ESN0 SEED: one burst, its grid row and where it turned
   (doppler#3629). g_burst turns the per-burst reading on; g_tlm_path, set
   by --tlm-trace, files every record the receiver delivers, as
   payload_ber_trial's --tlm-trace does, with the per-500-symbol error count
   as the probe ber.err500. */
static int g_burst = 0;
/* A point's symbols by kind, beside its whole count (DATA SYMBOLS, above).
   g_split is main()'s for the point it runs, and NULL for the bursts that
   belong to no point. */
typedef struct
{
  dp_ber_t data;    /* the frame's data symbols          */
  dp_ber_t opening; /* its code-only opening's symbols   */
} split_t;
static split_t    *g_split    = NULL;
static const char *g_tlm_path = NULL;
#define ERR_STRIP 500u /* symbols a ber.err500 record counts over          */

/* What the error rate is held to, and what is only printed (#3134, the
   three kinds of row):

   - ASSERTED, from a source: the BPSK bound, Q(sqrt(2 Es/N0)). No
     receiver beats it, so a measured rate whose interval lies wholly below
     it is a harness that mis-scores, and fails. With it, dp_ber_report()'s
     own validity (settled, aligned, enough errors, cross-checks agree) and
     the carrier loop's reliable pull-in below.
   - ASSERTED, the owner's figure (doppler#3157): the data symbols' loss
     from the bound, LOSS_LIMIT_DB. The row prints it beside the one part of
     it derived so far, the Dll replica's correlation loss rho^2/kappa
     (replica_loss_db()).
   - PRINTED until a run classifies them: bursts that never settle and
     bursts that slip. The 3.069 Mcps ratchet on unsettled bursts retired
     with that point; a new one is set from a committed 415.1 sweep, never
     from the run it would gate. */

/* The pre-despread loop is "reliable to twice" its bound,
   DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ at the receiver's own bandwidth (the one
   create() derives from the floor's C/N0, which every receiver here is
   built at),
   measured on the seed it is handed,
   which the refine's hand-over is. Inside that the hand-over cannot be why
   a burst did not settle, so an unsettled burst there is some other
   failure, and fails. Past it a burst may settle or not (#2409). */
#define PULLIN_RELIABLE_HZ(fc)                                                \
  (2.0                                                                        \
   * DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (                                     \
       dp_async_dsss_receiver_carrier_bn (                                    \
           dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB,                      \
                             DP_CCSDS_415_SYM_TEST),                          \
           dp_ccsds_415_chip_rate (fc), DP_CCSDS_415_SF),                     \
       dp_ccsds_415_chip_rate (fc), DP_CCSDS_415_SF))

/* The sweep: both carriers of 415.1-B-1, from its Es/N0 floor (4 dB) to
   7 dB, where a point at LOSS_ERRORS costs about a minute and a half. */
static const double ber_fc[]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
static const double ber_esn0[] = { 4.0, 5.0, 6.0, 7.0 };
#define N_FC (sizeof ber_fc / sizeof ber_fc[0])
#define N_ESN0 (sizeof ber_esn0 / sizeof ber_esn0[0])
#define N_PTS (N_FC * N_ESN0)

/* The receiver's allowed loss from the BPSK bound, dB, on the upper end of
   the DP_BER_CONF interval: the owner's figure (doppler#3157), stated as a
   claim in async_dsss_receiver_core.h. */
#define LOSS_LIMIT_DB 1.0
/* Errors on data symbols a point for the limit to be decidable. At 4 dB the
   data's loss is 0.81 dB at 2.2 GHz and 0.84 at 2.8 (doppler#4141). A
   receiver with that loss has an upper end past the limit, by the draw
   alone, 4 times in 10 at 1,000 errors and 1 in 100 at 3,000 (2.8 GHz; 1 in
   1,000 at 2.2). */
#define LOSS_ERRORS 3000uL
/* What the failing case takes from the signal, dB, and where its seeds
   start, past every point's. */
#define LOSS_CONTROL_DB 1.0
#define CONTROL_SEED (SEEDS_PER_POINT * (uint32_t)N_PTS)

/* A point's bursts are seeded from its own block, so its noise, data and
   offsets are no other point's. --check's points are the sweep's. */
#define SEEDS_PER_POINT 1000u
_Static_assert (SEEDS_PER_POINT > MAX_BURSTS, "a point's seeds are its own");

/* --raw: the link without pre-compensation, its receiver and its span. */
static int g_raw;
/* --rate with the sweep: every burst's, Hz/s; NAN: the link's own. */
static double g_rate = NAN;

/* A burst's Doppler rate, rising then falling: the most the link has, the
   point's R_env or, without pre-compensation, an overhead pass's. */
static double
burst_rate (double fc, uint32_t s)
{
  const double r = !isnan (g_rate) ? g_rate
                   : g_raw         ? DP_CCSDS_415_RAW_RATE_PPM_S * 1e-6 * fc
                                   : DP_CCSDS_415_R_ENV_HZ_S;
  return s & 1u ? r : -r;
}

/* --check: the band's harder end, 2.8 GHz, at 7 dB, where every
   cross-check of dp_ber_report() holds with margin, at the library's
   error target: about ten bursts, the sweep's own seeds. To show the limit
   there takes five times as many, so this point refuses only a loss clearly
   above 1 dB, its whole interval past it; the committed sweep is what shows
   the limit at 7 dB. And the Es/N0
   floor at both carriers, at the errors the limit needs: about fourteen
   bursts each. The order is the sweep's. */
static const struct
{
  size_t        f, e;
  unsigned long errors;
} check_pts[] = { { 0u, 0u, LOSS_ERRORS },
                  { 1u, 0u, LOSS_ERRORS },
                  { 1u, 3u, DP_BER_TARGET_ERRORS } };
#define N_CHECK (sizeof check_pts / sizeof check_pts[0])

/* The Es/N0 `esn0_db` lies above what the BPSK bound needs for `ser`, dB. */
static double
loss_at (double esn0_db, double ser)
{
  return esn0_db - dp_ber_esn0_db_for_ser (2, ser);
}

/* The loss a count reads and its DP_BER_CONF interval, dB. */
typedef struct
{
  double db, lo, hi;
} loss_t;

static loss_t
loss_of (const dp_ber_t *b, double esn0_db)
{
  const dp_ber_ci_t ci = dp_ber_ci (b->errors, b->symbols, DP_BER_CONF);
  const double      p  = (double)b->errors / (double)b->symbols;
  return (loss_t){ loss_at (esn0_db, p), loss_at (esn0_db, ci.lo),
                   loss_at (esn0_db, ci.hi) };
}

/* The Dll replica's correlation loss for `code`, dB (#3134): the replica
   is the code interpolated between a quarter and three quarters of each
   chip, so with p the code's fraction of sign-changing boundaries,
   cyclically, its correlation with the chips is 1 - p/4 and its energy
   1 - p/3 (test_dll_core.c, replica_terms_follow_transitions). At 415.1
   the samples sweep every chip phase, so every correlation through it
   gives up rho^2/kappa: the prediction the loss column is read against. */
static double
replica_loss_db (const uint8_t *code, size_t sf)
{
  size_t flips = 0;
  for (size_t i = 0; i < sf; i++)
    flips += code[i] != code[(i + 1) % sf];
  const double p = (double)flips / (double)sf;
  return -10.0 * log10 ((1.0 - p / 4.0) * (1.0 - p / 4.0) / (1.0 - p / 3.0));
}

/* A carrier this far off is another one: half the way to the nearest that a
   BPSK loop can rest on, half the symbol rate away. */
#define OFF_LOCKED_HZ (DP_CCSDS_415_SYM_TEST / 4.0)

/* One burst's account. */
typedef struct
{
  double carrier_hz;
  double rate_hz_s;        /* the carrier's Doppler rate                */
  double t_track_ms;       /* the signal's first sample -> first symbol */
  double handover_err_hz;  /* the refine's carrier then, minus truth */
  size_t n_out;            /* symbols the receiver emitted              */
  size_t lock_at;          /* the window's start: all five flags
                              sustained (dp_ber_lock_all())             */
  int lock20;              /* they sustained inside DP_CCSDS_415_LOCK_S      */
  int unaligned_lock;      /* locked, and the meter could not align at
                              the window's start: its own verdict        */
  int align_tries;         /* positions the start's alignment took      */
  int end_tries;           /* and the end's                             */
  int early_lock;          /* the budget check: 1 the window opened
                              before the hand-over plus the analytic
                              budget, 0 not, -1 outside the loop's edge
                              (no prediction there)                    */
  size_t lo, hi;           /* the scored window, receiver symbols       */
  int    settled;          /* locked, and aligned at the window's start */
  int    slipped;          /* the end's alignment is not the start's    */
  int    slip_kind;        /* 1 lag moved (timing), 2 phase flipped
                              (carrier), 3 no alignment at the end      */
  long          lag;       /* detected at the start, against `base`     */
  double        lock_frac; /* scored symbols with symbol lock up        */
  unsigned long errors;    /* this burst's errors in the window         */
  unsigned long scored;    /* and the symbols scored                    */
  /* The polarity declaration (the code-only reference, #3629): the
     receiver flips its outputs from its first declaration, so the window
     is aligned from the later of the lock and the declaration, as
     #3623's pull-in cell is. decl_sym: the output count before the
     declaring call (rx_note_declaration()), -1 never. scored_from_decl:
     the reference is on and it declared; undeclared: the reference is on,
     the burst settled and it never declared (aligned from the lock);
     inverted: aligned from the declaration and the start's sync phase
     reads near pi, so the receiver declared the wrong sense. */
  long decl_sym;
  int  scored_from_decl, undeclared, inverted;
  int  lock_inverted; /* the same reading aligned from the lock */
  int  screened;      /* g_screen's reading: see there */

  /* Each lock flag inside the scored window, and last the five as one (up
     only while every one is): the times it went from up to down, and the
     symbols it was down. -1 with no window. Read once a push, about 1.1
     symbols, so a drop that ends inside one push is not seen. */
  long drops[DP_S415_N_FLAGS + 1], down[DP_S415_N_FLAGS + 1];

  unsigned long refused; /* seeds refused by the run's end */

  /* Hand-overs let go before a window opened. The burst is read from the
     hand-over after them, its symbols counted from there: a search between
     the two emits none, and the truth would run ahead of the count. */
  unsigned let_go;
  /* Pushes with `locked` up in those, and in the whole run with the carrier
     OFF_LOCKED_HZ or more from the truth. */
  unsigned locked_let_go, off_locked;
} burst_t;

/* Each flag's drops (up at one symbol, down at the next) and symbols down
   over [lo, hi), and in the last entry the same for all of them as one. A
   flag already down at lo has not dropped inside the window; its symbols
   down count. */
static void
flag_drops (unsigned char *const fl[DP_S415_N_FLAGS], size_t lo, size_t hi,
            long drops[DP_S415_N_FLAGS + 1], long down[DP_S415_N_FLAGS + 1])
{
  int was[DP_S415_N_FLAGS + 1] = { 0 };
  for (int k = 0; k <= DP_S415_N_FLAGS; k++)
    drops[k] = down[k] = 0;
  for (size_t i = lo; i < hi; i++)
    {
      int all = 1;
      for (int k = 0; k <= DP_S415_N_FLAGS; k++)
        {
          const int up = k < DP_S415_N_FLAGS ? fl[k][i] != 0 : all;
          all &= up;
          drops[k] += was[k] && !up;
          down[k] += !up;
          was[k] = up;
        }
    }
}

/* flag_drops() on flags drawn by hand: a flag that goes down while another
   is already down is no new drop of the five as one, and two that go down
   together are one; a flag down from the start of the window is down and
   has not dropped; what is outside the window is not counted. */
static void
flag_drops_counts (void)
{
  enum
  {
    N = 12
  };
  /*                               lo                          hi       */
  static const char *const up[DP_S415_N_FLAGS]
      = { "011100111011", "011111110011", "000001111111", "011111111111",
          "011111111110" };
  static const long want_drops[] = { 2, 1, 0, 0, 0, 1 },
                    want_down[]  = { 3, 2, 4, 0, 0, 7 };
  unsigned char     f[DP_S415_N_FLAGS][N];
  unsigned char    *fl[DP_S415_N_FLAGS];
  long              drops[DP_S415_N_FLAGS + 1], down[DP_S415_N_FLAGS + 1];
  for (int k = 0; k < DP_S415_N_FLAGS; k++)
    {
      for (int i = 0; i < N; i++)
        f[k][i] = up[k][i] == '1';
      fl[k] = f[k];
    }
  flag_drops (fl, 1, N - 1, drops, down);
  for (int k = 0; k <= DP_S415_N_FLAGS; k++)
    DP_CHECK_MSG (drops[k] == want_drops[k] && down[k] == want_down[k],
                  "a flag's drops and symbols down in the window");
}

/* Symbols from the claim's first on whose sign run_burst() makes a coin
   toss: 0 but in starts_bad_reads_bad(). */
static size_t g_spoil = 0;

/* --burst's marker trace (#3629): dp_ber_marker_place()'s candidates from
   `start`, in its own steps (half a marker, later), up to the one it takes.
   Each candidate is put to the placement itself (does it take this start?)
   and to the sync it would give on the received symbols (statistic,
   threshold, runner-up, phase), so the line says why a start was passed
   over. `start` is what the harness hands the placement. */
static void
marker_trace (const char *rule, const float complex *syms, size_t n,
              const uint8_t *truth, size_t n_truth, size_t start,
              const size_t *blk_of)
{
  const double s_blk = (double)PUSH / g_fs;
  const size_t step  = DP_BER_SYNC_SYMS / 2;
  const size_t took  = dp_ber_marker_place (truth, n_truth, syms, n, 2, start,
                                            DP_BER_SYNC_SYMS, DP_BER_LAG_SPAN,
                                            DP_BER_ALIGN_PFA, 1);
  printf ("# marker %s start %zu took %ld\n", rule, start,
          took == SIZE_MAX ? -1L : (long)took);
  for (size_t c = start; c <= took && c + DP_BER_SYNC_SYMS <= n_truth;
       c += step)
    {
      const size_t here = dp_ber_marker_place (
          truth, n_truth, syms, n, 2, c, DP_BER_SYNC_SYMS, DP_BER_LAG_SPAN,
          DP_BER_ALIGN_PFA, 1);
      dp_ber_marker_t mk = { NULL, DP_BER_SYNC_SYMS, c, 0, 0 };
      dp_ber_sync_t   sy = dp_ber_sync (syms, n, truth, n_truth, &mk, 2,
                                        DP_BER_LAG_SPAN, DP_BER_ALIGN_PFA);
      /* What the candidate spans: its truth's zeros (a code-only symbol's
         truth is 0, dp_air_symbol_bit()) and, at the sync's lag, the
         received symbols' signs over the same stretch, in receiver
         symbols and seconds. */
      size_t zeros = 0, pos = 0, got = 0;
      for (size_t j = 0; j < DP_BER_SYNC_SYMS; j++)
        {
          zeros += truth[c + j] == 0;
          const long r = (long)(c + j) - sy.lag;
          if (r >= 0 && (size_t)r < n)
            {
              pos += crealf (syms[r]) > 0.0f;
              got++;
            }
        }
      const long r0 = (long)c - sy.lag, r1 = r0 + DP_BER_SYNC_SYMS;
      printf ("# marker %s cand %zu rx %ld..%ld t_s %.6f..%.6f truth_zeros "
              "%zu of %u rx_pos %zu of %zu\n",
              rule, c, r0, r1,
              r0 >= 0 && (size_t)r0 < n ? (double)blk_of[r0] * s_blk : NAN,
              r1 >= 0 && (size_t)r1 < n ? (double)blk_of[r1] * s_blk : NAN,
              zeros, DP_BER_SYNC_SYMS, pos, got);
      printf ("# marker %s cand %zu placed %d sync_ok %d lag %ld stat %.2f "
              "thr %.2f margin_db %.2f runner_db %.2f phase_deg %.1f why %s\n",
              rule, c, here == c, sy.ok, sy.lag, sy.stat, sy.threshold,
              sy.margin_db, sy.runner_db, sy.phase * 180.0 / M_PI,
              sy.why ? sy.why : "-");
    }
}

/* --burst's reading (doppler#3629): where the scored stream's sense
   departs from the start marker's. Each symbol from the start marker's first
   to the window's end is scored alone against the start alignment, the
   marker's own symbols included (a copy of the marker placed past the truth
   excludes nothing); the departure is the split that maximizes the symbols
   right before it plus the symbols wrong after it. Prints the instants as
   symbols and as seconds (the start of the call that emitted them), and
   with a capture files the window's errors per ERR_STRIP symbols, scored as
   the burst row scores them, as ber.err500 at each strip's last symbol. */
static void
burst_turn (const float complex *syms, const size_t *blk_of, size_t n,
            const uint8_t *truth, size_t n_truth, const dp_ber_marker_t *mk,
            const dp_ber_sync_t *sy, const dp_ber_marker_t *mk_end,
            const dp_ber_sync_t *end, const burst_t *out, size_t decl_sym,
            size_t decl_blk, dp_tlm_t *tlm, int id_err)
{
  (void)decl_blk;
  const double    s_blk = (double)PUSH / g_fs;
  const long      s0l   = (long)mk->t0 - sy->lag;
  const size_t    s0    = s0l > 0 ? (size_t)s0l : 0;
  const size_t    hi    = out->hi;
  dp_ber_marker_t open  = *mk;
  open.t0               = n_truth; /* past the truth: excludes nothing */
  unsigned char *wrong  = dp_xmalloc (hi > s0 ? hi - s0 : 1);
  dp_ber_t       one;
  dp_ber_init (&one, 2, ULONG_MAX);
  size_t nw = 0;
  for (size_t i = s0; i < hi; i++)
    {
      const unsigned long e = one.errors, sc = one.symbols;
      dp_ber_score (&one, syms, i, i + 1, truth, n_truth, &open, sy);
      wrong[i - s0] = (unsigned char)(one.symbols > sc && one.errors > e);
      nw += wrong[i - s0];
    }
  dp_ber_free (&one);
  /* right before k + wrong from k: start at k = s0 (all wrong count). */
  size_t best = s0, right_before = 0, wrong_after = nw;
  size_t best_score = nw, best_rb = 0;
  for (size_t k = s0; k < hi; k++)
    {
      right_before += !wrong[k - s0];
      wrong_after -= wrong[k - s0];
      if (right_before + wrong_after > best_score)
        {
          best_score = right_before + wrong_after;
          best       = k + 1;
          best_rb    = right_before;
        }
    }
  const long e0 = (long)mk_end->t0 - end->lag;
  printf ("# turn lock_at %zu t_s %.6f\n", out->lock_at,
          (double)blk_of[out->lock_at] * s_blk);
  printf ("# turn start_marker %zu..%zu t_s %.6f lag %ld\n", s0, s0 + mk->n,
          (double)blk_of[s0] * s_blk, sy->lag);
  printf ("# turn end_marker %ld t_s %.6f lag %ld phase_turn_deg %.1f\n", e0,
          e0 >= 0 && (size_t)e0 < n ? (double)blk_of[e0] * s_blk : NAN,
          end->lag, (end->phase - sy->phase) * 180.0 / M_PI);
  printf ("# turn scored %zu..%zu departure %zu t_s %.6f right_before %zu "
          "of %zu wrong_after %zu of %zu\n",
          out->lo, hi, best, best < n ? (double)blk_of[best] * s_blk : NAN,
          best_rb, best - s0, best_score - best_rb, hi - best);
  if (decl_sym != SIZE_MAX)
    printf ("# turn departure_minus_decl %ld symbols\n",
            (long)best - (long)decl_sym);
  /* The strip, scored as the row is: the start marker, the alignment, and
     the window [lo, hi). */
  unsigned long sum = 0;
  for (size_t a = out->lo; a < hi; a += ERR_STRIP)
    {
      const size_t b = a + ERR_STRIP < hi ? a + ERR_STRIP : hi;
      dp_ber_t     s;
      dp_ber_init (&s, 2, ULONG_MAX);
      dp_ber_score (&s, syms, a, b, truth, n_truth, mk, sy);
      sum += s.errors;
      printf ("# strip %zu..%zu errors %lu of %lu\n", a, b, s.errors,
              s.symbols);
      if (tlm)
        {
          dp_tlm_set_now (tlm, (uint64_t)(blk_of[b - 1] + 1) * PUSH);
          dp_tlm_emit (tlm, id_err, (double)s.errors);
        }
      dp_ber_free (&s);
    }
  printf ("# strip sum %lu (row %lu)\n", sum, out->errors);
  free (wrong);
}

/* The symbols a marker aligned from the lock can reach: its search span, then
   its own length. A declaration at least this long after the lock leaves that
   marker wholly in the sense before the flip. */
#define PIN_APART ((size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS)

/* Set: run_burst() stops at the polarity declaration and scores nothing.
   `screened` then says whether the receiver flipped its outputs there, so
   that they were inverted until then, at least PIN_APART symbols after the
   five locks. That is known a tenth of the way into a burst. */
static int g_screen = 0;

/* Set: the window does not wait for the timing flag, the last of the five. It
   is a caller who keeps symbols from the symbol lock on. */
static int g_no_timing = 0;

/* Score syms[lo, hi) into `p` by kind. Receiver symbol i is air symbol
   base + i + lag, and its place in the frame says which kind it is. Each run
   of one kind goes to the meter whole, under the burst's own marker and
   alignment, so a symbol is judged here exactly as the whole count judges it.
   Two things must hold, and it returns non-zero where one does not. The
   opening carries the code alone, so every symbol placed there was sent as
   0: a place read off by a few symbols takes in data, half of it 1. And the
   two kinds add up to the whole count, `symbols` and `errors`: a symbol
   missed or taken twice does not. */
static int
split_score (split_t *p, const float complex *syms, size_t lo, size_t hi,
             long base, const uint8_t *truth, size_t n_truth,
             const dp_ber_marker_t *mk, const dp_ber_sync_t *sy,
             unsigned long symbols, unsigned long errors)
{
  const unsigned long n0 = p->data.symbols + p->opening.symbols;
  const unsigned long e0 = p->data.errors + p->opening.errors;
  for (size_t i = lo; i < hi;)
    {
      const long   at   = (base + (long)i + sy->lag) % DP_CCSDS_415_FRAME_SYM;
      const int    open = at < DP_CCSDS_415_CODE_ONLY_SYM;
      const size_t left = (size_t)((open ? DP_CCSDS_415_CODE_ONLY_SYM
                                         : DP_CCSDS_415_FRAME_SYM)
                                   - at);
      const size_t j    = hi - i < left ? hi : i + left;
      for (size_t k = i; open && k < j; k++)
        DP_REQUIRE_MSG ((size_t)((long)k + sy->lag) < n_truth
                            && truth[(long)k + sy->lag] == 0,
                        "a symbol of the opening was sent as code alone");
      dp_ber_score (open ? &p->opening : &p->data, syms, i, j, truth, n_truth,
                    mk, sy);
      i = j;
    }
  DP_REQUIRE_MSG (p->data.symbols + p->opening.symbols - n0 == symbols
                      && p->data.errors + p->opening.errors - e0 == errors,
                  "the data symbols and the opening's are the whole burst");
  return 0;
}

/* A draw's emitter on the 415.1 scene, its truth, and the receiver. */
typedef struct
{
  double                          carrier_hz;
  uint8_t                        *pay, *bits; /* sent; by symbol from 0 */
  size_t                          n_sym;
  dp_air_t                        air;
  dp_async_dsss_receiver_state_t *rx;
} scene_t;

static int
scene_init (scene_t *sc, const uint8_t *code, double fc, double esn0_db,
            double rate, uint32_t seed, uint32_t *st)
{
  const double cn0 = dp_ccsds_415_cn0 (esn0_db, DP_CCSDS_415_SYM_TEST);
  sc->carrier_hz   = (2.0 * dp_uni (st) - 1.0) * DP_CCSDS_415_SPAN_HZ;
  /* Without pre-compensation an offset is on its way to zero, as a pass's is:
     it stays inside the span for as long as a burst can last. */
  if (g_raw)
    sc->carrier_hz = -copysign (sc->carrier_hz * DP_CCSDS_415_RAW_SPAN_PPM
                                    * 1e-6 * fc / DP_CCSDS_415_SPAN_HZ,
                                rate);
  const size_t n_bits = (size_t)(BURST_S * DP_CCSDS_415_SYM_TEST) + 400;
  sc->pay             = dp_xmalloc (n_bits);
  for (size_t i = 0; i < n_bits; i++)
    sc->pay[i] = (uint8_t)(dp_uni (st) < 0.5);
  dp_air_emitter_t e = dp_s415_emitter (code, fc, sc->carrier_hz, rate, cn0,
                                        DP_S415_START_DRAWN, seed);
  e.frame_off        = dp_s415_start_sym (seed);
  e.bits             = sc->pay;
  e.n_bits           = n_bits;
  DP_REQUIRE (
      dp_air_init (&sc->air, &e, 1, g_fs, cn0, 7919u * seed + 1u, PUSH));
  /* Whether the emitter sends `pay` needs no check of its own here: the
     truth alignment is that check, as it was on the 3.069 Mcps point,
     where the synth's own PRBS left 37 of 38 bursts unaligned and the
     38th caught as slipped. */
  /* counted from symbol 0, so past the burst by where it starts */
  sc->n_sym = e.frame_off + (size_t)(BURST_S * DP_CCSDS_415_SYM_TEST) + 200;
  sc->bits  = dp_xmalloc (sc->n_sym);
  for (size_t i = 0; i < sc->n_sym; i++)
    sc->bits[i] = (uint8_t)(dp_air_symbol_bit (&sc->air, 0, (long)i) > 0);
  sc->rx = dp_s415_rx_shipped (code, fc, g_fs, !g_raw);
  DP_REQUIRE (sc->rx != NULL);
  return 0;
}

static void
scene_free (scene_t *sc)
{
  free (sc->bits);
  free (sc->pay);
  dp_async_dsss_receiver_destroy (sc->rx);
  dp_air_free (&sc->air);
}

/* --starts: whether the bits have the sent sense once `locked` is up, and
   what the sign was decided on. A start runs STARTS_S past `locked`: every
   sign is decided again in each code-only window, three a second. */
#define STARTS_S 1.2
/* A stretch is inverted where INV_WRONG of INV_RUN symbols in a row are:
   at 4 dB, 1.3 % wrong, noise alone does that less than once in 1e30. */
#define INV_RUN 32
#define INV_WRONG 24

typedef struct
{
  double   carrier_hz, rate_hz_s, t_track_ms;
  unsigned let_go, locked_let_go; /* before `locked`; pushes with it up */
  long     lock_at;               /* `locked` first up; -1 never         */
  long     decl;                  /* the sign first decided              */
  long     car_up, demod_up;      /* the flags' last rise before `locked` */
  unsigned known_drops;           /* polarity_known taken back            */
  long     signs;                 /* times the sign itself changed        */
  long     again;                 /* first decision after car_up          */
  long     whole;                 /* and on symbols all after it          */
  int      aligned, lost;         /* lost: let go after `locked`          */
  long     inv_first, inv_last, inv_locked; /* inverted; under `locked`   */
} start_t;

static int
run_start (const uint8_t *code, double fc, double esn0_db, double rate,
           uint32_t seed, start_t *o)
{
  uint32_t st = trial_rng (seed);
  scene_t  sc;
  DP_REQUIRE (scene_init (&sc, code, fc, esn0_db, rate, seed, &st) == 0);
  dp_async_dsss_receiver_state_t *rx = sc.rx;
  const size_t tail = (size_t)(STARTS_S * DP_CCSDS_415_SYM_TEST);
  const size_t ocap = (size_t)(BURST_S * DP_CCSDS_415_SYM_TEST) + 64 + OUT_CAP;
  float complex *blk      = dp_xmalloc (PUSH * sizeof *blk);
  float complex *syms     = dp_xmalloc (ocap * sizeof *syms);
  unsigned char *up       = dp_xmalloc (ocap);
  const size_t   lock_blk = (size_t)(DP_CCSDS_415_LOCK_S * g_fs / PUSH);
  size_t         n = 0, first_in = SIZE_MAX;
  int            on = 0, known = 0, pol = 1;
  unsigned       here = 0;
  memset (o, 0, sizeof *o);
  o->carrier_hz = sc.carrier_hz;
  o->rate_hz_s  = rate;
  o->t_track_ms = NAN;
  o->lock_at = o->decl = o->car_up = o->demod_up = o->again = o->whole = -1;
  o->inv_first = o->inv_last = -1;
  for (size_t b = 0;
       o->lock_at >= 0 ? n < (size_t)o->lock_at + tail : b < lock_blk; b++)
    {
      DP_REQUIRE (dp_air_next (&sc.air, blk, PUSH));
      const size_t k
          = dp_async_dsss_receiver_steps (rx, blk, PUSH, syms + n, OUT_CAP);
      const int was = on;
      on            = dp_async_dsss_receiver_status (rx).state
                      == DP_ASYNC_DSSS_RX_TRACKING;
      if (!on && was && o->lock_at >= 0)
        {
          o->lost = 1;
          break;
        }
      if (on && !was)
        {
          if (first_in != SIZE_MAX)
            {
              memmove (syms, syms + n, k * sizeof *syms);
              o->let_go++;
              o->locked_let_go += here;
            }
          n             = 0;
          first_in      = b * PUSH;
          known         = 0;
          pol           = 1;
          here          = 0;
          o->decl       = -1;
          o->car_up     = -1;
          o->demod_up   = -1;
          o->again      = -1;
          o->whole      = -1;
          o->t_track_ms = (double)(first_in + PUSH) / g_fs * 1e3;
        }
      if (!on)
        continue;
      const int lk = dp_async_dsss_receiver_get_locked (rx);
      for (size_t j = 0; j < k; j++)
        up[n + j] = (unsigned char)lk;
      here += (unsigned)lk;
      /* The sign: when decided, whether taken back, how often changed. */
      const int kn = dp_async_dsss_receiver_get_polarity_known (rx);
      const int po = dp_async_dsss_receiver_get_polarity (rx);
      if (kn && o->decl < 0)
        o->decl = (long)n;
      o->known_drops += known && !kn;
      o->signs += known && kn && po != pol;
      known = kn;
      pol   = po;
      /* The carrier's flag, and the first window that decides after it: the
         ring full and under the transition threshold, as the receiver asks
         it, and then with every symbol in it after the flag. */
      const int car = dp_carrier_nda_get_locked (&rx->car);
      if (o->lock_at < 0)
        {
          if (!car)
            o->car_up = o->again = o->whole = -1;
          else if (o->car_up < 0)
            o->car_up = (long)n;
          if (!dp_mpsk_receiver_get_locked (rx->rx))
            o->demod_up = -1;
          else if (o->demod_up < 0)
            o->demod_up = (long)n;
        }
      n += k;
      const int window
          = rx->ref_len == rx->ref_span && rx->ref_trans < rx->ref_k;
      if (k && window && o->car_up >= 0)
        {
          if (o->again < 0)
            o->again = (long)n;
          if (o->whole < 0 && (long)n - (long)rx->ref_span >= o->car_up)
            o->whole = (long)n;
        }
      if (lk && o->lock_at < 0)
        o->lock_at = (long)(n - k);
    }
  DP_CHECK_MSG (!dp_air_data_ended (&sc.air), "the data covered the start");
  const size_t guard = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
  if (o->lock_at >= 0 && !o->lost && n > guard)
    {
      long base = dp_air_truth (&sc.air, 0, first_in).symbol - 60;
      if (base < 0)
        base = 0;
      const uint8_t  *truth = sc.bits + base;
      const long      nt    = (long)sc.n_sym - base;
      dp_ber_marker_t mk;
      dp_ber_sync_t   sy
          = dp_ber_align_at (syms, n, truth, (size_t)nt, n - guard, 0,
                             DP_BER_LAG_SPAN, -1, &mk, NULL);
      o->aligned   = sy.ok;
      size_t wrong = 0;
      long   last  = -1; /* the last symbol counted into inv_locked */
      for (long i = o->decl; sy.ok && i >= 0 && i < (long)n; i++)
        {
          /* bit 0 is +1: the sent sense, not the marker's. */
#define BAD(j)                                                                \
  ((j) + sy.lag >= 0 && (j) + sy.lag < nt                                     \
   && (crealf (syms[j]) < 0.0f) != (truth[(j) + sy.lag] != 0))
          wrong += BAD (i);
          if (i - INV_RUN >= o->decl)
            wrong -= BAD (i - INV_RUN);
#undef BAD
          if (i - INV_RUN + 1 < o->decl || wrong < INV_WRONG)
            continue;
          if (o->inv_first < 0)
            o->inv_first = i - INV_RUN + 1;
          o->inv_last = i;
          for (long j = i - INV_RUN + 1 > last ? i - INV_RUN + 1 : last + 1;
               j <= i; j++)
            o->inv_locked += up[j];
          last = i;
        }
    }
  free (up);
  free (syms);
  free (blk);
  scene_free (&sc);
  return 0;
}

/* One burst at carrier `fc` and `esn0_db`: the 415.1 scene
   (native/tests/dp_air_test.h -- the shipped synth sending the harness's
   own i.i.d. bits in the 275-in-1,000 frame, the front end's converter to
   11 MSa/s, a Doppler channel at the carrier, the shipped noise), the
   shipped receiver (dp_s415_rx_shipped()); render, receive,
   settle, align, check the end's alignment, and score into `acc`. `last`
   keeps the alignment of a scored burst for dp_ber_report(). */
static int
run_burst (const uint8_t *code, double fc, double esn0_db, double rate,
           uint32_t seed, dp_ber_t *acc, burst_t *out, dp_ber_sync_t *last)
{
  uint32_t st = trial_rng (seed);
  scene_t  sc;
  DP_REQUIRE (scene_init (&sc, code, fc, esn0_db, rate, seed, &st) == 0);
  out->carrier_hz                        = sc.carrier_hz;
  out->rate_hz_s                         = rate;
  const size_t                    n_blk  = (size_t)(BURST_S * g_fs / PUSH);
  const size_t                    n_sym  = sc.n_sym;
  uint8_t                        *bits   = sc.bits;
  dp_async_dsss_receiver_state_t *rx     = sc.rx;
  dp_tlm_t                       *tlm    = NULL;
  dp_tlm_capture_t               *tcap   = NULL;
  int                             id_err = -1;
  /* The capture keeps a pointer to its clock, so it lives as long as the
     capture does. */
  dp_sample_clock_t clk;
  if (g_tlm_path)
    {
      tlm = dp_tlm_create (1u << 16);
      DP_REQUIRE (tlm
                  && dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1)
                         == DP_OK);
      id_err = dp_tlm_probe (tlm, "ber.err500", 1);
      DP_REQUIRE (id_err >= 0);
      dp_sample_clock_init (&clk, g_fs, 0);
      tcap = dp_tlm_capture_open (tlm, PUSH, g_tlm_path, &clk);
      DP_REQUIRE (tcap != NULL);
    }
  /* The declaration: the output count before the call in which the
     receiver's polarity became known (#3623's rx_note_declaration()), and
     that call's block. */
  size_t decl_sym = SIZE_MAX, decl_blk = SIZE_MAX;

  const size_t ocap = (size_t)(BURST_S * DP_CCSDS_415_SYM_TEST) + 64 + OUT_CAP;
  float complex *blk    = dp_xmalloc (PUSH * sizeof *blk);
  float complex *syms   = dp_xmalloc (ocap * sizeof *syms);
  size_t        *blk_of = dp_xmalloc (ocap * sizeof *blk_of);
  /* The five lock flags, one a symbol (dp_s415_lock_flags()'s order). */
  unsigned char *fl[DP_S415_N_FLAGS];
  for (int k = 0; k < DP_S415_N_FLAGS; k++)
    fl[k] = dp_xmalloc (ocap);
  /* Where each flag's current run of ups began (SIZE_MAX: down), and the
     symbol the burst stops at: DP_S415_SCORE_S past the first symbol at
     which every flag has been up PI_SUSTAIN in a row. */
  size_t run0[DP_S415_N_FLAGS];
  for (int k = 0; k < DP_S415_N_FLAGS; k++)
    run0[k] = SIZE_MAX;
  const size_t score_syms = (size_t)(DP_S415_SCORE_S * DP_CCSDS_415_SYM_TEST);
  const size_t lock_blk   = (size_t)(DP_CCSDS_415_LOCK_S * g_fs / PUSH);
  size_t       stop_at    = SIZE_MAX;
  size_t       n = 0, first_in = SIZE_MAX;
  out->handover_err_hz = NAN;
  out->let_go = out->locked_let_go = out->off_locked = 0;
  int      on                                        = 0; /* tracking */
  unsigned locked_here = 0; /* pushes with `locked` up, this hand-over */
  for (size_t b = 0; b < n_blk && n < stop_at; b++)
    {
      /* No window opened inside the allocation: the burst has said what
         it can. */
      if (stop_at == SIZE_MAX && b >= lock_blk)
        break;
      if (tlm)
        dp_tlm_set_now (tlm, sc.air.n_out);
      DP_REQUIRE (dp_air_next (&sc.air, blk, PUSH));
      size_t room = ocap - n;
      size_t k    = dp_async_dsss_receiver_steps (
          rx, blk, PUSH, syms + n, room < OUT_CAP ? room : OUT_CAP);
      /* A new hand-over with no window open yet: the burst starts here. One
         let go inside its window stays as it is, and does not align at the
         end. */
      const int was = on;
      on            = dp_async_dsss_receiver_status (rx).state
                      == DP_ASYNC_DSSS_RX_TRACKING;
      if (on && !was && first_in != SIZE_MAX && stop_at == SIZE_MAX)
        {
          memmove (syms, syms + n, k * sizeof *syms);
          out->let_go++;
          out->locked_let_go += locked_here;
          locked_here = 0;
          n           = 0;
          first_in = decl_sym = decl_blk = SIZE_MAX;
          for (int f = 0; f < DP_S415_N_FLAGS; f++)
            run0[f] = SIZE_MAX;
        }
      if (on && dp_async_dsss_receiver_get_locked (rx))
        {
          locked_here++;
          out->off_locked
              += fabs (dp_carrier_nda_get_norm_freq (&rx->car) * g_fs
                       - dp_air_truth (&sc.air, 0, (b + 1) * PUSH).car_hz)
                 >= OFF_LOCKED_HZ;
        }
      /* The flags after the push, for every symbol it emitted. */
      unsigned char up[DP_S415_N_FLAGS];
      dp_s415_lock_flags (rx, up);
      if (g_no_timing)
        up[DP_S415_FLAG_SYNC] = up[DP_S415_FLAG_SYM];
      for (int f = 0; f < DP_S415_N_FLAGS; f++)
        {
          for (size_t j = 0; j < k; j++)
            fl[f][n + j] = up[f];
          if (!up[f])
            run0[f] = SIZE_MAX;
          else if (run0[f] == SIZE_MAX && k)
            run0[f] = n;
        }
      if (k && first_in == SIZE_MAX)
        {
          /* The hand-over: the refine's carrier, frozen once tracking --
             what the carrier loops were seeded with, against the truth at
             that sample, so the measure holds for a ramped emitter too. */
          first_in             = b * PUSH;
          out->handover_err_hz = dp_async_dsss_receiver_get_doppler_hz (rx)
                                 - dp_air_truth (&sc.air, 0, first_in).car_hz;
        }
      if (rx_note_declaration (rx, &decl_sym, n))
        decl_blk = b;
      for (size_t j = 0; j < k; j++)
        blk_of[n + j] = b;
      n += k;
      if (stop_at == SIZE_MAX)
        {
          size_t open = 0;
          int    all  = 1;
          for (int f = 0; f < DP_S415_N_FLAGS && all; f++)
            {
              all = run0[f] != SIZE_MAX && n - run0[f] >= PI_SUSTAIN_SYMS;
              if (all && run0[f] > open)
                open = run0[f];
            }
          if (all)
            stop_at = open + score_syms;
        }
      if (g_screen && decl_sym != SIZE_MAX)
        break;
    }
  out->screened = decl_sym != SIZE_MAX && stop_at != SIZE_MAX
                  && decl_sym >= stop_at - score_syms + PIN_APART
                  && dp_async_dsss_receiver_get_polarity (rx) < 0;
  DP_CHECK_MSG (!dp_air_data_ended (&sc.air),
                "the burst's data covered its run");

  out->n_out   = n;
  out->refused = dp_async_dsss_receiver_status (rx).refused_hits;
  out->t_track_ms
      = first_in == SIZE_MAX ? NAN : (double)(first_in + PUSH) / g_fs * 1e3;
  out->settled = out->slipped = out->slip_kind = 0;
  out->lock20 = out->unaligned_lock = 0;
  out->align_tries = out->end_tries = 0;
  out->early_lock                   = -1;
  out->lock_at = out->lo = out->hi = 0;
  out->lag                         = 0;
  out->lock_frac                   = NAN;
  for (int k = 0; k <= DP_S415_N_FLAGS; k++)
    out->drops[k] = out->down[k] = -1;
  out->errors = out->scored = 0;
  const int ref_on          = dp_async_dsss_receiver_get_window_len (rx) > 0;
  out->decl_sym             = decl_sym == SIZE_MAX ? -1L : (long)decl_sym;
  out->scored_from_decl     = ref_on && decl_sym != SIZE_MAX;
  out->undeclared = out->inverted = out->lock_inverted = 0;

  if (!g_screen && n >= MIN_OUT && rx->rx && first_in != SIZE_MAX)
    {
      /* The window (async-dsss-receiver.md, "The error-rate window"): the
         latest of the five flags' sustained symbols, inside
         DP_CCSDS_415_LOCK_S of the signal's first sample. Symbol i is about
         first_in / fs + i / symbol_rate into the burst. */
      const double  t0    = (double)(first_in + PUSH) / g_fs;
      const double  lim_s = (DP_CCSDS_415_LOCK_S - t0) * DP_CCSDS_415_SYM_TEST;
      const int64_t at
          = lim_s < 0.0 ? -1
                        : dp_ber_lock_all ((const unsigned char *const *)fl,
                                           DP_S415_N_FLAGS, n, PI_SUSTAIN_SYMS,
                                           0.9, (size_t)lim_s, NULL);
      /* The analytic budget, as a check where it predicts: a hand-over
         inside the loop's worst-start edge (carrier_edge.h). */
      const double bn_t = rx->rx->l.timing.bn;
      const double bn_c = adsss_carrier_bn_symbol (rx);
      if (fabs (out->handover_err_hz)
          <= hb_edge_hz (fc, esn0_db, rx->car.lf.bn))
        out->early_lock
            = at >= 0 && (double)at < (double)dp_ber_settle_syms (bn_t, bn_c);
      if (at >= 0)
        {
          out->lock20  = 1;
          out->lock_at = (size_t)at;
        }

      /* Truth from the symbol the emitter was on when the receiver first
         emitted: the chain's delays are a few dozen symbols, inside the
         alignment's span. */
      long base = dp_air_truth (&sc.air, 0, first_in).symbol - 60;
      if (base < 0)
        base = 0;
      const uint8_t *truth   = bits + base;
      const size_t   n_truth = n_sym - (size_t)base;
      const size_t   guard   = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
      const size_t   hi
          = out->lock_at + score_syms < n ? out->lock_at + score_syms : n;
      dp_ber_marker_t mk, mk_end;
      /* The window opens at the later of the lock and the declaration: a
         marker before the declaration reads the sense the receiver is
         about to flip, and counts every symbol after the flip wrong
         (#3629). The window's end stays where the
         lock puts it, so a later declaration scores fewer symbols. */
      const size_t from_sym = out->scored_from_decl && decl_sym > out->lock_at
                                  ? decl_sym
                                  : out->lock_at;
      for (size_t i = from_sym; i < n && i - from_sym < g_spoil; i++)
        if (dp_uni (&st) < 0.5)
          syms[i] = -syms[i];
      if (out->lock20)
        out->unaligned_lock = 1;
      if (g_burst && out->lock20)
        {
          marker_trace ("lock", syms, n, truth, n_truth,
                        out->lock_at + DP_BER_LAG_SPAN, blk_of);
          marker_trace ("decl", syms, n, truth, n_truth,
                        from_sym + DP_BER_LAG_SPAN, blk_of);
          /* The code-only windows: the truth's zero runs of at least 100
             (i.i.d. data bits do not run that long), in receiver symbols
             at the start's lag. */
          dp_ber_marker_t mk0;
          const long      lg = dp_ber_align_at (syms, n, truth, n_truth,
                                                from_sym + DP_BER_LAG_SPAN, 0,
                                                DP_BER_LAG_SPAN, 1, &mk0, NULL)
                                   .lag;
          const double    s_blk = (double)PUSH / g_fs;
          for (size_t i = 0; i < n_truth;)
            {
              size_t j = i;
              while (j < n_truth && truth[j] == 0)
                j++;
              if (j - i >= 100)
                {
                  const long a = (long)i - lg, b = (long)j - lg;
                  printf ("# codeonly truth %zu..%zu rx %ld..%ld t_s "
                          "%.6f..%.6f\n",
                          i, j, a, b,
                          a >= 0 && (size_t)a < n ? (double)blk_of[a] * s_blk
                                                  : NAN,
                          b >= 0 && (size_t)b < n ? (double)blk_of[b] * s_blk
                                                  : NAN);
                }
              i = j > i ? j : i + 1;
            }
        }
      if (out->lock20 && from_sym + 2 * guard + 500 < hi)
        {
          /* The meter aligns once, at the window's start. */
          dp_ber_sync_t sy = dp_ber_align_at (
              syms, n, truth, n_truth, from_sym + DP_BER_LAG_SPAN, 0,
              DP_BER_LAG_SPAN, 1, &mk, &out->align_tries);
          if (sy.ok)
            {
              dp_ber_sync_t end = dp_ber_align_at (
                  syms, n, truth, n_truth, hi - guard, 0, DP_BER_LAG_SPAN, -1,
                  &mk_end, &out->end_tries);
              out->settled        = 1;
              out->unaligned_lock = 0;
              out->undeclared     = ref_on && !out->scored_from_decl;
              /* The resolver's promise: from its declaration the symbols
                 read the transmitted bits' own sense, the start's sync
                 phase near 0 (a 1 - 2b map). Near pi it declared wrong. */
              out->inverted = out->scored_from_decl && cos (sy.phase) < 0.0;
              dp_ber_marker_t     mkl;
              const dp_ber_sync_t syl = dp_ber_align_at (
                  syms, n, truth, n_truth, out->lock_at + DP_BER_LAG_SPAN, 0,
                  DP_BER_LAG_SPAN, 1, &mkl, NULL);
              out->lock_inverted = syl.ok && cos (syl.phase) < 0.0;
              out->lag           = sy.lag;
              out->slip_kind     = !end.ok                            ? 3
                                   : end.lag != sy.lag                ? 1
                                   : cos (end.phase - sy.phase) < 0.0 ? 2
                                                                      : 0;
              out->slipped       = out->slip_kind != 0;
              /* Scored from the first symbol the claim covers, the ones
                 ahead of the marker included: a receiver bad at the start
                 has to show it here (starts_bad_reads_bad()). The marker's
                 own symbols are left out by dp_ber_score(), so the
                 alignment and the count share none. */
              out->lo = from_sym;
              out->hi = hi;
              /* A burst that slipped is counted and kept out of the
                 point's tally: past the slip every symbol is a coin toss,
                 and folded in it would read the point near 0.5 and end it
                 on its error target. Its own rate is still the burst
                 row's. */
              dp_ber_t      one;
              dp_ber_t     *into = out->slipped ? &one : acc;
              unsigned long e0 = 0, s0 = 0;
              dp_ber_init (&one, 2, ULONG_MAX);
              if (!out->slipped)
                {
                  e0 = acc->errors;
                  s0 = acc->symbols;
                }
              dp_ber_score (into, syms, out->lo, out->hi, truth, n_truth, &mk,
                            &sy);
              out->errors = into->errors - e0;
              out->scored = into->symbols - s0;
              if (g_split && !out->slipped)
                DP_REQUIRE (split_score (g_split, syms, out->lo, out->hi, base,
                                         truth, n_truth, &mk, &sy, out->scored,
                                         out->errors)
                            == 0);
              dp_ber_free (&one);
              size_t upn = 0;
              for (size_t i = out->lo; i < out->hi; i++)
                upn += fl[DP_S415_FLAG_SYM][i];
              out->lock_frac = (double)upn / (double)(out->hi - out->lo);
              flag_drops (fl, out->lo, out->hi, out->drops, out->down);
              if (!out->slipped)
                *last = sy;
              if (g_burst)
                burst_turn (syms, blk_of, n, truth, n_truth, &mk, &sy, &mk_end,
                            &end, out, decl_sym, decl_blk, tlm, id_err);
            }
        }
    }

  if (g_burst)
    {
      const double s_blk = (double)PUSH / g_fs;
      printf ("# turn decl_sym %ld decl_t_s %.6f\n",
              decl_sym == SIZE_MAX ? -1L : (long)decl_sym,
              decl_blk == SIZE_MAX ? NAN : (double)decl_blk * s_blk);
    }
  if (tcap)
    {
      uint64_t dropped = 0;
      DP_REQUIRE (rx_tlm_capture_finish (tcap, rx, g_tlm_path, &dropped) == 0);
      printf ("# tlm %s dropped %llu ring_dropped %llu\n", g_tlm_path,
              (unsigned long long)dropped,
              (unsigned long long)dp_tlm_dropped (tlm));
      dp_tlm_destroy (tlm);
    }
  for (int k = 0; k < DP_S415_N_FLAGS; k++)
    free (fl[k]);
  free (blk_of);
  free (syms);
  free (blk);
  scene_free (&sc);
  return 0;
}

/* ── SPEC: the receivers at the 415.1-B-1 point, as a pool runs them ─────
 *
 * docs/design/async-dsss-receiver.md §1, §4.4. Three emitters with KNOWN
 * bits on one Gold code with the 275-symbol code-only window opening every
 * 1,000 symbols: the 415.1 scene (native/tests/dp_air_test.h -- the shipped
 * synth, the front end's converter to 11 MSa/s, a DopplerChannel at the
 * carrier: -900, +100 and +1,100 Hz, 0, 300 and 600 chips apart), plus the
 * shipped awgn at Es/N0. An AsyncDsssPool of four receivers at 11 MSa/s
 * (+/-1,500 Hz, 400 Hz/s, the window, the carrier set) takes them; each
 * receiver holding an emitter at the end is scored against that emitter's
 * bits with dp_ber_test.h: settled, aligned by a detected marker, and
 * checked for a changed alignment at the end ("slipped": a carrier
 * half-cycle or a symbol it never recovered). The clean tally is the
 * unslipped receivers'.
 *
 * The sweep: 2.2 and 2.8 GHz, 4 dB (SPEC_TRIALS_FLOOR draws) and 7 dB
 * (SPEC_TRIALS_HI), each until SPEC_K receivers have scored, printed.
 * Each receiver is scored on the error-rate window (the bursts' LOCKED,
 * above): from all five flags sustained, inside DP_CCSDS_415_LOCK_S, for
 * DP_S415_SCORE_S, aligned once at the start. --check: one draw at
 * 2.8 GHz, the band's harder end, at 7 dB, asserting that every emitter is
 * held, locked inside 20 s and aligned at its lock, and none slipped; the loss
 * is printed, as the burst sweep's is (the allowed loss is doppler#3157's).
 * The floor's rows move with the draw and are printed, not asserted.
 *
 * The loss is the labelled Es/N0 less the Es/N0 the measured SER implies on
 * the BPSK bound, and the label is the emitter's C/N0 AT THE ANTENNA
 * (dp_air_test.h): it includes the front end's band, which keeps 0.917 of
 * a rectangular chip's power at 2.8 GHz (0.38 dB) and 0.946 at 2.2 (0.24).
 * The 1.5 dB margin this row once asserted retired with the three kinds
 * of row (#3134): it was a regression margin set above the run it gated,
 * not a derived bound. */
#define SPEC_K 3
#define SPEC_NRX 4
#define SPEC_PUSH 4096u
/* A draw's cap: every held receiver's window opens inside
   DP_CCSDS_415_LOCK_S and scores DP_S415_SCORE_S, and the draw stops as soon
   as SPEC_K have (spec_draw()). */
#define SPEC_S (DP_CCSDS_415_LOCK_S + DP_S415_SCORE_S)
#define SPEC_TRIALS_FLOOR 30
#define SPEC_TRIALS_HI 40

static const double spec_dop[SPEC_K] = { -900.0, 100.0, 1100.0 };
/* `--spc N`: the scene at N whole samples a chip (0: dp_air_test.h's
   default, 4); 2 makes the front end interpolate, for the comparison. */
static unsigned spec_spc = 0;

/* Each emitter's code offset: silence ahead of its first chip, past the
   scene's drawn start, which all three share so the offsets hold. */
static const double spec_lag_chips[SPEC_K] = { 0.0, 300.0, 600.0 };

typedef struct
{
  size_t   held, scored, unaligned, slipped;
  size_t   unlocked; /* held, and not locked inside DP_CCSDS_415_LOCK_S     */
  dp_ber_t all, clean;
} spec_t;

/* One draw: the pool on SPEC_S of the scene at `fc`, every holding
   receiver scored into `out`. */
static int
spec_draw (const uint8_t *code, double fc, double esn0, uint32_t seed,
           double secs, spec_t *out)
{
  const double chip   = dp_ccsds_415_chip_rate (fc);
  const double cn0    = dp_ccsds_415_cn0 (esn0, DP_CCSDS_415_SYM_TEST);
  const size_t n_in   = (size_t)(secs * g_fs);
  const size_t n_bits = (size_t)(secs * DP_CCSDS_415_SYM_TEST) + 400;
  uint8_t     *pay[SPEC_K], *bits[SPEC_K];
  uint32_t     st = trial_rng (seed);
  /* The emitters on the air (native/tests/dp_air_test.h): each the
     shipped synth sending its own payload with the 275-in-1,000 window,
     the front end's converter, a Doppler channel, the shipped noise. The
     payload runs through the data symbols only; `bits` is what each
     symbol carries, the truth the scorer reads. */
  const double     start = dp_s415_start_s (100u + seed);
  dp_air_emitter_t e[SPEC_K];
  for (int k = 0; k < SPEC_K; k++)
    {
      pay[k] = dp_xmalloc (n_bits);
      for (size_t i = 0; i < n_bits; i++)
        pay[k][i] = (uint8_t)(dp_uni (&st) < 0.5);
      e[k] = dp_s415_emitter (code, fc, spec_dop[k], 0.0, cn0,
                              start + spec_lag_chips[k] / chip, 100u + seed);
      e[k].bits   = pay[k];
      e[k].n_bits = n_bits;
      e[k].spc    = spec_spc;
    }
  dp_air_t air;
  DP_REQUIRE (
      dp_air_init (&air, e, SPEC_K, g_fs, cn0, 7919u + seed, SPEC_PUSH));
  for (int k = 0; k < SPEC_K; k++)
    {
      bits[k] = dp_xmalloc (n_bits);
      for (size_t i = 0; i < n_bits; i++)
        {
          const int b = dp_air_symbol_bit (&air, k, (long)i);
          bits[k][i]  = (uint8_t)(b > 0);
        }
    }
  dp_async_dsss_pool_state_t *p = dp_s415_pool (code, fc, SPEC_NRX, 2.0, 0);
  DP_REQUIRE (p);
  float complex *x    = dp_xmalloc (SPEC_PUSH * sizeof *x);
  const size_t   ocap = (size_t)(secs * DP_CCSDS_415_SYM_TEST) + 4096;
  float complex *tmp  = dp_xmalloc (ocap * sizeof *tmp);
  float complex *syms[SPEC_NRX];
  /* Each receiver's five lock flags, one a symbol of its current track,
     and where each flag's current run of ups began (SIZE_MAX: down). */
  unsigned char *fl[SPEC_NRX][DP_S415_N_FLAGS];
  size_t         run0[SPEC_NRX][DP_S415_N_FLAGS], done_at[SPEC_NRX];
  size_t         ns[SPEC_NRX], first_in[SPEC_NRX];
  const size_t score_syms = (size_t)(DP_S415_SCORE_S * DP_CCSDS_415_SYM_TEST);
  const size_t lock_in    = (size_t)(DP_CCSDS_415_LOCK_S * g_fs);
  for (int i = 0; i < SPEC_NRX; i++)
    {
      syms[i]     = dp_xmalloc (ocap * sizeof **syms);
      ns[i]       = 0;
      first_in[i] = SIZE_MAX;
      done_at[i]  = SIZE_MAX;
      for (int f = 0; f < DP_S415_N_FLAGS; f++)
        {
          fl[i][f]   = dp_xmalloc (ocap);
          run0[i][f] = SIZE_MAX;
        }
    }
  for (size_t pos = 0; pos + SPEC_PUSH <= n_in; pos += SPEC_PUSH)
    {
      /* The draw has said what it can: SPEC_K receivers have scored their
         stretch, or the allocation is over and no window is still
         filling. */
      size_t done = 0, filling = 0;
      for (int i = 0; i < SPEC_NRX; i++)
        {
          done += done_at[i] != SIZE_MAX && ns[i] >= done_at[i];
          filling += done_at[i] != SIZE_MAX && ns[i] < done_at[i];
        }
      if (done >= SPEC_K || (pos >= lock_in && !filling))
        break;
      DP_REQUIRE (dp_air_next (&air, x, SPEC_PUSH));
      (void)dp_async_dsss_pool_push (p, x, SPEC_PUSH);
      for (int i = 0; i < SPEC_NRX; i++)
        {
          const size_t got = dp_async_dsss_pool_symbols (p, i, tmp, ocap);
          if (dp_async_dsss_pool_status (p, i).state
              != DP_ASYNC_DSSS_RX_TRACKING)
            { /* only the CURRENT track's symbols */
              ns[i]       = 0;
              first_in[i] = SIZE_MAX;
              done_at[i]  = SIZE_MAX;
              for (int f = 0; f < DP_S415_N_FLAGS; f++)
                run0[i][f] = SIZE_MAX;
              continue;
            }
          if (got && first_in[i] == SIZE_MAX)
            first_in[i] = pos + SPEC_PUSH;
          if (ns[i] + got <= ocap)
            {
              unsigned char up[DP_S415_N_FLAGS];
              dp_s415_lock_flags (p->rx[i], up);
              memcpy (syms[i] + ns[i], tmp, got * sizeof *tmp);
              for (int f = 0; f < DP_S415_N_FLAGS; f++)
                {
                  memset (fl[i][f] + ns[i], up[f], got);
                  if (!up[f])
                    run0[i][f] = SIZE_MAX;
                  else if (run0[i][f] == SIZE_MAX && got)
                    run0[i][f] = ns[i];
                }
              ns[i] += got;
              if (done_at[i] == SIZE_MAX)
                {
                  size_t open = 0;
                  int    all  = 1;
                  for (int f = 0; f < DP_S415_N_FLAGS && all; f++)
                    {
                      all = run0[i][f] != SIZE_MAX
                            && ns[i] - run0[i][f] >= PI_SUSTAIN_SYMS;
                      if (all && run0[i][f] > open)
                        open = run0[i][f];
                    }
                  if (all)
                    done_at[i] = open + score_syms;
                }
            }
        }
    }
  int taken[SPEC_K] = { 0 };
  for (int i = 0; i < SPEC_NRX; i++)
    {
      const dp_async_dsss_receiver_status_t s
          = dp_async_dsss_pool_status (p, i);
      if (s.state != DP_ASYNC_DSSS_RX_TRACKING || ns[i] < 2000)
        continue;
      int k = -1;
      for (int j = 0; j < SPEC_K && k < 0; j++)
        if (!taken[j] && fabs (s.doppler_hz - spec_dop[j]) < 150.0)
          k = j;
      if (k < 0)
        continue;
      taken[k] = 1;
      out->held++;
      /* The window: all five flags sustained inside DP_CCSDS_415_LOCK_S of
         the signal (symbol j is about first_in / fs + j / symbol_rate
         in), scored DP_S415_SCORE_S from there; the meter aligns once,
         at its start. */
      const double  lim_s = (DP_CCSDS_415_LOCK_S - (double)first_in[i] / g_fs)
                            * DP_CCSDS_415_SYM_TEST;
      const int64_t at
          = lim_s < 0.0
                ? -1
                : dp_ber_lock_all ((const unsigned char *const *)fl[i],
                                   DP_S415_N_FLAGS, ns[i], PI_SUSTAIN_SYMS,
                                   0.9, (size_t)lim_s, NULL);
      if (at < 0)
        {
          out->unlocked++;
          continue;
        }
      const size_t settle = (size_t)at;
      const size_t hi
          = settle + score_syms < ns[i] ? settle + score_syms : ns[i];
      /* Truth from the bit emitter k was on when this receiver first
         emitted: the chain's delays are a few dozen symbols, inside the
         alignment's span. */
      long base = dp_air_truth (&air, k, first_in[i]).symbol - 60;
      if (base < 0)
        base = 0;
      const uint8_t  *truth   = bits[k] + base;
      const size_t    n_truth = n_bits - (size_t)base;
      const size_t    guard   = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
      dp_ber_marker_t mk, mk_end;
      if (settle + 2 * guard + 500 >= hi)
        {
          out->unaligned++;
          continue;
        }
      dp_ber_sync_t sy = dp_ber_align_at (syms[i], ns[i], truth, n_truth,
                                          settle + DP_BER_LAG_SPAN, 0,
                                          DP_BER_LAG_SPAN, 1, &mk, NULL);
      if (!sy.ok)
        {
          out->unaligned++;
          continue;
        }
      dp_ber_sync_t end
          = dp_ber_align_at (syms[i], ns[i], truth, n_truth, hi - guard, 0,
                             DP_BER_LAG_SPAN, -1, &mk_end, NULL);
      const int slip
          = !end.ok || end.lag != sy.lag || cos (end.phase - sy.phase) < 0.0;
      out->slipped += (size_t)slip;
      out->scored++;
      const long   e  = (long)(mk.t0 + mk.n) - sy.lag;
      const size_t lo = (e > 0 && (size_t)e > settle) ? (size_t)e : settle;
      dp_ber_score (&out->all, syms[i], lo, hi, truth, n_truth, &mk, &sy);
      if (!slip)
        dp_ber_score (&out->clean, syms[i], lo, hi, truth, n_truth, &mk, &sy);
    }
  for (int i = 0; i < SPEC_NRX; i++)
    {
      free (syms[i]);
      for (int f = 0; f < DP_S415_N_FLAGS; f++)
        free (fl[i][f]);
    }
  free (tmp);
  free (x);
  for (int k = 0; k < SPEC_K; k++)
    {
      free (bits[k]);
      free (pay[k]);
    }
  dp_air_free (&air);
  dp_async_dsss_pool_destroy (p);
  return 0;
}

static double
spec_loss (double esn0, unsigned long e, unsigned long n)
{
  return n ? esn0 - dp_ber_esn0_db_for_ser (2, (double)e / (double)n) : NAN;
}

/* The rows: each carrier and Es/N0. */
static int
spec_rows (const uint8_t *code, int check, int emit)
{
  static const double fcs[2]   = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double esn0s[2] = { 4.0, 7.0 };
  if (emit)
    printf ("# spec\nfc_ghz,esn0_db,draws,held,unlocked,scored,unaligned,"
            "slipped,clean_errors,clean_symbols,clean_ser,clean_ser_lo,"
            "clean_ser_hi,clean_loss_db,all_errors,all_symbols,all_ser\n");
  else
    printf ("spec: 415.1-B-1, 3 emitters, a pool of 4 at 11 MSa/s, %s; "
            "loss against the BPSK bound, C/N0 at the antenna (the front "
            "end keeps 0.917 of the chip power at 2.8 GHz, 0.946 at 2.2)\n",
            check ? "2.8 GHz, 7 dB, one draw" : "4 and 7 dB");
  for (int f = check ? 1 : 0; f < 2; f++)
    for (int e = check ? 1 : 0; e < 2; e++)
      {
        const int draws = check            ? 1
                          : esn0s[e] < 5.0 ? SPEC_TRIALS_FLOOR
                                           : SPEC_TRIALS_HI;
        spec_t    t     = { 0 };
        dp_ber_init (&t.all, 2, ULONG_MAX);
        dp_ber_init (&t.clean, 2, ULONG_MAX);
        for (int d = 1; d <= draws; d++)
          DP_REQUIRE (
              spec_draw (code, fcs[f], esn0s[e], (uint32_t)d, SPEC_S, &t)
              == 0);
        const dp_ber_ci_t ci
            = dp_ber_ci (t.clean.errors, t.clean.symbols, 0.95);
        const double loss
            = spec_loss (esn0s[e], t.clean.errors, t.clean.symbols);
        if (emit)
          printf ("%.1f,%.1f,%d,%zu,%zu,%zu,%zu,%zu,%lu,%lu,%.4e,%.4e,%.4e,"
                  "%.3f,%lu,%lu,%.4e\n",
                  fcs[f] / 1e9, esn0s[e], draws, t.held, t.unlocked, t.scored,
                  t.unaligned, t.slipped, t.clean.errors, t.clean.symbols,
                  t.clean.symbols ? (double)t.clean.errors / t.clean.symbols
                                  : NAN,
                  ci.lo, ci.hi, loss, t.all.errors, t.all.symbols,
                  t.all.symbols ? (double)t.all.errors / t.all.symbols : NAN);
        else
          printf ("  %.1f GHz %.0f dB held %zu/%d, not locked in %.0f s %zu, "
                  "unaligned at lock %zu, slipped %zu of "
                  "%zu, clean loss %.2f dB [%.2f, %.2f] (%lu / %lu), all "
                  "%.2f dB\n",
                  fcs[f] / 1e9, esn0s[e], t.held, SPEC_K * draws,
                  DP_CCSDS_415_LOCK_S, t.unlocked, t.unaligned, t.slipped,
                  t.scored, loss, esn0s[e] - dp_ber_esn0_db_for_ser (2, ci.lo),
                  esn0s[e] - dp_ber_esn0_db_for_ser (2, ci.hi), t.clean.errors,
                  t.clean.symbols,
                  spec_loss (esn0s[e], t.all.errors, t.all.symbols));
        if (check)
          {
            DP_CHECK_MSG (t.held == SPEC_K && t.scored == SPEC_K,
                          "at 7 dB every emitter is held, locked inside 20 s "
                          "and aligned at its lock");
            DP_CHECK_MSG (t.slipped == 0, "at 7 dB no receiver slips");
          }
        dp_ber_free (&t.all);
        dp_ber_free (&t.clean);
      }
  return 0;
}

/* A receiver whose first symbols are garbage reads so. The claim starts at
   the lock and the declaration, and the alignment may start later, so what
   lies between must be scored. The same burst twice, the second with a coin
   toss for the sign of its first SPOIL symbols: about half of those outside
   the marker are errors on top of the first run's.

   The claim is held on every burst tried. The case it is for, a spoiled
   start refused and a later position taken, depends on the burst's data: 8 of
   the bursts 7001 to 7016 show it, so the walk stops at the first, and TRIES
   bursts hold none 1 time in 1,000. */
static int
starts_bad_reads_bad (const uint8_t *code)
{
  enum
  {
    SPOIL = 500,
    /* The marker may lie on spoiled symbols and is never scored: this many
       of them are, at the least, and half are errors. */
    SCORED = SPOIL - DP_BER_SYNC_SYMS,
    SEED   = 7001,
    TRIES  = 10
  };
  for (uint32_t s = SEED; s < SEED + TRIES; s++)
    {
      dp_ber_t      acc;
      dp_ber_sync_t last;
      burst_t       good, bad;
      dp_ber_init (&acc, 2, ULONG_MAX);
      DP_REQUIRE (
          run_burst (code, DP_CCSDS_415_FC_HI, 7.0, 0.0, s, &acc, &good, &last)
          == 0);
      g_spoil = SPOIL;
      DP_REQUIRE (
          run_burst (code, DP_CCSDS_415_FC_HI, 7.0, 0.0, s, &acc, &bad, &last)
          == 0);
      g_spoil = 0;
      dp_ber_free (&acc);
      DP_REQUIRE_MSG (good.settled && bad.settled, "both runs align");
      /* 122 +/- 8 at the least; three quarters of it is four sigma under. */
      DP_CHECK_MSG (bad.errors >= good.errors + 3 * SCORED / 8,
                    "a start of garbage is scored, not skipped");
      if (bad.align_tries > 1)
        return 0;
    }
  DP_CHECK_MSG (0, "the premise: on some burst a spoiled start is refused, "
                   "and a later position aligns it");
  return 0;
}

/* The # burst columns of flag_drops(), in burst_t's order. */
#define DROP_COLS                                                             \
  "drops_sym,drops_code,drops_car,drops_demod,drops_sync,drops_any,"          \
  "down_sym,down_code,down_car,down_demod,down_sync,down_any"

/* A burst no receiver may track wrong: 2.2 GHz, 7 dB, 12 MSa/s, +11 Hz/s,
   seed 3011. A symbol edge cancels its first refine's first code period.
   Two faults met there. That period left the Dll hundreds of times too large
   (doppler#4044), so the fine estimate, right within 4 Hz, did not pass its
   check; and CarrierAcquisition's estimate was then handed over, 5,035 Hz
   off, and the burst never locked in 20 s (doppler#4006). With the level
   fixed the first seed passes, so this burst no longer shows that a failed
   check refuses the seed: the receiver's C tests hold that. It guards the
   level: the first seed is not refused, is handed over inside the reliable
   pull-in, and locks. */
static int
never_tracks_wrong (const uint8_t *code)
{
  const double  fc = DP_CCSDS_415_FC_LO, fs = g_fs;
  dp_ber_t      acc;
  dp_ber_sync_t last;
  burst_t       bu;
  dp_ber_init (&acc, 2, ULONG_MAX);
  g_fs = 12.0e6;
  DP_REQUIRE (run_burst (code, fc, 7.0, 11.0, 3011, &acc, &bu, &last) == 0);
  g_fs = fs;
  dp_ber_free (&acc);
  /* On stderr: with --emit stdout is the report's data. */
  fprintf (stderr,
           "  burst 3011: %lu seed(s) refused, track %.1f ms, hand-over "
           "%+.1f Hz off, %s\n",
           bu.refused, bu.t_track_ms, bu.handover_err_hz,
           bu.settled ? "locked" : "NOT LOCKED");
  DP_CHECK_MSG (bu.refused == 0, "burst 3011's good seed passes (#4044)");
  DP_CHECK_MSG (fabs (bu.handover_err_hz) <= PULLIN_RELIABLE_HZ (fc),
                "burst 3011 is handed over inside the pull-in (#4006)");
  DP_CHECK_MSG (bu.settled && !bu.slipped, "and locks (#4006)");
  return 0;
}

/* One burst's row of the # burst block. */
static void
burst_row (double fc, double es, uint32_t s, const burst_t *bu)
{
  printf ("%.1f,%.1f,%u,%.1f,%.1f,%.2f,%.1f,%zu,%zu,%zu,%zu,%d,%d,%d,"
          "%ld,%.4f,%lu,%lu,%d,%d,%d,%ld,%d,%d,%d,%d,%d",
          fc / 1e9, es, s, bu->carrier_hz, bu->rate_hz_s, bu->t_track_ms,
          bu->handover_err_hz, bu->n_out, bu->lock_at, bu->lo, bu->hi,
          bu->settled, bu->slipped, bu->slip_kind, bu->lag, bu->lock_frac,
          bu->errors, bu->scored, bu->lock20, bu->unaligned_lock,
          bu->early_lock, bu->decl_sym, bu->scored_from_decl, bu->undeclared,
          bu->inverted, bu->align_tries, bu->end_tries);
  for (int k = 0; k <= DP_S415_N_FLAGS; k++)
    printf (",%ld", bu->drops[k]);
  for (int k = 0; k <= DP_S415_N_FLAGS; k++)
    printf (",%ld", bu->down[k]);
  printf (",%u,%u,%u\n", bu->let_go, bu->locked_let_go, bu->off_locked);
}

/* The regression pin for #3629: a burst that locks inverted and declares its
   polarity well after its lock. A window aligned from the lock counts every
   symbol after the declaration wrong; aligned from the declaration it reads
   the transmitted sense and does not slip.

   With all five flags the window opens after the declaration, on every one of
   the 342 bursts tried on 2026-12-24, because the timing flag is slow. A
   caller who keeps symbols from the symbol lock on still meets the case, so
   the pin opens its window there (g_no_timing). Every other scored window
   opens where all five flags are up.

   Which burst shows it moves with the refine's dwell, the drawn start and the
   lock's own rule, so none is named: the bursts at 2.2 GHz and 7 dB are tried
   in order from seed 1, screened as far as their declaration, and the first is
   taken. At 1 in 50, PIN_TRIES bursts hold none 1 time in 1,000: 0.98^342. */
#define PIN_TRIES 342u

static int
declares_after_lock (const uint8_t *code)
{
  for (uint32_t s = 1; s <= PIN_TRIES; s++)
    {
      dp_ber_t      acc;
      dp_ber_sync_t last;
      burst_t       bu;
      dp_ber_init (&acc, 2, DP_BER_TARGET_ERRORS);
      g_no_timing = 1;
      g_screen    = 1;
      int rc   = run_burst (code, DP_CCSDS_415_FC_LO, 7.0, 0.0, s, &acc, &bu,
                            &last);
      g_screen = 0;
      if (rc == 0 && bu.screened)
        rc = run_burst (code, DP_CCSDS_415_FC_LO, 7.0, 0.0, s, &acc, &bu,
                        &last);
      g_no_timing = 0;
      dp_ber_free (&acc);
      DP_REQUIRE (rc == 0);
      /* The screen reads the receiver's own polarity; the case itself is
         read against the truth, so the pin cannot go empty in silence. */
      if (!bu.screened || !bu.lock_inverted
          || bu.decl_sym < (long)(bu.lock_at + PIN_APART))
        continue;
      /* stderr: stdout is the --emit blocks, and nothing before them */
      fprintf (stderr,
               "  burst %u, 2.2 GHz, 7 dB: lock at symbol %zu, inverted until "
               "its declaration at %ld (#3629)\n",
               s, bu.lock_at, bu.decl_sym);
      DP_CHECK_MSG (bu.scored_from_decl && bu.settled && !bu.inverted
                        && !bu.slipped,
                    "a burst that locks inverted, read from its declaration, "
                    "reads the transmitted sense to its end (#3629)");
      return 0;
    }
  DP_CHECK_MSG (0, "no burst of PIN_TRIES locks inverted and declares well "
                   "after its lock: the pin has nothing to pin (#3629)");
  return 0;
}

/* An option's value, the whole of it: "4e3" is not the count 4, and "nan"
   compares equal to every point. 0 when it is refused. */
static int
arg_count (const char *s, unsigned long *v)
{
  char *end;
  errno = 0;
  *v    = strtoul (s, &end, 10);
  return isdigit ((unsigned char)s[0]) && *end == '\0' && errno == 0 && *v > 0;
}

static int
arg_real (const char *s, double *v)
{
  char *end;
  *v = strtod (s, &end);
  return end != s && *end == '\0' && isfinite (*v);
}

/* --starts N at --point's cell: a row a start. The rate is the link's most, up
   and down in turn; without pre-compensation it is drawn over the span. */
static int
starts_rows (const uint8_t *code, double fc, double es, double rate,
             unsigned long n, unsigned long shard, unsigned long shards)
{
  printf ("# starts\nfc_ghz,esn0_db,raw,seed,carrier_hz,rate_hz_s,t_track_ms,"
          "let_go,locked_let_go,lock_at,decl,car_up,demod_up,known_drops,"
          "signs,again,whole,aligned,lost,inv_first,inv_last,inv_locked\n");
  for (unsigned long k = shard; k < n; k += shards)
    {
      const uint32_t s  = 200000u + (uint32_t)k;
      uint32_t       st = trial_rng (s ^ 0x5a5a5a5au);
      double         r  = burst_rate (fc, s);
      if (!isnan (rate))
        r = s & 1u ? rate : -rate;
      else if (g_raw)
        r *= dp_uni (&st);
      start_t o;
      DP_REQUIRE (run_start (code, fc, es, r, s, &o) == 0);
      printf ("%.1f,%.1f,%d,%u,%.1f,%.1f,%.2f,%u,%u,%ld,%ld,%ld,%ld,%u,%ld,"
              "%ld,%ld,%d,%d,%ld,%ld,%ld\n",
              fc / 1e9, es, g_raw, s, o.carrier_hz, o.rate_hz_s, o.t_track_ms,
              o.let_go, o.locked_let_go, o.lock_at, o.decl, o.car_up,
              o.demod_up, o.known_drops, o.signs, o.again, o.whole, o.aligned,
              o.lost, o.inv_first, o.inv_last, o.inv_locked);
    }
  return 0;
}

int
main (int argc, char **argv)
{
  int      check = 0, emit = 0, spec_only = 0;
  double   b_fc = 0.0, b_es = 0.0;
  double   b_rate = 0.0;
  uint32_t b_seed = 0;
  /* --errors, --point: the sweep's precision and one of its points. */
  unsigned long target = LOSS_ERRORS;
  double        p_fc = 0.0, p_es = 0.0;
  int           one = 0, sized = 0, other_fs = 0, rated = 0;
  unsigned long starts = 0, shard = 0, shards = 1;
  for (int i = 1; i < argc; i++)
    {
      /* Every argument is one the tool takes, with all its values: an
         option dropped in silence runs a sweep nobody asked for. */
      static const struct
      {
        const char *name;
        int         values;
      } takes[]
          = { { "--check", 0 },     { "--emit", 0 },   { "--spec-only", 0 },
              { "--spc", 1 },       { "--errors", 1 }, { "--point", 2 },
              { "--tlm-trace", 1 }, { "--burst", 3 },  { "--rate", 1 },
              { "--fs", 1 },        { "--raw", 0 },    { "--starts", 1 },
              { "--shard", 2 } };
      int known = 0;
      for (size_t k = 0; k < sizeof takes / sizeof takes[0]; k++)
        known |= strcmp (argv[i], takes[k].name) == 0
                 && i + takes[k].values < argc;
      if (!known)
        {
          fprintf (stderr, "refused: %s: unknown, or a value is missing\n",
                   argv[i]);
          return 2;
        }
      check |= strcmp (argv[i], "--check") == 0;
      emit |= strcmp (argv[i], "--emit") == 0;
      spec_only |= strcmp (argv[i], "--spec-only") == 0;
      g_raw |= strcmp (argv[i], "--raw") == 0;
      if (strcmp (argv[i], "--spc") == 0)
        spec_spc = (unsigned)strtoul (argv[++i], NULL, 10);
      if (strcmp (argv[i], "--errors") == 0)
        {
          sized = 1;
          DP_REQUIRE (arg_count (argv[++i], &target));
        }
      if (strcmp (argv[i], "--point") == 0)
        {
          one = 1;
          DP_REQUIRE (arg_real (argv[i + 1], &p_fc)
                      && arg_real (argv[i + 2], &p_es));
          p_fc *= 1e9;
          i += 2;
        }
      if (strcmp (argv[i], "--fs") == 0)
        {
          other_fs = 1;
          DP_REQUIRE (arg_real (argv[++i], &g_fs) && g_fs > 0.0);
          g_fs *= 1e6;
        }
      if (strcmp (argv[i], "--rate") == 0)
        {
          rated = 1;
          DP_REQUIRE (arg_real (argv[++i], &b_rate));
        }
      if (strcmp (argv[i], "--starts") == 0)
        DP_REQUIRE (arg_count (argv[++i], &starts));
      if (strcmp (argv[i], "--shard") == 0)
        {
          DP_REQUIRE (arg_count (argv[i + 2], &shards));
          shard = strtoul (argv[i + 1], NULL, 10);
          DP_REQUIRE (shard < shards);
          i += 2;
        }
      if (strcmp (argv[i], "--tlm-trace") == 0)
        g_tlm_path = argv[++i];
      if (strcmp (argv[i], "--burst") == 0)
        {
          g_burst = 1;
          b_fc    = strtod (argv[++i], NULL) * 1e9;
          b_es    = strtod (argv[++i], NULL);
          b_seed  = (uint32_t)strtoul (argv[++i], NULL, 10);
        }
    }
  /* The regression point is what the report's limits are asserted on: its
     precision and its place are not options. Nor do the two mean anything
     to --burst or --spec-only, which run no sweep. */
  DP_REQUIRE (!(one || sized) || !(check || g_burst || spec_only));
  /* The regression point's seeds are pinned at the default rate, and the
     pool rows run there. */
  DP_REQUIRE (!(other_fs || g_raw || rated) || !(check || spec_only));
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  /* `--spec-only`: the 415.1 pool rows alone, for a comparison of the
     scene's front end that the other sections do not use. */
  if (spec_only)
    {
      DP_REQUIRE (spec_rows (code, check, emit) == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_ber --spec-only");
      DP_TEST_END ("validate_async_dsss_receiver_ber --spec-only");
    }
  if (starts)
    {
      DP_REQUIRE (one && !sized && !check && !g_burst);
      DP_REQUIRE (starts_rows (code, p_fc, p_es, rated ? b_rate : NAN, starts,
                               shard, shards)
                  == 0);
      DP_TEST_EMIT_END ("validate_async_dsss_receiver_ber --starts");
    }
  const double replica_db = replica_loss_db (code, DP_CCSDS_415_SF);
  DP_REQUIRE (!g_tlm_path || g_burst);
  if (rated && !g_burst)
    g_rate = b_rate;
  if (g_burst)
    {
      dp_ber_t      acc;
      dp_ber_sync_t last;
      burst_t       bu;
      dp_ber_init (&acc, 2, DP_BER_TARGET_ERRORS);
      DP_REQUIRE (
          run_burst (code, b_fc, b_es, b_rate, b_seed, &acc, &bu, &last) == 0);
      printf ("# lock_inverted %d\n", bu.lock_inverted);
      burst_row (b_fc, b_es, b_seed, &bu);
      dp_ber_free (&acc);
      return 0;
    }

  if (check)
    {
      DP_REQUIRE (declares_after_lock (code) == 0);
      flag_drops_counts ();
      DP_REQUIRE (starts_bad_reads_bad (code) == 0);
      DP_REQUIRE (never_tracks_wrong (code) == 0);
    }
  if (emit)
    printf (
        "# burst\nfc_ghz,esn0_db,seed,carrier_hz,rate_hz_s,t_track_ms,"
        "handover_err_hz,n_out,lock_at,lo,hi,settled,slipped,slip_kind,lag,"
        "lock_frac,errors,scored,lock20,unaligned_lock,early_lock,decl_sym,"
        "scored_from_decl,undeclared,inverted,align_tries,"
        "end_tries," DROP_COLS ",let_go,locked_let_go,off_locked\n");
  else
    printf ("AsyncDsssReceiver BER vs the BPSK bound at 415.1-B-1: "
            "Gold-%u, %.0f sym/s, %g MSa/s, %.1f s bursts, %lu errors on "
            "data symbols a point%s; the Dll replica's loss %.2f dB "
            "(rho^2/kappa)\n",
            DP_CCSDS_415_SF, DP_CCSDS_415_SYM_TEST, g_fs / 1e6, BURST_S,
            target, check ? " (the 7 dB point 200)" : "", replica_db);

  /* The capture's own part of the loss at each carrier: the Es/N0 applied
     is the source's, so no receiver gets it back. */
  double capture_db[N_FC];
  for (size_t f = 0; f < N_FC; f++)
    capture_db[f] = dp_s415_capture_loss_db (code, ber_fc[f], g_fs);

  dp_ber_report_t reps[N_PTS];
  size_t          n_bursts[N_PTS], n_unsettled[N_PTS], n_slipped[N_PTS];
  size_t          n_inside[N_PTS], n_handed[N_PTS], pt_f[N_PTS], pt_e[N_PTS];
  size_t          n_off[N_PTS];
  size_t          n_pts = 0;
  split_t         parts[N_PTS];
  for (size_t i = 0; i < (check ? N_CHECK : N_PTS); i++)
    {
      const size_t f  = check ? check_pts[i].f : i / N_ESN0;
      const size_t e  = check ? check_pts[i].e : i % N_ESN0;
      const double fc = ber_fc[f], es = ber_esn0[e];
      if (one && (fabs (fc - p_fc) > 1.0 || fabs (es - p_es) > 1e-9))
        continue;
      const size_t  q = n_pts++;
      dp_ber_t      acc;
      dp_ber_sync_t last;
      int           any = 0;
      size_t        lo = 0, hi = 0;
      pt_f[q] = f;
      pt_e[q] = e;
      dp_ber_init (&acc, 2, check ? check_pts[i].errors : target);
      n_bursts[q] = n_unsettled[q] = n_slipped[q] = n_inside[q] = 0;
      n_handed[q] = n_off[q] = 0;
      size_t n_undeclared = 0, n_inverted = 0;
      int    n_unaligned = 0;
      dp_ber_init (&parts[q].data, 2, check ? check_pts[i].errors : target);
      dp_ber_init (&parts[q].opening, 2, ULONG_MAX);
      g_split = &parts[q];
      for (uint32_t k = 1; !dp_ber_enough (&parts[q].data) && k <= MAX_BURSTS;
           k++)
        {
          const uint32_t s = SEEDS_PER_POINT * (uint32_t)(f * N_ESN0 + e) + k;
          burst_t        bu;
          DP_REQUIRE (
              run_burst (code, fc, es, burst_rate (fc, k), s, &acc, &bu, &last)
              == 0);
          n_bursts[q]++;
          n_unsettled[q] += !bu.settled;
          n_slipped[q] += (size_t)bu.slipped;
          n_off[q] += bu.off_locked;
          n_undeclared += (size_t)bu.undeclared;
          n_inverted += (size_t)bu.inverted;
          n_unaligned += bu.unaligned_lock;
          /* Unsettled though handed over inside the reliable pull-in --
             or with no hand-over at all (NaN fails the `>`). A burst that
             locked and was not aligned is counted on its own: the cause may
             be the receiver's symbols or the meter. */
          n_inside[q]
              += !bu.settled && !bu.unaligned_lock
                 && !(fabs (bu.handover_err_hz) > PULLIN_RELIABLE_HZ (fc));
          /* Handed over inside the reliable pull-in: the population the
             settle claim above is about (NaN, no hand-over, is not). */
          n_handed[q] += fabs (bu.handover_err_hz) <= PULLIN_RELIABLE_HZ (fc);
          if (bu.settled)
            {
              any = 1;
              lo  = bu.lo;
              hi  = bu.hi;
            }
          if (emit)
            burst_row (fc, es, s, &bu);
          else
            printf ("  %.1f GHz %4.1f dB seed %3u: carrier %+7.1f Hz, "
                    "track %7.1f ms, hand-over %+6.1f Hz off, lock at "
                    "%5zu, scored %5lu, errors %4lu%s%s%s\n",
                    fc / 1e9, es, s, bu.carrier_hz, bu.t_track_ms,
                    bu.handover_err_hz, bu.lock_at, bu.scored, bu.errors,
                    !bu.lock20          ? "  NOT LOCKED IN 20 S"
                    : bu.unaligned_lock ? "  UNALIGNED AT LOCK"
                                        : "",
                    bu.early_lock == 1 ? "  EARLY LOCK" : "",
                    bu.slipped ? "  SLIPPED" : "");
        }
      reps[q] = dp_ber_report (&acc, es, any ? &last : NULL, lo, hi, any,
                               DP_BER_CONF);
      dp_ber_free (&acc);
      g_split                  = NULL;
      const dp_ber_report_t *r = &reps[q];
      const loss_t           d = loss_of (&parts[q].data, es);
      const loss_t           o = loss_of (&parts[q].opening, es);
      if (!emit)
        {
          char label[48];
          snprintf (label, sizeof label, "BPSK %.1f GHz @%.1f dB", fc / 1e9,
                    es);
          dp_ber_print (label, r);
          printf ("    loss on data symbols %.2f dB (%.2f to %.2f; %lu "
                  "errors): the capture's %.2f, the receiver's %.2f (the "
                  "replica's %.2f); on the code-only opening's %.2f (%.2f to "
                  "%.2f); %zu of %zu bursts unsettled, %zu slipped\n",
                  d.db, d.lo, d.hi, parts[q].data.errors, capture_db[f],
                  d.db - capture_db[f], replica_db, o.db, o.lo, o.hi,
                  n_unsettled[q], n_bursts[q], n_slipped[q]);
        }
      /* The same assertions in --check and the sweep, at every point:
         the asserted rows of the comment at the top. */
      if (!r->ok)
        fprintf (stderr, "  %.1f GHz %.1f dB: %s\n", fc / 1e9, es, r->why);
      DP_CHECK_MSG (r->ok, "the error rate is a result: settled, aligned, "
                           "enough errors, and its cross-checks agree");
      DP_CHECK_MSG (dp_ber_enough (&parts[q].data),
                    "the data symbols hold the error target");
      DP_CHECK_MSG (r->ber.hi >= r->theory_ber && d.hi >= 0.0,
                    "the error rate is not below the BPSK bound, on every "
                    "symbol or on the data (its interval's upper limit "
                    "reaches the bound)");
      if (!check || check_pts[i].errors >= LOSS_ERRORS)
        DP_CHECK_MSG (d.hi <= LOSS_LIMIT_DB,
                      "on data symbols the receiver is within 1 dB of the "
                      "BPSK bound: the upper end of the loss's 99% interval "
                      "(or --errors is too few to show it)");
      else
        DP_CHECK_MSG (d.lo <= LOSS_LIMIT_DB,
                      "on data symbols the loss is not shown to pass 1 dB: "
                      "the lower end of its 99% interval");
      DP_CHECK_MSG (n_unaligned == 0,
                    "every burst that locked is aligned (else its symbols "
                    "do not match the truth, the window was too short, or "
                    "the meter missed; #3978)");
      DP_CHECK_MSG (n_inside[q] == 0,
                    "no burst handed over inside the carrier loop's "
                    "reliable pull-in fails to settle");
      /* A link works only with no slip and its end in sync (the
         owner's rule). The sweep prints the slip rate per cell, and a
         cell that slips is a gap in the report, not a verdict; the
         --check points hold it at 0. */
      if (check)
        DP_CHECK_MSG (n_slipped[q] == 0, "at a --check point no burst slips");
      /* The receiver resolves its own polarity, and the window is read
         from its declaration (#3629): every settled burst declared, and
         none declared the wrong sense. */
      DP_CHECK_MSG (n_undeclared == 0,
                    "every settled burst declared its polarity (#3629)");
      DP_CHECK_MSG (n_inverted == 0,
                    "from its declaration every settled burst reads the "
                    "transmitted sense (#3629)");
      /* Whatever the rate and the level: `locked` is never up on another
         carrier. */
      DP_CHECK_MSG (n_off[q] == 0, "`locked` is never up with the carrier a "
                                   "quarter of the symbol rate off");
      /* The settle claim's population: without it, a refine that hands
         every burst over outside the pull-in leaves n_inside at 0 and the
         claim green under the defect it exists for. At the regression
         point every burst is handed over inside (9 of 9 within 0.1 Hz,
         2026-11-28). */
      if (check)
        DP_CHECK_MSG (n_handed[q] == n_bursts[q],
                      "at a --check point every burst is handed over "
                      "inside the carrier loop's reliable pull-in");
    }

  /* The limit's failing case: the same receiver with LOSS_CONTROL_DB less
     signal than the score is told, at the 2.8 GHz floor point. Every burst
     must be a sound one, so that nothing but the missing signal raises the
     loss: it reads above the limit whole, and by LOSS_CONTROL_DB over the
     point's own loss, within the two intervals. */
  if (check)
    {
      const double  es = ber_esn0[0];
      const loss_t  at = loss_of (&parts[1].data, es);
      split_t       ctl;
      dp_ber_t      acc;
      dp_ber_sync_t last;
      int           sound = 1;
      DP_REQUIRE (pt_f[1] == 1 && pt_e[1] == 0);
      dp_ber_init (&acc, 2, ULONG_MAX);
      dp_ber_init (&ctl.data, 2, DP_BER_TARGET_ERRORS);
      dp_ber_init (&ctl.opening, 2, ULONG_MAX);
      g_split = &ctl;
      for (uint32_t s = 1; !dp_ber_enough (&ctl.data) && s <= MAX_BURSTS; s++)
        {
          burst_t bu;
          DP_REQUIRE (run_burst (code, DP_CCSDS_415_FC_HI,
                                 es - LOSS_CONTROL_DB,
                                 burst_rate (DP_CCSDS_415_FC_HI, s),
                                 CONTROL_SEED + s, &acc, &bu, &last)
                      == 0);
          sound &= bu.settled && !bu.slipped && !bu.inverted;
        }
      g_split        = NULL;
      const loss_t r = loss_of (&ctl.data, es);
      dp_ber_free (&acc);
      dp_ber_free (&ctl.data);
      dp_ber_free (&ctl.opening);
      if (!emit)
        printf ("  the limit's failing case, %.1f dB less signal: loss on "
                "data symbols %.2f dB (%.2f to %.2f)\n",
                LOSS_CONTROL_DB, r.db, r.lo, r.hi);
      DP_CHECK_MSG (sound, "the failing case's bursts settle, unslipped and "
                           "in the transmitted sense");
      DP_CHECK_MSG (r.lo > LOSS_LIMIT_DB,
                    "with 1 dB less signal the loss's whole interval is "
                    "above the limit: the limit can be missed");
      DP_CHECK_MSG (r.lo - at.hi <= LOSS_CONTROL_DB
                        && r.hi - at.lo >= LOSS_CONTROL_DB,
                    "and it reads 1 dB above the same point with the signal "
                    "whole, within the two intervals");
    }

  DP_REQUIRE (n_pts > 0); /* a --point that is none of the sweep's */
  if (emit)
    {
      /* evm_ideal_db: what the EVM meter (dp_ber_evm_db) reads on an ideal
         stream at this Es/N0, so the EVM's own loss is evm_db minus it.
         replica_loss_db: the Dll replica's rho^2/kappa, the part of the
         loss derived so far. capture_loss_db: the part the capture's band
         leaves out at fs_msps, before any receiver. unsettled_inside:
         unsettled bursts handed over inside pullin_hz, the reliable pull-in
         (must be 0); handed_inside: bursts handed over inside it, the
         population that claim is about. */
      printf (
          "# ber\nfc_ghz,esn0_db,bursts,unsettled,unsettled_inside,"
          "handed_inside,"
          "pullin_hz,slipped,slip_lo,slip_hi,symbols,errors,ber,ber_lo,ber_hi,"
          "conf,"
          "theory,loss_db,loss_lo_db,loss_hi_db,replica_loss_db,evm_db,"
          "evm_ideal_db,m2m4_db,m2m4_agree_db,ok,fs_msps,"
          "capture_loss_db\n");
      for (size_t q = 0; q < n_pts; q++)
        {
          const dp_ber_report_t *r  = &reps[q];
          const double           fc = ber_fc[pt_f[q]];
          const double           es = ber_esn0[pt_e[q]];
          /* The slip rate over the bursts that settled (a slip needs an
             alignment at the start), with its 95% Wilson interval
             (dp_stats_test.h; a proportion of bursts, not a rate of
             symbols): the BER beside it is over the bursts that did not
             slip, so this is the rate that conditional rate excludes. */
          double sl_lo = NAN, sl_hi = NAN;
          dp_wilson ((double)n_slipped[q],
                     (double)(n_bursts[q] - n_unsettled[q]), &sl_lo, &sl_hi);
          printf ("%.1f,%.1f,%zu,%zu,%zu,%zu,%.1f,%zu,%.4f,%.4f,%lu,%lu,%.4e,"
                  "%.4e,%.4e,%.2f,%.4e,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
                  "%.1f,%d,%g,%.3f\n",
                  fc / 1e9, es, n_bursts[q], n_unsettled[q], n_inside[q],
                  n_handed[q], PULLIN_RELIABLE_HZ (fc), n_slipped[q], sl_lo,
                  sl_hi, r->ber.symbols, r->ber.errors, r->ber.p_hat,
                  r->ber.lo, r->ber.hi, r->ber.conf, r->theory_ber, r->loss_db,
                  loss_at (es, r->ser.lo), loss_at (es, r->ser.hi), replica_db,
                  r->evm_db, dp_ber_evm_ideal_db (es), r->m2m4_db,
                  DP_BER_M2M4_AGREE_DB, r->ok, g_fs / 1e6,
                  capture_db[pt_f[q]]);
        }
    }
  if (emit)
    {
      /* The same symbols by kind. The losses are at dp_ber_ci()'s interval,
         at DP_BER_CONF; `data` is the one the limit is held on. */
      printf ("# split\nfc_ghz,esn0_db,fs_msps,kind,symbols,errors,ser,"
              "loss_db,loss_lo_db,loss_hi_db\n");
      for (size_t q = 0; q < n_pts; q++)
        for (int w = 0; w < 2; w++)
          {
            const dp_ber_t *b  = w ? &parts[q].opening : &parts[q].data;
            const double    es = ber_esn0[pt_e[q]];
            const loss_t    l  = loss_of (b, es);
            printf ("%.1f,%.1f,%g,%s,%lu,%lu,%.4e,%.3f,%.3f,%.3f\n",
                    ber_fc[pt_f[q]] / 1e9, es, g_fs / 1e6,
                    w ? "opening" : "data", b->symbols, b->errors,
                    (double)b->errors / (double)b->symbols, l.db, l.lo, l.hi);
          }
    }
  for (size_t q = 0; q < n_pts; q++)
    {
      dp_ber_free (&parts[q].data);
      dp_ber_free (&parts[q].opening);
    }
  if (!one && !other_fs && !g_raw && !rated)
    DP_REQUIRE (spec_rows (code, check, emit) == 0);
  if (emit)
    DP_TEST_EMIT_END ("validate_async_dsss_receiver_ber");
  DP_TEST_END ("validate_async_dsss_receiver_ber");
}
