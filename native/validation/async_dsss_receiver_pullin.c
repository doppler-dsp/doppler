/**
 * @file async_dsss_receiver_pullin.c
 * @brief From the hand-over to a link that holds: the AsyncDsssReceiver at
 *        the 415.1-B-1 point, the use case's whole grid.
 *
 * The use case (docs/design/async-dsss-receiver.md §1): 3,000 symbols a
 * second at 4 dB Es/N0 and up, a 1023-chip Gold code at the carrier times
 * 31/21216 chips a second, received at 11 MSa/s -- deliberately not a
 * multiple of the chip rate (3.42 samples a chip at 2.2 GHz, 2.69 at
 * 2.8) -- with a 275-symbol code-only window opening every 1,000-symbol
 * frame, a carrier anywhere in +/-1,500 Hz and a Doppler rate up to 400
 * Hz/s. A link works when, once its lock flags are sustained, they never
 * change again over the data: a user of the flag acts on every change.
 *
 * Stimulus: the use-case scene, native/tests/dp_air_test.h -- the shipped
 * synth sending this harness's payload with the window, the front end's
 * fixed-ratio converter to 11 MSa/s (or --fs), a DopplerChannel at the
 * carrier, the shipped awgn. The C/N0 is at the antenna: at 11 MSa/s the
 * front end keeps 0.946 of a
 * rectangular chip's power at 2.2 GHz and 0.917 at 2.8 (0.24 and 0.38 dB),
 * and every loss below includes it. Each draw draws its own frame start
 * (0 to 999 symbols), carrier (+/-1,500 Hz at time 0), data and noise; a
 * ramp row runs at +400 Hz/s on odd seeds and -400 on even ones.
 *
 * Receiver: one standalone AsyncDsssReceiver at the specification's
 * configuration (pfa 1e-3, the search +/-1,500 Hz at 400 Hz/s through the
 * window, the refine on, its design C/N0 the true one), fed 4,096-sample
 * blocks. Per block it records its three flags: tracking, code lock
 * (get_code_locked()) and symbol lock (get_symbol_locked()), the flag its
 * users act on.
 *
 * Per draw, against the scene's truth (dp_air_truth()):
 *   - the hand-over: the Doppler the live chain was built from minus the
 *     channel's own offset at the hand-over sample, and which estimate the
 *     refine took (get_handover_source());
 *   - sustained lock, per flag: dp_ber_lock_symbol() over the blocks (200
 *     in a row up, 90% of the rest), in seconds from the start;
 *   - transitions after it, per flag, over DATA blocks only
 *     (dp_ber_lock_transitions(), looking where the truth puts the block's
 *     middle in a data symbol), and the first one's time;
 *   - a false lock: tracking at the end with the carrier a quarter of the
 *     symbol rate or more from the truth (the M-PSK ambiguity sits at half);
 *   - the error rate through dp_ber_test.h: aligned on a marker of the
 *     payload placed by dp_ber_marker_place(), checked for a slip at the
 *     end, scored from the settled point; EVM and the M2M4 SNR from
 *     dp_sym_test.h over the same window. The marker's sync takes the
 *     stream's sense there, either one, and every scored symbol is read
 *     under it. With the code-only reference on (the 415 view's default),
 *     the receiver flips its outputs at its first polarity declaration, so
 *     the marker is placed from the later of the lock and the declaration
 *     (rx_note_declaration(), the payload trial's rule too); placed before
 *     it, a correct stream read as inverted after it (#3602). From the
 *     declaration the sync must read the transmitted bits' own sense
 *     (`inverted` otherwise), and a draw that never declares fails
 *     (`undeclared`); with the reference off the lock is the reference.
 *     `# decl` prints, a cell, the declaration less the lock, median and
 *     worst: symbols delivered locked in an unresolved sense, not
 *     asserted.
 * A draw WORKS when both flags are sustained, neither changes after, and
 * it is not a false lock.
 *
 * Per cell (carrier x Es/N0 x dynamics): works, acquired
 * and false locks with Wilson 95% intervals; time to sustained symbol lock
 * as median, 90th percentile and worst; the pooled error rate of the
 * aligned, unslipped draws with its interval and the loss against the BPSK
 * bound it implies. The full grid is 2 x 4 x 2 = 16 cells, DRAWS draws
 * of DRAW_S each (`--draws`, `--secs`, `--shard i/n` split it across
 * processes for the record's run; `make validate-c` runs it whole).
 *
 * What is asserted. In every cell, 415.1-B-1
 * §7.4.1's acquisition requirement: PN lock -- the receiver's code lock --
 * within PI_ACQ_S of arrival at probability PI_ACQ_P. The sweep
 * DEMONSTRATES it: the cell's Wilson 95% lower limit at or above PI_ACQ_P,
 * over PI_DRAWS draws; a cell that cannot is a gap for the record, with
 * its issue. --check, one draw a cell, can only fail to refute it (the
 * upper limit there), and says it is a regression check that cannot
 * demonstrate the claim; so does a sharded run, whose cells are partial.
 * And, the same in the sweep and in --check,
 * where the contract claims a working link -- 10 dB, static, the receiver as
 * built -- every draw works, aligns and does not slip, and its error rate's
 * 95% upper limit is under the bound's 3 dB lower (a margin, not a derived
 * limit). The 4 and 5 dB cells, the use case's own floor, are printed with
 * their intervals and not claimed: they do not meet the zero-transition
 * criterion today. The payload outlasts every run. --check: 2.8 GHz (2.69
 * samples a chip), 10 dB, static, one 20 s draw.
 *
 * Telemetry: `--telemetry DIR --draw FC_GHZ,ESN0,RATE,SEED [--from S
 * --to S]` runs that one draw (its row as the sweep prints it) and captures
 * the receiver's own probes over the window, with the scene's truth beside
 * them once a block, and the loops' errors against it: the eight truth.*
 * and err.* probes of dp_truth_test.h, which states what each is and the
 * code error's half-sample convention. The five lock rules
 * the flags were decided by go to <stem>.rules.csv beside it.
 *
 * Three more capture probes make a slip readable, each from what the
 * harness already holds:
 *   - rx.code.hyp: the code loop's chosen look -- the symbol aid's
 *     hypothesis (dp_dll_state_t::aid_best) once a block;
 *   - err.sym_lag: the symbols' lag against the payload, re-detected with
 *     dp_ber_sync() every PI_LV_RESYNC symbols near the newest, less the
 *     lag found at PI_LV_START symbols (0 aligned, +-1 a symbol slip);
 *   - err.count: the running count of symbol errors against the payload
 *     from that first alignment (dp_ber_score() on each block's new
 *     symbols), so a slip shows as the slope changing.
 *
 * `--spc N` renders the scene at N samples a chip (2: the front end
 * interpolates, and the held chips' images pass its transition band) for
 * the comparison with the default 4. `--bn-carrier BN` tracks with the
 * pre-despread carrier loop at noise bandwidth BN per code period in
 * place of the receiver's own (dp_async_dsss_receiver_carrier_bn() at the
 * C/N0 it is built at): the bandwidth is set through
 * dp_carrier_nda_set_bn() on each entry into tracking (zeta and the
 * integrator kept), and each row records the bandwidth it ran at (bn_car).
 * `--bn-carrier rule` holds every cell at the floor's bandwidth, the
 * receiver's own derivation at the 4 dB floor's C/N0 (pi_bn_rule()), where
 * a receiver built at a cell's C/N0 above the floor takes a wider one.
 * The order-3 arms (`--loop-order 3`, `--acq`, `--seed-rate`) were
 * retired when the receiver's carrier loop became carrier_nda, which is
 * second order.
 *
 * The C12 controls (docs/design/async-dsss-receiver-measurements.md §4.11 (as
 * planned)):
 * `--no-emitter` renders the emitter 400 dB under the noise, the scene's
 * noise alone with its truth still defined, and asserts that no flag
 * sustains on a draw; `--expect-broken` asserts that a draw does not work,
 * for the carrier loop opened through `--bn-carrier` at a bandwidth that
 * cannot follow a hand-over. Each prints its verdict a draw on stderr, and
 * the cell's own claims are not asserted on a control's draws.
 *
 * `--design` prints only the design sections, which --emit also prints.
 * `# design` is, per carrier and level, the second-order loop the rule and
 * the run's bandwidth ask for, read through the shipped exact functions
 * (dp_state_filter_loop_bandwidth / _steady_error, with
 * dp_loop_filter_init's gains): the detector's
 * slope at that level (a Monte Carlo of the error the receiver forms, on
 * the shipped awgn), the delivered bandwidth at that slope and at the
 * delays the lag instrument measured, two loop SNRs (reported, not
 * designed to), and the ramp's lag. `lsnr_rule_db` is `rho / (2 bn)`: the
 * rule's form without its squaring loss, so it reads 10 log10(1/S_L) above
 * the rule's 20 dB at the floor (20.8 against 20.0 at 2.2 GHz). `lsnr_sq_db`
 * is `k^2 rho S_L / (4 bn_delivered)`: 1 / the variance of the doubled
 * phase 2 phi, the process an M = 2 loop tracks, which is four times the
 * phase's. It is the rule's form less 3 dB, with the measured slope k and
 * the delivered bandwidth referred. The rule's 20 dB is a phase variance of
 * 1/200 rad^2; `# carrier_lock`'s phase_var_meas is the measured one. Before
 * it, `# pass` (the use case's dynamics) and `# search` (the acquisition's
 * dwell); after it,
 * `# carrier_lock`: the carrier lock's count at the floor (34 at 2.2 GHz,
 * 43 at 2.8 GHz at 4 segments, pinned) and, read off carrier_nda built
 * from the receiver's own loop and closed with one update of transport
 * delay, the false-alarm rate on noise against
 * DP_ASYNC_DSSS_RX_CAR_LOCK_PFA (asserted on one 2,000,000-block noise read
 * a carrier, at an interval a right rate leaves once in a million runs, and
 * tight enough to refuse a rate 1.3 times off, `# carrier_lock_pfa`) and the
 * miss rate at the floor against 1 - DP_ASYNC_DSSS_RX_CAR_LOCK_PD, at the
 * count and, printed, at one fewer; `# carrier_lock_segments`: the
 * count at every segment count tried, with its delay.
 *
 * `--lock-counts` prints only `# lock_counts`: how often the locks decide and
 * the verify counts create() gives them, for the code, carrier and timing
 * locks, at the 415.1-B-1 floor and on six generic designs.
 *
 * `--refine` prints only `# refine` (pi_refine_rows()): whether the refine
 * may leave the Doppler rate out of its estimate, at three designs above the
 * floor and two controls, by the budget the third-order receiver of #982 is to
 * meet, and, over `--draws` draws, the starts lost and the hand-over's error
 * (doppler#4130). `--check` reads the budget at the five without a draw.
 * `--refine-scan` prints the budget over designs and rates, `# refine_scan`,
 * with no draw.
 *
 * `--windows W` prints, a draw, the symbol errors in each of the first
 * PI_WINDOWS_N windows of W symbols from the hand-over (`# windows`): the
 * first symbol of the tracking generation the draw ends on, read at the
 * end of its first block, so up to one block (about 1.1 symbols) late.
 * They are scored under the alignment the scoring found. The pooled error
 * rate starts at the alignment marker past the declared lock (all five
 * flags sustained), hundreds of symbols after the hand-over, so a
 * demodulator still pulling in its timing over its first few hundred
 * symbols is outside it; this is where that transient is read. The row
 * also gives the declared lock's symbol (`lock_sym`) and the hand-over's
 * (`h0`). It is how the corrected rectangle bank's longer timing pull-in
 * was found and measured (doppler#3364): at 2.2 GHz, 10 dB, the errors
 * per 25 symbols from the lock fall to zero after about 200 symbols on
 * the coverage-weighted arms and after about 50 on the sampled ones (the
 * sampled arms are main's rc_tap_w before #3362, a one-line swap).
 *
 * Usage:  validate_async_dsss_receiver_pullin [--check] [--emit]
 *             [--draws N] [--secs S] [--shard i/n] [--spc N]
 *             [--fs MSPS]  (the capture's sample rate, 11 unless given;
 *                           refused with --check, whose draws are pinned
 *                           at 11, as validate_async_dsss_receiver_ber's)
 *             [--bn-carrier BN|rule]
 *             [--design] [--refine | --refine-scan] [--windows W]
 *             [--fc GHZ] [--esn0 DB] [--rate HZ_S]   (a slice of the grid)
 *             [--no-emitter | --expect-broken [--carrier-null]]
 *                                                  (the C12 controls)
 *             [--fine-k1]  (the fine hand-over's control: whole-period
 *                           sums, predicted one image off past 1/(4T))
 *             [--telemetry DIR --draw FC,ESN0,RATE,SEED [--from S]
 *              [--to S]]
 */
#include "async_dsss_receiver_common.h"
#include "carrier_edge.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/ber/ber_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "doppler/loop_filter/loop_filter_core.h"
#include "doppler/state_filter/state_filter_core.h"
#include "doppler/timing/timing_core.h"
#include "dp_air_test.h"
#include "dp_ber_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_stats_test.h"
#include "dp_sym_test.h"
#include "dp_test.h"
#include "dp_truth_test.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI_PUSH 4096u
/* The capture rate, --fs: the point's default unless given. */
static double pi_fs = DP_CCSDS_415_FS;
/* A window in seconds as feed blocks, so it is one length of signal at every
   rate. */
#define PI_BLOCKS(s) ((size_t)llround ((s) * pi_fs / PI_PUSH))
/* How long a flag stays up to count as sustained: 200 blocks at 11 MSa/s. */
#define PI_SUSTAIN PI_BLOCKS (200.0 * PI_PUSH / DP_CCSDS_415_FS)
/* The pull-in's test (t_pull_s): the carrier's frequency error against the
   truth inside this fraction of the loop's own pull-in bound
   (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ at its bandwidth), half of it. */
#define PI_PULL_FRAC 0.5
/* Draws a cell in the sweep: 60, the count the floor brief's paired-seed
   run makes, and the least at which 415.1-B-1 §7.4.1 can be DEMONSTRATED
   with one miss allowed -- 59 of 60 reads a Wilson 95% lower limit of
   0.911, 58 of 60 reads 0.886 (check_acq()). */
#define PI_DRAWS 60u
#define PI_DRAW_S 60.0
#define PI_CHECK_S 20.0
#define PI_MARGIN_DB 3.0
/* 415.1-B-1 §7.4.1, the acquisition requirement: short-code PN lock (the
   receiver's code lock, get_code_locked()) with probability at least
   PI_ACQ_P within PI_ACQ_S of arrival, the signal within +/-1,500 Hz. */
#define PI_ACQ_S DP_CCSDS_415_LOCK_S
#define PI_ACQ_P 0.9
#define PI_MAX_CELL 64u
/* The excursion levels a change's second before is read against, deg of
   carrier phase: short of the fold, where a fast excursion already costs
   the demodulator cos(phi) of the symbol's amplitude. */
static const double PI_EXC_DEG[3] = { 30.0, 45.0, 60.0 };
/* The --check ramp draw: long enough that the hand-over's Doppler, frozen,
   is past the false-lock limit (a quarter of the symbol rate, 750 Hz) at
   400 Hz/s with margin, so the test can tell the live carrier from it. */
#define PI_RAMP_CHECK_S 3.0
/* The #3134 pin (--check): the seed whose code lock changes earliest in
   the 60-draw slice, and a draw that covers that change. */
#define PI_CL_SEED 5u
#define PI_CL_CHECK_S 2.0

typedef struct
{
  double fc, esn0, rate;
  double f0;
  size_t frame_off;
  double ho_err_hz;
  int    ho_src;
  /* The fine hand-over's estimate at the refine's decision, whether or
     not its check passed: its error against the truth at the hand-over
     sample (Hz), its snr_db and its sums. NAN / 0 where it did not run. */
  double fine_err_hz, fine_snr_db;
  size_t fine_n;
  /* How close acquisition brings the receiver before any loop sees it,
     against the channel's truth: the search's own seed at the sample the
     chain is built from (its Doppler, its code phase in chips, the
     dwell-start convention of rx.phase.code), the code loop's starting
     error at the first block after the hand-over (within a block, 0.37
     ms, of it), and the hand-over's age: the refine's span from the seed
     to the hand-over, over which a ramp moves the truth by rate x age. */
  double seed_err_hz, seed_code_chip, seed_t_s;
  double ho_code_chip, ho_age_s;
  /* What they are read against, from the objects: the search's Doppler
     row (dp_correlator_get_doppler_res_hz()) and half a search sample in
     chips; the carrier loop's unambiguous range 1/(4T) (its squared
     detector over one code period) and its pull-in
     (DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ); the code discriminator's half
     spacing. */
  double base_row_hz, base_half_sample_chip, base_unamb_hz, base_pullin_hz;
  double base_half_spacing_chip;
  double bn_car;  /* the carrier loop's bandwidth the draw tracked with */
  size_t code_nl; /* the code lock's look count it ran with */
  size_t win_n, win_natural; /* settled blocks; of them, the look-back
                                kept the natural (whole-epoch) window */
  double t_track_s, t_sym_s, t_code_s; /* NAN: never */
  /* Changes over the data after the flag sustained; -1: it never did, so
     a never-sustained flag is never read as a clean one
     (async-dsss-receiver-measurements.md §4.11 C1). */
  int64_t sym_tog, code_tog;
  /* The other three lock indicators the receiver exposes (owner: no lock
     indicator toggles in the data once acquired; it names no subset):
     the carrier loop's (carrier_nda), the demodulator's carrier lock and its
     timing sync's. Each: changes over the data after its own sustained
     lock, its last change (NAN: none) and whether it is up at the end. */
  int64_t car_tog, dem_tog, syn_tog; /* -1: never sustained */
  double  car_last_s, dem_last_s, syn_last_s;
  int     car_up_end, dem_up_end, syn_up_end;
  double  sym_tog1_s, code_tog1_s; /* NAN: none */
  double  end_resid_hz;
  /* The pull-in (async-dsss-receiver-measurements.md §4.11 (as planned), the
     run at the rule's bandwidth): when the carrier flag was first sustained
     (NAN: never), and whether the loop pulled in, read against the truth:
     tracking at the end with the live carrier inside the loop's own pull-in
     bound (base_pullin_hz), the bound a loop outside capture never falls
     inside. */
  double t_car_s;
  int    pulled_in;
  /* When the carrier loop brought its frequency error, against the truth,
     inside PI_PULL_FRAC of its own pull-in bound and held it there
     (dp_ber_lock_symbol()'s rule on the per-block test: 200 blocks in a
     row and 90% of the rest), in seconds from the draw's start; NAN:
     never. t_car_s is the lock flag's; this is the truth's. */
  double t_pull_s;
  /* The demodulator's carrier and sync flags' sustained times (NAN: never),
     beside t_sym_s, t_code_s and t_car_s, so each of the five flags has
     its own "never sustained" (async-dsss-receiver-measurements.md §4.11 C1).
   */
  double t_demod_s, t_sync_s;
  double end_stale_hz; /* the hand-over's Doppler against the end's
                          truth: what end_resid_hz would read if it
                          took get_doppler_hz() (the --check margin) */
  int false_lock, aligned, slipped, end_unsynced, works, data_ended;
  /* The polarity rule the draw was scored under (#3602): with the
     code-only reference on (ref_on), from the receiver's declaration
     (scored_from_decl), the first output from which
     dp_async_dsss_receiver_get_polarity_known() reads 1 (decl_sym, at
     t_decl_s, the end of the call it was read after); with it off, or on
     and never declared (undeclared), from the lock. inverted: scored from
     the declaration, the start's sync reads the symbols against the
     transmitted bits' own sense inverted -- the declared polarity is
     wrong. */
  int    ref_on, scored_from_decl, undeclared, inverted;
  size_t decl_sym;
  double t_decl_s;
  /* The error-rate window (async-dsss-receiver.md, "The error-rate
     window"): it opens at the latest of the five flags' sustained times,
     t_lock_s (NAN: one never sustained, or not inside DP_CCSDS_415_LOCK_S of
     arrival, lock20 0); the meter aligns once there, and a failure is
     its own verdict, unaligned_lock. The analytic budget is a check on the
     draws whose hand-over is inside the loop's worst-start edge (edge_hz,
     carrier_edge.h): early_lock 1 when the window opened before the
     hand-over plus the budget (budget_s), a flag that declared before its
     loops settled; -1 outside the edge, where the budget predicts
     nothing. */
  double        t_lock_s, edge_hz, budget_s;
  int           lock20, unaligned_lock, early_lock;
  unsigned long errors, scored;
  double        evm_db, m2m4_db;
  /* The carrier loop's stress against the truth (degrees of carrier
     phase; the detector's period is 180, its fold +/-90), and the code
     loop's (chips): steady from 1 s after the hand-over over the blocks on
     the emitter's code (within half a chip), the transient over the first
     0.5 s, with the design's baselines beside them. */
  double car_mean_deg, car_sd_deg, code_mean_chip, code_sd_chip;
  size_t car_slips, ho_slips; /* steps past the fold: steady, transient */
  /* The slip split, against the declared lock (t_lock_s), on the emitter's
     code: fold crossings from the hand-over to the declared lock, and
     after it; net_rev_post, the signed sum of the crossings after it (+1
     each forward through the fold, -1 back), whose magnitude is the pi
     reversals the stream ends with, a crossing undone by one the other way
     counting none; post_s, the seconds of on-code tracking after the
     declared lock they are counted over (the mean time between crossings
     is post_s / slips_post). NaN / 0 without a declared lock. */
  size_t slips_pre, slips_post;
  long   net_pre; /* slips_pre with their signs: the lock points moved */
  long   net_rev_post;
  double post_s;
  double cross_win_frac;  /* of the settled blocks on the emitter, the share
                             whose second before holds a fold crossing */
  double exc_win_frac[3]; /* and the share whose second before holds a
                             carrier error past each of PI_EXC_DEG */
  double lock_mem_s;      /* the symbol-lock statistic's memory: its
                             block, read from the receiver */
  double exc_mem_frac[3]; /* the share whose lock_mem_s before holds a
                             carrier error past each of PI_EXC_DEG */
  double coast_mem_frac;  /* the share whose lock_mem_s before holds a
                             coasting block: the rate a change's coast_mem
                             is read against */
  double off_code_frac;   /* of the tracking blocks from 1 s after the
                             hand-over, the share more than half a chip off
                             the emitter's code */
  double ho_peak_deg;     /* the largest error over the hand-over's 0.5 s */
  double steady_peak_deg; /* and over 0.5 s from 1 s after: the jitter's
                             own peak, what the hand-over's is read against */
  double base_lag_deg, base_sd_deg, base_ho_deg;
} draw_t;

/* What the report draws, accumulated in C over a cell's draws: each lock
   decision's statistic (tracking, data blocks, from 1 s after the
   hand-over), each search or refine test's statistic over its threshold
   (every test), and the loops' errors (tracking, from 1 s after the
   hand-over; the demod's two are its own detector outputs, no truth). */
enum
{
  PQ_SYM,
  PQ_CAR,
  PQ_CODE,
  PQ_DEMOD,
  PQ_SYNC,
  PQ_ACQ,
  PQ_REF,
  PQ_CAR_ERR,
  PQ_CODE_ERR,
  PQ_DCAR_E,
  PQ_DSYNC_E,
  PQ_LAG,
  PQ_N
};
static const struct
{
  const char *name;  /* the report's name for it */
  const char *probe; /* the receiver probe under "rx." (NULL: computed) */
  const char *thr;   /* the probe it is divided by, or NULL */
  double      lo, hi;
  size_t      nb;
} PQ[PQ_N] = {
  { "sym.lock", "rx.sym.lock", NULL, -1.0, 1.0, 100 },
  { "car.lock", "rx.car.lock", NULL, -1.0, 1.0, 100 },
  { "code.lock", "rx.code.lock", NULL, 0.0, 30.0, 120 },
  { "demod.lock", "rx.demod.lock", NULL, -1.0, 1.0, 100 },
  { "demod.sync.lock", "rx.demod.sync.lock", NULL, -1.0, 1.0, 100 },
  { "acq.stat/gate", "rx.acq.stat", "rx.acq.gate", 0.0, 5.0, 100 },
  { "ref_fine.snr_db", "rx.ref_fine.snr_db", NULL, 0.0, 50.0, 100 },
  { "car.err_deg", NULL, NULL, -90.0, 90.0, 90 }, /* x sign(ramp) */
  { "code.err_chip", NULL, NULL, -0.5, 0.5, 100 },
  { "demod.car.e", "rx.demod.car.e", NULL, -1.0, 1.0, 100 },
  { "demod.sync.e", "rx.demod.sync.e", NULL, -1.25, 1.25, 100 },
  { "lag.epoch_T", NULL, NULL, 0.0, 1.0, 40 }, /* see the binning */
};

/* One change of a flag users act on, after it was sustained, with what
   the report attributes it by: the flag's statistic at the block it
   changed in, against its rule; the carrier loop's stress over the second
   before (its largest error, its rms, steps past the fold) and the code
   loop's largest error; and the symbols' EVM over +/-0.5 s around it
   (dp_test_evm_db_hard_range(); NAN when the track does not span it). */
typedef struct
{
  double            fc, esn0, rate;
  uint32_t          seed;
  int               flag, up; /* 0 sym, 1 code; the new value */
  double            t_s, stat;
  dp_lockdet_rule_t rule;
  double            car_max_deg, car_rms_deg, code_max_chip;
  double            car_max_mem_deg; /* over the lock statistic's memory */
  int coast_mem, coast_1s; /* the receiver coasted in the change's block or
                              in the lock memory / the second before it */
  size_t car_slips;
  double evm_db, draw_evm_db;
  int    false_lock; /* the draw's verdict */
  int    on_code;    /* the code within half a chip there */
} trans_t;

/* The whole run's histograms and transitions, printed at the end so the
   emitted sections stay whole. */
#define PI_CELLS 32u
/* [cell][population][quantity]. Population 0, ON the emitter: a block
   whose code error is within half a chip, of a draw that is not a false
   lock. Population 1, OFF it: the rest -- a receiver on another code
   phase (a sidelobe, a re-acquisition elsewhere) or on the carrier's
   alias tracks something else, and its statistics are another
   distribution, not the tail of this one. */
static dp_hist_t pi_hist[PI_CELLS][2][PQ_N];
static double    pi_cell_key[PI_CELLS][3];
/* The largest window age the lag instrument read (lag.epoch_T, updates):
   the first term of DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY, derived under one
   update. */
static double pi_age_max = 0.0;

/* --bn-carrier: the pre-despread carrier loop's noise bandwidth (per code
   period) the draws track with, in place of the receiver's own
   (dp_async_dsss_receiver_carrier_bn() at the C/N0 it is built at); NAN:
   the receiver's own. */
static double pi_bn_car = NAN;
/* The C12 controls (async-dsss-receiver-measurements.md §4.11 (as planned)):
   --no-emitter renders the emitter 400 dB under the noise (amplitude 1e-20),
   the scene's noise alone with its truth still defined, and asserts no flag
   sustains;
   --expect-broken asserts a draw does not work (the carrier loop opened
   through --bn-carrier). Each prints its verdict to stderr. */
/* --check: the run CI makes, where a claim that degrades to "not asserted"
   is a failure, not a print (check_cell). */
static int pi_check      = 0;
static int pi_no_emitter = 0;
/* The time of stream symbol `i` of generation `gen` on the capture's clock:
   the stamp of the block whose call emitted it, s_end[] being each block's
   running symbol count. NaN when no block of the generation reached it. */
static double
pi_sym_time (const size_t *s_end, const uint32_t *s_gen, uint32_t gen,
             size_t n_blk, size_t i, double blk_s)
{
  for (size_t b = 0; b < n_blk; b++)
    if (s_gen[b] == gen && s_end[b] != SIZE_MAX && s_end[b] > i)
      return (double)b * blk_s;
  return NAN;
}

/* --windows W: the errors per W symbols from the declared lock, a draw (the
   header's `--windows`); 0 is off. 60 windows of 25 symbols watch 1,500
   symbols: at 2.8 GHz, 10 dB, the pull-in still makes errors in the 20th
   window, where a watch of 20 stopped. */
#define PI_WINDOWS_N 60u
static size_t pi_windows       = 0;
static int    pi_expect_broken = 0;
/* --carrier-null (async-dsss-receiver-measurements.md §4.11, proposal ii): at
   the entry to tracking, the first carrier loop's NCO is moved K / T off the
   hand-over (K the Dll's partials a code period, T the code period), where
   every partial's coherent sum is at the null of sinc(df T / K). With
   --bn-carrier 0 the loop holds it: a receiver broken by construction. Its
   verdict asserts the code and symbol flags never sustain, beside
   --expect-broken's works 0. */
static int pi_carrier_null = 0;
/* --fine-k1: the fine hand-over's control, its sums forced to whole code
   periods (docs/design/async-dsss-receiver.md, "The control that must
   fail"). */
static int pi_fine_k1 = 0;
/* The code lock's look count forced on each entry into tracking, for the
   #3134 control (0: as built, dp_det_n_noncoh()'s sizing). */
static size_t pi_code_nl = 0;
/* --bn-carrier rule: the bandwidth comes from pi_bn_rule() per carrier. */
static int pi_bn_rule_on = 0;

/* The refine cells (pi_refine_rows()): the C/N0, dB-Hz, and the Doppler rate,
   Hz/s, the draws' receiver is designed for. NAN: the point's own. */
static double pi_design_cn0  = NAN;
static double pi_design_rate = NAN;

/* The receiver a draw runs, NULL if it is refused: the point's, or where the
   two above are set, the point's table with those two numbers in place of its
   own. */
static dp_async_dsss_receiver_state_t *
pi_rx (const uint8_t *code, double fc)
{
  if (isnan (pi_design_cn0))
    return dp_s415_rx_at (code, fc, true, pi_fs);
  dp_ccsds_415_rx_t a;
  if (dp_ccsds_415_rx (&a, SF, fc, 0.0, true, pi_fs, NULL) != DP_OK)
    return NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
      code, SF, a.chip_rate, a.symbol_rate, a.sample_rate, a.m, pi_design_cn0,
      a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps, a.differential,
      a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz,
      a.lost_confirm_s, a.reacquire, a.code_only_s, pi_design_rate, a.refine);
  if (rx
      && dp_async_dsss_receiver_configure_reference (
             rx, DP_CCSDS_415_CODE_ONLY_SYM)
             != DP_OK)
    {
      dp_async_dsss_receiver_destroy (rx);
      return NULL;
    }
  return rx;
}

/* The owner's loop rule, docs/design/async-dsss-receiver.md §1.3, at the
   floor for carrier fc: the receiver's own derivation,
   dp_async_dsss_receiver_carrier_bn(), the one place the rule is written.
   --bn-carrier rule holds every draw at the floor's bandwidth, whatever
   C/N0 the draw's receiver was built at. */
#define PI_FLOOR_ESN0_DB 4.0
static double
pi_bn_rule (double fc)
{
  return dp_async_dsss_receiver_carrier_bn (
      dp_ccsds_415_cn0 (PI_FLOOR_ESN0_DB), dp_ccsds_415_chip_rate (fc), SF);
}

/* The per-update SNR rho = C/N0 T for a carrier fc at Es/N0 esn0. */
static double
pi_rho (double fc, double esn0)
{
  const double chip = dp_ccsds_415_chip_rate (fc), T = (double)SF / chip;
  return pow (10.0, (dp_ccsds_415_cn0 (esn0)) / 10.0) * T;
}
/* The five lock rules each cell's flags were decided by (the same for
   every draw of a cell: the configuration sets them). */
#define PI_RULES 5
static const char *const pi_rule_name[PI_RULES]
    = { "sym", "car", "code", "demod", "demod_sync" };
static dp_lockdet_rule_t pi_rule[PI_CELLS][PI_RULES];
static size_t            pi_n_cells;
static trans_t          *pi_trans;
static size_t            pi_n_trans, pi_cap_trans;

/* A draw's telemetry: the receiver's own probes and the scene's truth,
   captured from `from_s` to `to_s` of the draw into `path`, with the
   receiver's five lock rules beside it in `rules`. */
typedef struct
{
  const char *path;  /* NULL: no capture */
  const char *rules; /* where the lock rules go */
  double      from_s, to_s;
} capture_t;

static double
uni (uint32_t *st)
{
  return dp_uni (st);
}

/* What "the second before held X" is read against: of the settled
   blocks on the emitter (tracking from 1 s after the hand-over, within
   half a chip of the emitter's code), the share whose second before --
   the blocks [b - w1, b), the window a change's attribution reads --
   holds a block marked in `ind`. */
static double
win_frac (const uint8_t *ind, const float *e_car, const float *e_cod,
          size_t n_blk, size_t w1, double blk_s, double t_track_s)
{
  size_t in_win = 0, hit = 0, all = 0;
  for (size_t b = 0; b < n_blk; b++)
    {
      if (b >= 1)
        in_win += ind[b - 1];
      if (b > w1)
        in_win -= ind[b - 1 - w1];
      const double t = (double)b * blk_s;
      if (isnan (e_car[b]) || isnan (t_track_s) || t < t_track_s + 1.0
          || fabs (e_cod[b]) > 0.5f)
        continue;
      all++;
      hit += in_win > 0;
    }
  return all ? (double)hit / (double)all : NAN;
}

/* One draw: the receiver on `secs` of the scene. */
/* The carrier loop's mean discriminator slope at per-update SNR rho, as
   the receiver forms it: carrier_nda at M = 2 with the unit denominator
   the receiver builds (DP_ASYNC_DSSS_RX_CAR_DEN_ALPHA, the design update SNR
   rho, the noise power handed in), each update the window sum on a
   carrier at +/-PI_SLOPE_D rad of unit amplitude plus the shipped awgn at
   rho, and the error the loop filter is handed,
   dp_carrier_nda_loop_error() of dp_carrier_nda_get_last_error(). Common
   noise for both signs, so the difference is the slope and not two noise
   draws. With `limiter` set it is the limiter form instead (the
   denominator the update's own |z|^2), whose gain falls with rho: the
   failing case for the instrument (carrier_nda_core.h, the denominators'
   gain laws). */
#define PI_SLOPE_N 200000
#define PI_SLOPE_D 0.05
static double
pi_slope (const dp_carrier_nda_state_t *rxc, double rho, int limiter,
          uint64_t seed)
{
  const float amp
      = dp_awgn_amplitude_for_snr ((float)(10.0 * log10 (rho)), 1.0f);
  dp_awgn_state_t *g = dp_awgn_create (seed, amp);
  DP_REQUIRE (g != NULL);
  /* The receiver's loop's form (R2): its order, damping and denominator's
     weight, read off the loop create() built; the bandwidth does not enter
     a slope, and the design SNR is this rho's. */
  dp_carrier_nda_state_t *cp
      = dp_carrier_nda_create (0.01, rxc->zeta, 0.0, 8, 1, rxc->m);
  dp_carrier_nda_state_t *cm
      = dp_carrier_nda_create (0.01, rxc->zeta, 0.0, 8, 1, rxc->m);
  DP_REQUIRE (cp && cm);
  if (!limiter)
    DP_REQUIRE (
        dp_carrier_nda_set_denominator (cp, rxc->den_alpha, rho) == DP_OK
        && dp_carrier_nda_set_denominator (cm, rxc->den_alpha, rho) == DP_OK);
  const double npw        = 1.0 / rho; /* E|n|^2 at unit signal power */
  const float _Complex sp = cexpf (I * (float)PI_SLOPE_D), sm = conjf (sp);
  float _Complex n[1];
  double acc = 0.0;
  size_t k   = 0;
  for (int i = 0; i < PI_SLOPE_N; i++)
    {
      DP_REQUIRE (dp_awgn_generate (g, 1, n, 1) == 1);
      dp_carrier_nda_update (cp, sp + n[0], npw);
      dp_carrier_nda_update (cm, sm + n[0], npw);
      if (i < 4096) /* the average's boot, then its steady state */
        continue;
      acc += dp_carrier_nda_loop_error (dp_carrier_nda_get_last_error (cp))
             - dp_carrier_nda_loop_error (dp_carrier_nda_get_last_error (cm));
      k++;
    }
  dp_carrier_nda_destroy (cp);
  dp_carrier_nda_destroy (cm);
  dp_awgn_destroy (g);
  return acc / ((double)k * 2.0 * PI_SLOPE_D);
}

/* --dynamics pass: R_env for this run (0 until main computes it). */
static double pi_pass_r_env = 0.0;
/* --dynamics: "pass" (the use case: static, and the constant R_env) or
   "ramp" (the constant DP_S415_RATE_HZ_S, outside the use case: owner 11-17,
   "We don't want to test what will never happen"; a diagnostic only). */
static int pi_dyn_pass = 0;

/* The capture's err.sym_lag and err.count, live: once PI_LV_START symbols
   are out, the symbols are aligned against the payload with dp_ber_sync()
   on a marker placed after them (dp_ber_marker_place(), as the scoring
   below does); from then each block's new symbols are scored with
   dp_ber_score() and the running count emitted, and every PI_LV_RESYNC
   symbols the alignment is re-detected near the newest and its lag, less
   the first's, emitted. The truth is built once, from the emitter's own
   bits from about the first symbol out, as the scoring's is. */
#define PI_LV_START 9000u  /* 3 s of symbols: past settling at the floor */
#define PI_LV_RESYNC 1500u /* half a second */
static void
pi_live_align (const dp_air_t *air, size_t first_in, double secs,
               const float complex *syms, size_t ns, uint8_t **truth,
               size_t *n_truth, int *ok, dp_ber_marker_t *mk,
               dp_ber_sync_t *sy, dp_ber_t *acc, size_t *scored, size_t *next,
               dp_tlm_t *tlm, int id_lag, int id_cnt)
{
  const size_t guard = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
  if (!*truth)
    {
      long base = dp_air_truth (air, 0, first_in).symbol - 60;
      if (base < 0)
        base = 0;
      *n_truth = (size_t)(secs * DP_CCSDS_415_SYM) + 1000;
      *truth   = dp_xmalloc (*n_truth);
      for (size_t i = 0; i < *n_truth; i++)
        (*truth)[i]
            = (uint8_t)(dp_air_symbol_bit (air, 0, base + (long)i) > 0);
    }
  if (!*ok)
    {
      if (ns < PI_LV_START + 2 * guard)
        return;
      const size_t at
          = dp_ber_marker_place (*truth, *n_truth, syms, ns, 2, PI_LV_START, 0,
                                 DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1);
      mk->t0 = at == SIZE_MAX ? *n_truth : at;
      *sy    = dp_ber_sync (syms, ns, *truth, *n_truth, mk, 2, DP_BER_LAG_SPAN,
                            DP_BER_SYNC_PFA);
      if (!sy->ok)
        return;
      *ok          = 1;
      const long e = (long)(mk->t0 + mk->n) - sy->lag;
      *scored      = e > 0 ? (size_t)e : 0;
      *next        = ns + PI_LV_RESYNC;
      dp_tlm_emit (tlm, id_lag, 0.0);
    }
  if (ns > *scored)
    {
      dp_ber_score (acc, syms, *scored, ns, *truth, *n_truth, mk, sy);
      *scored = ns;
      dp_tlm_emit (tlm, id_cnt, (double)acc->errors);
    }
  if (ns >= *next)
    {
      *next             = ns + PI_LV_RESYNC;
      dp_ber_marker_t m = *mk;
      const size_t    at
          = dp_ber_marker_place (*truth, *n_truth, syms, ns, 2, ns - guard, 0,
                                 DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, -1);
      m.t0                   = at == SIZE_MAX ? *n_truth : at;
      const dp_ber_sync_t s2 = dp_ber_sync (syms, ns, *truth, *n_truth, &m, 2,
                                            DP_BER_LAG_SPAN, DP_BER_SYNC_PFA);
      if (s2.ok)
        dp_tlm_emit (tlm, id_lag, (double)(s2.lag - sy->lag));
    }
}

/* The end's verdict (async-dsss-receiver-measurements.md §4.11's "works": the
   data held to the end). The meter re-detects the alignment on a marker near
   the end (dp_ber_marker_place() backward from ns - guard); a different lag or
   an inverted phase there is a slip. Where it cannot place one (its `ok`
   down), the end is judged by the start's alignment instead: the last
   PI_END_TAIL symbols scored against it in blocks of PI_END_BLK. A clean
   end reads the link's own rate; every block after a slip reads random
   data, half of it wrong. A block is refused when its errors pass the
   midpoint of the two, PI_END_BLK (bound + 0.5) / 2, with bound the
   contract's (BPSK at Es/N0 less PI_MARGIN_DB): at 100 symbols a random
   block reads 50 +- 5 against a refusal near 27, and a clean one at the
   4 dB floor's 0.06 about 6. A slip inside the last block can be missed;
   it is the resolution, a block. That end-sync refusal is the meter's own:
   at 2.2 GHz, 10 dB, seed 43, the end marker the replay resolves noiselessly
   sat 0.26 dB under the threshold at the right lag (56, the start's), and the
   stream carried 6 errors in 178,175 symbols. */
#define PI_END_TAIL 1000u
#define PI_END_BLK 100u
/* The last call's end marker, for `--windows`' `# markers` line: its first
   symbol in the stream (the marker's truth start less the end's lag), and
   whether the end synced there; -1 when it placed none. */
static long   pi_end_rx_at    = -1;
static int    pi_end_rx_ok    = 0;
static double pi_end_rx_phase = NAN;
static void
pi_end_verdict (const float complex *syms, size_t ns, const uint8_t *truth,
                size_t n_truth, const dp_ber_marker_t *mk,
                const dp_ber_sync_t *sy, double esn0, int force_unsync,
                int *unsynced, int *slipped, unsigned long *tail_err)
{
  const size_t    guard  = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
  dp_ber_marker_t mk_end = *mk;
  const size_t    at_end
      = dp_ber_marker_place (truth, n_truth, syms, ns, 2, ns - guard, 0,
                             DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, -1);
  mk_end.t0         = at_end == SIZE_MAX ? n_truth : at_end;
  dp_ber_sync_t end = dp_ber_sync (syms, ns, truth, n_truth, &mk_end, 2,
                                   DP_BER_LAG_SPAN, DP_BER_SYNC_PFA);
  if (force_unsync)
    end.ok = 0;
  pi_end_rx_at    = at_end == SIZE_MAX ? -1 : (long)at_end - end.lag;
  pi_end_rx_ok    = end.ok;
  pi_end_rx_phase = end.phase;
  *tail_err       = 0;
  if (end.ok)
    {
      *unsynced = 0;
      *slipped  = end.lag != sy->lag || cos (end.phase - sy->phase) < 0.0;
      return;
    }
  const double bound
      = dp_ber_theory_ser (2, pow (10.0, (esn0 - PI_MARGIN_DB) / 10.0));
  const size_t lo     = ns > PI_END_TAIL ? ns - PI_END_TAIL : 0;
  size_t       scored = 0;
  *unsynced           = 0;
  *slipped            = 0;
  for (size_t b = lo; b + PI_END_BLK <= ns; b += PI_END_BLK)
    {
      dp_ber_t acc;
      dp_ber_init (&acc, 2, ULONG_MAX);
      dp_ber_score (&acc, syms, b, b + PI_END_BLK, truth, n_truth, mk, sy);
      *tail_err += acc.errors;
      scored += acc.symbols;
      if (acc.symbols
          && (double)acc.errors > 0.5 * (double)acc.symbols * (bound + 0.5))
        *unsynced = 1;
      dp_ber_free (&acc);
    }
  if (scored == 0)
    *unsynced = 1;
}

/* The end verdict's failing cases, once, on the first draw that aligns and
   whose own verdict is clean (slipped 0, the end synced): a control that
   expects a clean end is only a control on a clean draw, and the caller
   picks one (a draw that slipped would fail it for being what it is). On
   it: the same stream with its end sync forced to fail must be accepted
   on its tail, and a stream with one symbol dropped must be refused by
   each path. Each drop sits where its path looks. With the end sync as it
   is, the drop goes before the end marker's own window (the marker
   pi_end_verdict places on the shortened stream, at the start's lag): the
   whole window then reads the lag one off, so a sync that places must
   call it a slip. A drop inside the window was read either way by which
   side held more of it, which is how the control failed on 40 jobs of
   the release's final run. With the sync forced off, the drop goes
   PI_END_TAIL / 2 before the end, inside the tail the fallback scores.
   What neither path verifies is a symbol slip after the marker's window:
   the last few hundred symbols, about 0.1 to 0.2 s of a draw
   (doppler#3294). */
static int pi_end_controls_done = 0;

static void
pi_end_controls (const float complex *syms, size_t ns, const uint8_t *truth,
                 size_t n_truth, const dp_ber_marker_t *mk,
                 const dp_ber_sync_t *sy, double esn0, int slipped,
                 int unsynced)
{
  if (pi_end_controls_done || ns < 2 * PI_END_TAIL)
    return;
  /* The caller's premise, checked: a control needs a clean draw. */
  if (slipped || unsynced)
    {
      DP_CHECK_MSG (0, "the end verdict's controls run on a clean draw");
      return;
    }
  pi_end_controls_done = 1;
  int           u, sl;
  unsigned long te;
  pi_end_verdict (syms, ns, truth, n_truth, mk, sy, esn0, 1, &u, &sl, &te);
  dp_say ("  end verdict's failing cases: end sync forced off, the tail "
          "reads %lu errors in %u: %s\n",
          te, PI_END_TAIL, u || sl ? "refused" : "accepted");
  DP_CHECK_MSG (!u && !sl, "control: a clean end the sync cannot place is "
                           "accepted on its tail");
  /* The end marker pi_end_verdict places on the stream one symbol
     shorter. The placement reads the received symbols' noise, so it is
     predicted on that length and then checked on the stream the control
     builds: a drop is one symbol, and the prediction must be where the
     verdict looks or the control tests nothing. */
  const size_t guard = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
  const size_t t_end
      = dp_ber_marker_place (truth, n_truth, syms, ns - 1, 2, ns - 1 - guard,
                             0, DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, -1);
  const long     win = (long)t_end - sy->lag; /* its first rx symbol */
  float complex *f   = dp_xmalloc (ns * sizeof *f);
  for (int force = 0; force < 2; force++)
    {
      const long at_l
          = force ? (long)(ns - PI_END_TAIL / 2) : win - (long)PI_END_BLK;
      if (t_end == SIZE_MAX || at_l <= 0 || (size_t)at_l >= ns - 1)
        {
          DP_CHECK_MSG (0, "the control's drop lies inside the stream");
          break;
        }
      const size_t at = (size_t)at_l;
      memcpy (f, syms, at * sizeof *f);
      memcpy (f + at, syms + at + 1, (ns - at - 1) * sizeof *f);
      if (!force
          && dp_ber_marker_place (truth, n_truth, f, ns - 1, 2, ns - 1 - guard,
                                  0, DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, -1)
                 != t_end)
        {
          DP_CHECK_MSG (0, "the control's end marker is where the verdict "
                           "places it");
          break;
        }
      pi_end_verdict (f, ns - 1, truth, n_truth, mk, sy, esn0, force, &u, &sl,
                      &te);
      dp_say ("  end verdict's failing cases: a symbol dropped %zu before "
              "the end (the marker's window starts %ld before it), end "
              "sync %s: %s (tail errors %lu)\n",
              ns - at, (long)ns - win, force ? "forced off" : "as it is",
              u || sl ? "refused" : "accepted", te);
      DP_CHECK_MSG (u || sl, "control: a slip where its path looks is "
                             "refused");
    }
  /* A half-cycle turn after the polarity declaration (#3602): the stream
     negated from where each path looks to its end, as a turn the receiver
     made in the data would leave it. The scoring's reference is the
     declared stream at the start marker, so each path must refuse it:
     the end sync reads the opposite phase (a slip), and the fallback's
     tail blocks read nearly every symbol wrong. */
  for (int force = 0; force < 2; force++)
    {
      const long at_l
          = force ? (long)(ns - PI_END_TAIL / 2) : win - (long)PI_END_BLK;
      if (t_end == SIZE_MAX || at_l <= 0 || (size_t)at_l >= ns - 1)
        {
          DP_CHECK_MSG (0, "the control's turn lies inside the stream");
          break;
        }
      const size_t at = (size_t)at_l;
      memcpy (f, syms, ns * sizeof *f);
      for (size_t i = at; i < ns; i++)
        f[i] = -f[i];
      pi_end_verdict (f, ns, truth, n_truth, mk, sy, esn0, force, &u, &sl,
                      &te);
      dp_say ("  end verdict's failing cases: a half-cycle turn %zu before "
              "the end, end sync %s: %s (tail errors %lu)\n",
              ns - at, force ? "forced off" : "as it is",
              u || sl ? "refused" : "accepted", te);
      DP_CHECK_MSG (u || sl, "control: a half-cycle turn after the "
                             "declaration is refused (#3602)");
    }
  free (f);
}

/* One definition of a crossing of the fold, used by the stress, the
   transitions, their baseline and the slip split: the folded error (cycles,
   period half a cycle) jumps by more than a quarter cycle (90 degrees)
   between consecutive tracked blocks. A crossing that comes back counts
   twice: these are crossings, not net cycle slips. */
static int
pi_cross (const float *e_car, size_t b)
{
  return b > 0 && !isnan (e_car[b]) && !isnan (e_car[b - 1])
         && fabs (e_car[b] - e_car[b - 1]) > 0.25;
}

/* The slip split (draw_t's slips_pre .. post_s) over the blocks on the
   emitter's code (within half a chip) from the hand-over, cut at the
   declared lock. A jump down past the fold is the phase moving forward
   through +90 degrees (+1), up is back through -90 (-1). */
static void
pi_d10_split (const float *e_car, const float *e_cod, size_t n_blk,
              double blk_s, double t_track_s, double t_lock_s, draw_t *d)
{
  size_t n_post = 0;
  d->slips_pre = d->slips_post = 0;
  d->net_rev_post = d->net_pre = 0;
  for (size_t b = 1; b < n_blk; b++)
    {
      const double t = (double)b * blk_s;
      if (t < t_track_s || isnan (e_car[b]) || fabs (e_cod[b]) > 0.5f)
        continue;
      const int c = pi_cross (e_car, b);
      if (t < t_lock_s)
        {
          d->slips_pre += (size_t)c;
          if (c)
            d->net_pre += e_car[b] < e_car[b - 1] ? 1 : -1;
          continue;
        }
      n_post++;
      if (c)
        {
          d->slips_post++;
          d->net_rev_post += e_car[b] < e_car[b - 1] ? 1 : -1;
        }
    }
  d->post_s = (double)n_post * blk_s;
}

/* The slip gate's failing case, run once on the first draw that declares
   lock with a second of on-code tracking after it: the same error stream
   with a forced pi slip spliced in a second after the declared lock -- the
   phase walking forward half a cycle over PI_FORCED_SLIP blocks, then
   holding there, refolded -- must read one net reversal more than the
   draw's own, so the gate (net_rev_post == 0) goes red on it whatever the
   draw read. */
/* 20 blocks at 11 MSa/s, 7.4 ms */
#define PI_FORCED_SLIP PI_BLOCKS (20.0 * PI_PUSH / DP_CCSDS_415_FS)
static int pi_forced_slip_done = 0;

static void
pi_forced_slip (const float *e_car, const float *e_cod, size_t n_blk,
                double blk_s, const draw_t *d)
{
  const size_t b0 = (size_t)ceil ((d->t_lock_s + 1.0) / blk_s);
  if (pi_forced_slip_done || !d->lock20 || isnan (d->t_track_s)
      || b0 + PI_FORCED_SLIP >= n_blk)
    return;
  pi_forced_slip_done = 1;
  float *f            = dp_xmalloc (n_blk * sizeof *f);
  for (size_t b = 0; b < n_blk; b++)
    {
      double add = 0.0;
      if (b >= b0)
        add = 0.5 * fmin (1.0, (double)(b - b0 + 1) / (double)PI_FORCED_SLIP);
      const double e = (double)e_car[b] + add;
      f[b] = isnan (e_car[b]) ? NAN : (float)(e - 0.5 * floor (e / 0.5 + 0.5));
    }
  draw_t forced = *d;
  pi_d10_split (f, e_cod, n_blk, blk_s, d->t_track_s, d->t_lock_s, &forced);
  dp_say ("  the slip gate's failing case: a forced pi slip %.1f s after the "
          "declared lock reads %ld net reversal(s) (the draw: %ld)\n",
          1.0, forced.net_rev_post, d->net_rev_post);
  DP_CHECK_MSG (forced.net_rev_post - d->net_rev_post == 1,
                "control: a forced pi slip after the declared lock is one "
                "net reversal, so the gate is red on it");
  free (f);
}

/* Whether a draw's link works: every one of the five flags sustained
   (async-dsss-receiver-measurements.md §4.11 C17) and never changed over the
   data, up at the end, not a false lock, the data held (no slip, and an end
   held: pi_end_verdict()), and the error-rate window's two verdicts: all five
   sustained inside the lock allocation (lock20) and the meter aligned at that
   start (aligned; its failure is unaligned_lock). check_cell() pins the last
   two. */
static int
pi_works (const draw_t *d)
{
  return !isnan (d->t_sym_s) && !isnan (d->t_code_s) && d->sym_tog == 0
         && d->code_tog == 0 && !d->false_lock && !d->slipped
         && !d->end_unsynced && d->car_tog == 0 && d->dem_tog == 0
         && d->syn_tog == 0 && !isnan (d->t_car_s) && !isnan (d->t_demod_s)
         && !isnan (d->t_sync_s) && d->car_up_end && d->dem_up_end
         && d->syn_up_end && d->lock20 && d->aligned && !d->undeclared
         && !d->inverted;
}

static int
run_draw (const uint8_t *code, double fc, double esn0, double rate_mag,
          uint32_t seed, double secs, unsigned spc, const capture_t *cp,
          dp_hist_t *cell_hist, draw_t *d)
{
  /* This draw's bins by block population (on / off the emitter's code),
     merged into the cell's once the draw's verdict is known: a false
     lock's go to "off" whole (cell_hist: [2][PQ_N], or NULL). */
  dp_hist_t  draw_hist[2][PQ_N];
  dp_hist_t *hist = NULL;
  if (cell_hist)
    for (int v = 0; v < 2; v++)
      for (int q = 0; q < PQ_N; q++)
        dp_hist_init (&draw_hist[v][q], PQ[q].lo, PQ[q].hi, PQ[q].nb);
  const double chip = dp_ccsds_415_chip_rate (fc);
  const double cn0  = dp_ccsds_415_cn0 (esn0);
  uint32_t     st   = trial_rng (seed * 7919u + (uint32_t)(fc / 1e8)
                                 + (uint32_t)(esn0 * 10.0));
  memset (d, 0, sizeof *d);
  d->fc   = fc;
  d->esn0 = esn0;
  d->rate = rate_mag == 0.0 ? 0.0 : (seed & 1u ? 1.0 : -1.0) * rate_mag;
  d->f0   = -DP_CCSDS_415_SPAN_HZ + 2.0 * DP_CCSDS_415_SPAN_HZ * uni (&st);
  /* A pass draw keeps its offset inside +/-DP_CCSDS_415_SPAN_HZ for the whole
     run: where a constant rate would carry it out, the sign is toward zero. */
  if (pi_pass_r_env > 0.0 && rate_mag != 0.0
      && fabs (d->f0) > DP_CCSDS_415_SPAN_HZ - rate_mag * secs)
    d->rate = (d->f0 > 0.0 ? -1.0 : 1.0) * rate_mag;
  /* A refine cell's carrier starts in the half of the span its ramp crosses
     toward the other side: at 1,700 Hz/s it is inside the search for 0.9 to
     1.8 s, so a start is the hand-over's to lose and not the search's. */
  if (!isnan (pi_design_cn0) && d->rate * d->f0 > 0.0)
    d->f0 = -d->f0;
  d->frame_off = dp_s415_start_sym (100u + seed);

  /* The payload: one bit a data symbol, more than the run can send. */
  const size_t n_pay = (size_t)(secs * DP_CCSDS_415_SYM) + 2000;
  uint8_t     *pay   = dp_xmalloc (n_pay);
  for (size_t i = 0; i < n_pay; i++)
    pay[i] = (uint8_t)(uni (&st) < 0.5);
  dp_air_emitter_t e = dp_s415_emitter (code, fc, d->f0, d->rate, cn0,
                                        DP_S415_START_DRAWN, 100u + seed);
  e.frame_off        = d->frame_off;
  if (pi_no_emitter)
    e.cn0_dbhz -= 400.0; /* the noise alone: amplitude 1e-20 */
  e.bits   = pay;
  e.n_bits = n_pay;
  e.spc    = spc;
  dp_air_t air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, pi_fs, cn0, 8807u + seed, PI_PUSH));

  dp_async_dsss_receiver_state_t *rx = pi_rx (code, fc);
  DP_REQUIRE (rx != NULL);
  /* --fine-k1: the fine hand-over's control. Its sums are whole code
     periods (K = 1), whose unambiguous range is 1/(4T): a seed error past
     it is predicted to land one image off (1/(MT)). */
  if (pi_fine_k1 && rx->fine_on)
    rx->fine.k = 1;

  const size_t   n_blk  = (size_t)(secs * pi_fs) / PI_PUSH;
  uint8_t       *f_sym  = dp_xmalloc (n_blk);
  uint8_t       *f_cod  = dp_xmalloc (n_blk);
  uint8_t       *f_x[3] = { dp_xmalloc (n_blk), dp_xmalloc (n_blk),
                            dp_xmalloc (n_blk) }; /* car, demod, sync */
  uint8_t       *data   = dp_xmalloc (n_blk);
  uint8_t       *f_pull = dp_xmalloc (n_blk); /* |freq error| inside */
  float complex *x      = dp_xmalloc (PI_PUSH * sizeof *x);
  const size_t   ocap   = (size_t)(secs * DP_CCSDS_415_SYM) + 4096;
  float complex *syms   = dp_xmalloc (ocap * sizeof *syms);
  float complex *tmp    = dp_xmalloc (ocap * sizeof *tmp);
  size_t         ns = 0, first_in = SIZE_MAX;
  /* The current track's declaration (rx_note_declaration()), and the
     block it was read after. */
  size_t decl_sym = SIZE_MAX;
  long   decl_blk = -1;
  d->ho_err_hz    = NAN;
  d->fine_err_hz = d->fine_snr_db = NAN;
  d->t_car_s                      = NAN;
  d->t_pull_s                     = NAN;
  d->t_demod_s                    = NAN;
  d->t_sync_s                     = NAN;
  d->t_track_s                    = NAN;
  d->seed_err_hz = d->seed_code_chip = d->seed_t_s = NAN;
  d->ho_code_chip = d->ho_age_s = NAN;
  /* The instrument: the receiver's own probes on every draw that is not a
     capture, read back each block (dp_tlm_read()), so the stress and the
     statistics come from the probes the capture shows, not a second
     reading of the state. Per block: the loops' true errors and the two
     flags' statistics, for the transitions' attribution. */
  float    *e_car = dp_xmalloc (n_blk * sizeof *e_car);
  float    *e_cod = dp_xmalloc (n_blk * sizeof *e_cod);
  float    *v_sym = dp_xmalloc (n_blk * sizeof *v_sym);
  float    *v_cod = dp_xmalloc (n_blk * sizeof *v_cod);
  size_t   *s_end = dp_xmalloc (n_blk * sizeof *s_end);
  uint32_t *s_gen = dp_xmalloc (n_blk * sizeof *s_gen);
  uint8_t  *cross = dp_xmalloc (n_blk);
  /* Per block: whether the receiver coasted in it (rx.coast, the loop
     control it decides once a code period from the two flags). */
  uint8_t      *coast     = dp_xcalloc (n_blk, 1);
  int           pid_coast = -1;
  uint32_t      gen       = 0;
  dp_tlm_t     *itlm      = NULL;
  dp_tlm_rec_t *recs      = NULL;
  size_t        rcap      = 0;
  int           pid[PQ_N], pthr[PQ_N];
  double        last_v[PQ_N], last_t[PQ_N];
  uint64_t      at_v[PQ_N], at_t[PQ_N];
  int           was_tracking = 0;
  if (!(cp && cp->path))
    {
      itlm = dp_tlm_create (1u << 16);
      DP_REQUIRE (itlm != NULL);
      DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, itlm, "rx", 1)
                  == DP_OK);
      for (int q = 0; q < PQ_N; q++)
        {
          pid[q]  = PQ[q].probe ? dp_tlm_probe_id (itlm, PQ[q].probe) : -1;
          pthr[q] = PQ[q].thr ? dp_tlm_probe_id (itlm, PQ[q].thr) : -1;
          DP_REQUIRE (!PQ[q].probe || pid[q] >= 0);
          DP_REQUIRE (!PQ[q].thr || pthr[q] >= 0);
          last_v[q] = last_t[q] = NAN;
          at_v[q] = at_t[q] = UINT64_MAX;
        }
      rcap      = dp_tlm_capacity (itlm);
      pid_coast = dp_tlm_probe_id (itlm, "rx.coast");
      DP_REQUIRE (pid_coast >= 0);
      recs = dp_xmalloc (rcap * sizeof *recs);
    }
  /* The capture: probes registered first (the capture sizes its ring
     from the table), the scene's truth beside the receiver's own, once a
     block on the block's stamp -- the stamp the receiver's phase probes
     are at. Attached for the window only. */
  dp_tlm_t         *tlm    = NULL;
  dp_tlm_capture_t *cap    = NULL;
  int               id_hyp = -1, id_lag = -1, id_cnt = -1;
  dp_truth_tlm_t    tr_tlm;
  /* err.sym_lag / err.count: the live alignment against the payload. */
  uint8_t        *lv_truth = NULL;
  size_t          lv_n = 0, lv_scored = 0, lv_next = 0;
  int             lv_ok = 0;
  dp_ber_marker_t lv_mk = { NULL, DP_BER_SYNC_SYMS, 0, 0, 0 };
  dp_ber_sync_t   lv_sy = { 0 };
  dp_ber_t        lv_acc;
  dp_ber_init (&lv_acc, 2, ULONG_MAX);
  dp_sample_clock_t clk;
  const size_t      b_from
      = cp && cp->path ? (size_t)(cp->from_s * pi_fs) / PI_PUSH : SIZE_MAX;
  const size_t b_to
      = cp && cp->path ? (size_t)(cp->to_s * pi_fs) / PI_PUSH : 0;
  for (size_t b = 0; b < n_blk; b++)
    {
      if (b == b_from)
        {
          tlm = dp_tlm_create (1u << 18);
          DP_REQUIRE (tlm != NULL);
          DP_REQUIRE (dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1)
                      == DP_OK);
          id_hyp = dp_tlm_probe (tlm, "rx.code.hyp", 1);
          id_lag = dp_tlm_probe (tlm, "err.sym_lag", 1);
          id_cnt = dp_tlm_probe (tlm, "err.count", 1);
          DP_REQUIRE (dp_truth_tlm_init (&tr_tlm, tlm) && id_hyp >= 0
                      && id_lag >= 0 && id_cnt >= 0);
          dp_sample_clock_init (&clk, pi_fs, 0);
          cap = dp_tlm_capture_open (tlm, PI_PUSH, cp->path, &clk);
          DP_REQUIRE_MSG (cap != NULL, "the draw's capture opens");
        }
      if (tlm)
        dp_truth_tlm_emit (&tr_tlm, tlm, &air, rx, (uint64_t)b * PI_PUSH,
                           was_tracking);
      /* The loops' true errors at this call's first sample, read with the
         getters the receiver's rx.phase.car / rx.phase.code probes are
         read with, before the call runs (dp_rx_err()). A capture carries
         them as err.car_deg and err.code_chip, so a figure draws them as
         records. */
      e_car[b] = e_cod[b] = NAN;
      if (was_tracking)
        {
          const dp_rx_err_t e = dp_rx_err (rx, &air, (uint64_t)b * PI_PUSH);
          e_car[b]            = (float)e.car_fold;
          e_cod[b]            = (float)e.code_chip;
          if (isnan (d->ho_code_chip))
            d->ho_code_chip = e_cod[b];
          if (tlm && rx->dll && rx->dll->aid_nhyp)
            dp_tlm_emit (tlm, id_hyp, (double)rx->dll->aid_best);
        }
      DP_REQUIRE (dp_air_next (&air, x, PI_PUSH));
      if (itlm)
        dp_tlm_set_now (itlm, (uint64_t)b * PI_PUSH);
      const size_t got
          = dp_async_dsss_receiver_steps (rx, x, PI_PUSH, tmp, ocap);
      const int tracking = rx->state == DP_ASYNC_DSSS_RX_TRACKING;
      /* --bn-carrier: on every entry into tracking (each seed rebuilds the
         chain) the carrier loop is set through carrier_nda's own API
         (set_bn keeps zeta and the integrator, the hand-over's
         frequency). The block the hand-over fell in ran as built: at most
         one block, 0.37 ms, about 1.5 code periods. */
      const double bn_track = pi_bn_rule_on        ? pi_bn_rule (fc)
                              : !isnan (pi_bn_car) ? pi_bn_car
                                                   : rx->bn_carrier;
      if (tracking && !was_tracking)
        {
          if (!isnan (pi_bn_car) || pi_bn_rule_on)
            DP_REQUIRE (dp_carrier_nda_set_bn (&rx->car, bn_track) == DP_OK);
          if (pi_carrier_null)
            {
              const double df = (double)rx->segments * rx->chip_rate
                                / (double)rx->code_len;
              dp_carrier_nda_set_norm_freq (
                  &rx->car, dp_carrier_nda_get_norm_freq (&rx->car)
                                + df / (rx->chip_rate * rx->spc));
            }
          /* The #3134 control: the code lock at another look count, through
             the Dll's own configure (which re-sizes its threshold for that
             count), keeping the drop count the receiver chose. */
          if (pi_code_nl)
            {
              const uint32_t down = rx->dll->lock.n_down;
              DP_REQUIRE (
                  dp_dll_configure_lock (rx->dll, 1e-3, pi_code_nl, 0.0)
                  == DP_OK);
              (void)dp_dll_set_lock_verify (rx->dll, rx->dll->lock.n_up, down);
            }
          d->code_nl = rx->dll->n_looks;
        }
      if (tracking && isnan (d->ho_err_hz))
        {
          const uint64_t at = rx->samples_in - rx->state_samples;
          d->ho_err_hz      = dp_async_dsss_receiver_get_doppler_hz (rx)
                              - dp_air_truth (&air, 0, at).car_hz;
          d->ho_src         = dp_async_dsss_receiver_get_handover_source (rx);
          d->fine_err_hz    = rx->seed_doppler_hz_est + rx->fine_hz
                              - dp_air_truth (&air, 0, at).car_hz;
          d->fine_snr_db    = rx->fine_snr_db;
          d->fine_n         = rx->fine_n;
          d->t_track_s      = (double)at / pi_fs;
          d->ho_age_s       = d->t_track_s - d->seed_t_s;
        }
      /* The first seed: the refine's chain is built at the seed's sample,
         the first it is fed, so that sample is the state's entry. A refine
         spans many blocks, so the seed is seen refining before it hands
         over. */
      if (rx->state == DP_ASYNC_DSSS_RX_REFINING && isnan (d->seed_t_s))
        {
          const uint64_t       i0 = rx->samples_in - rx->state_samples;
          const dp_air_truth_t t  = dp_air_truth (&air, 0, i0);
          const double         ek
              = rx->seed_chip_phase - t.code_chips + 0.5 * chip / pi_fs;
          d->seed_t_s       = (double)i0 / pi_fs;
          d->seed_err_hz    = rx->seed_doppler_hz_est - t.car_hz;
          d->seed_code_chip = ek - (double)SF * floor (ek / (double)SF + 0.5);
        }
      if (!tracking)
        { /* only the current track's symbols are scored */
          ns       = 0;
          first_in = SIZE_MAX;
          decl_sym = SIZE_MAX;
          decl_blk = -1;
        }
      else
        {
          const size_t ns_before = ns;
          if (got && first_in == SIZE_MAX)
            first_in = (b + 1) * PI_PUSH;
          if (ns + got <= ocap)
            {
              memcpy (syms + ns, tmp, got * sizeof *tmp);
              ns += got;
              if (tlm && first_in != SIZE_MAX)
                pi_live_align (&air, first_in, secs, syms, ns, &lv_truth,
                               &lv_n, &lv_ok, &lv_mk, &lv_sy, &lv_acc,
                               &lv_scored, &lv_next, tlm, id_lag, id_cnt);
            }
          if (rx_note_declaration (rx, &decl_sym, ns_before))
            decl_blk = (long)b;
        }
      /* The five flags, through the one reader every harness at the point
         uses (dp_s415_lock_flags(), all down unless tracking). */
      unsigned char fl5[DP_S415_N_FLAGS];
      dp_s415_lock_flags (rx, fl5);
      f_sym[b]  = fl5[DP_S415_FLAG_SYM];
      f_cod[b]  = fl5[DP_S415_FLAG_CODE];
      f_x[0][b] = fl5[DP_S415_FLAG_CAR];
      f_x[1][b] = fl5[DP_S415_FLAG_DEMOD];
      f_x[2][b] = fl5[DP_S415_FLAG_SYNC];
      /* The pull-in against the truth: the live carrier's error at the
         block's end inside PI_PULL_FRAC of the loop's own bound. */
      f_pull[b] = 0;
      if (tracking)
        {
          const double fe
              = dp_async_dsss_receiver_status (rx).doppler_hz
                - dp_air_truth (&air, 0, (uint64_t)(b + 1) * PI_PUSH).car_hz;
          f_pull[b] = (uint8_t)(fabs (fe)
                                < PI_PULL_FRAC
                                      * DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (
                                          rx->car.lf.bn,
                                          dp_ccsds_415_chip_rate (fc), SF));
        }
      /* A block is DATA when the truth puts its middle in a data symbol. */
      const long sym
          = dp_air_truth (&air, 0, b * PI_PUSH + PI_PUSH / 2).symbol;
      data[b] = (uint8_t)(sym >= 0
                          && sym % DP_CCSDS_415_FRAME_SYM
                                 >= DP_CCSDS_415_CODE_ONLY_SYM);
      if (!tracking)
        gen++;
      s_end[b] = tracking ? ns : SIZE_MAX;
      s_gen[b] = gen;
      v_sym[b] = v_cod[b] = NAN;
      if (itlm)
        {
          /* The block's population: on the emitter's code (within half
             a chip) or off it. */
          if (cell_hist)
            hist = draw_hist[isnan (e_cod[b]) || fabs (e_cod[b]) > 0.5f];
          /* Settled: tracking, 1 s after the hand-over. */
          const int settled
              = tracking && !isnan (d->t_track_s)
                && (double)b * PI_PUSH / pi_fs >= d->t_track_s + 1.0;
          const size_t nr = dp_tlm_read (itlm, 0, recs, rcap);
          DP_REQUIRE_MSG (dp_tlm_dropped (itlm) == 0,
                          "the instrument's ring drops nothing");
          for (size_t i = 0; i < nr; i++)
            {
              const int    id = recs[i].probe;
              const double v  = recs[i].value;
              if (id == pid_coast && v != 0.0)
                coast[b] = 1;
              for (int q = 0; q < PQ_N; q++)
                {
                  if (id != pid[q] && id != pthr[q])
                    continue;
                  if (!PQ[q].thr)
                    { /* a lock statistic or a demod error */
                      if (q == PQ_SYM)
                        v_sym[b] = (float)v;
                      if (q == PQ_CODE)
                        v_cod[b] = (float)v;
                      const int on = q == PQ_DCAR_E || q == PQ_DSYNC_E
                                         ? settled
                                         : settled && data[b];
                      if (hist && on)
                        dp_hist_add (&hist[q], v);
                      continue;
                    }
                  /* a test over its threshold: paired on the stamp */
                  if (id == pid[q])
                    {
                      last_v[q] = v;
                      at_v[q]   = recs[i].n;
                    }
                  else
                    {
                      last_t[q] = v;
                      at_t[q]   = recs[i].n;
                    }
                  if (at_v[q] == at_t[q] && at_v[q] != UINT64_MAX)
                    {
                      /* a search or refine test precedes tracking: no code
                         error to place it by, so the draw's own set */
                      if (cell_hist && last_t[q] > 0.0)
                        dp_hist_add (&draw_hist[0][q], last_v[q] / last_t[q]);
                      at_v[q] = at_t[q] = UINT64_MAX;
                    }
                }
            }
          if (hist && settled && !isnan (e_car[b]))
            {
              /* signed with the ramp, so the two directions' lags add
                 rather than cancel in a cell's pool */
              dp_hist_add (&hist[PQ_CAR_ERR],
                           (d->rate < 0.0 ? -360.0 : 360.0) * e_car[b]);
              dp_hist_add (&hist[PQ_CODE_ERR], e_cod[b]);
            }
          /* The carrier error's window, against the update that uses it.
             The receiver updates the carrier at the end of each of its
             periods and has fed the Dll exactly through the last one (the
             carry holds the rest), so the Dll's code phase now, in code
             periods, is how long ago its last epoch ended. The code-period
             window ends there when the look-back kept the natural window
             (its sum IS the epoch's whole sum), and earlier by the chunks
             it borrowed otherwise -- a count the Dll does not keep, so only
             the natural share is counted. Read once a block: the block's
             last update. */
          if (hist && settled && tracking)
            {
              const dp_dll_state_t *dl = rx->dll;
              const double          age
                  = dp_dll_get_code_phase_ahead (dl, 0) / (double)dl->sf;
              dp_hist_add (&hist[PQ_LAG], age);
              pi_age_max = age > pi_age_max ? age : pi_age_max;
              d->win_n++;
              d->win_natural += dl->segments <= 1
                                || dl->win_p == dl->sums[dl->segments - 1];
            }
        }
      was_tracking = tracking;
      if (tlm && (b + 1 >= b_to || b + 1 == n_blk))
        {
          dp_tlm_set_now (tlm, (uint64_t)(b + 1) * PI_PUSH);
          (void)dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1);
          DP_CHECK_MSG (dp_tlm_capture_close (cap) == DP_OK,
                        "the draw's capture lost nothing");
          (void)dp_tlm_capture_destroy (cap);
          dp_tlm_destroy (tlm);
          tlm = NULL;
          /* The lock rules the flags were decided by, from the objects. */
          FILE *fr = fopen (cp->rules, "w");
          DP_REQUIRE (fr != NULL);
          /* Each rule beside the settings that sized it, read from the
             built receiver (async-dsss-receiver-measurements.md §4.11 (as
             planned) B): the looks a decision takes (0 for an EMA metric), the
             metric's EMA weight (0 for a block statistic) and the bandwidth of
             the loop the detector watches (NaN where none). */
          (void)fprintf (fr, "rule,up_thresh,down_thresh,n_up,n_down,"
                             "looks,alpha,loop_bn\n");
          const struct
          {
            const char       *name;
            dp_lockdet_rule_t r;
            double            looks, alpha, bn;
          } rules[] = {
            { "sym", dp_async_dsss_receiver_get_sym_lock_rule (rx),
              (double)rx->sym_blk, 0.0, NAN },
            /* carrier_nda's block lock: a ratio of sums over the
               receiver's carrier-lock non-coherent count (create() refuses
               a design without one). */
            { "car", dp_async_dsss_receiver_get_car_lock_rule (rx),
              (double)dp_async_dsss_receiver_get_carrier_lock_n_noncoh (rx),
              0.0, dp_carrier_nda_get_bn (&rx->car) },
            { "code", dp_async_dsss_receiver_get_code_lock_rule (rx),
              (double)rx->dll->n_looks, rx->dll->lock_alpha,
              dp_dll_get_bn (rx->dll) },
            { "demod", dp_async_dsss_receiver_get_demod_lock_rule (rx), 0.0,
              DP_CARRIER_NDA_LOCK_ALPHA, rx->rx->l.bn_carrier },
            { "demod_sync",
              dp_async_dsss_receiver_get_demod_sync_lock_rule (rx),
              (double)rx->rx->l.timing.avgs, 0.0, rx->rx->l.timing.lf.bn },
          };
          for (size_t k = 0; k < sizeof rules / sizeof *rules; k++)
            (void)fprintf (fr, "%s,%.6g,%.6g,%u,%u,%.0f,%.6g,%.6g\n",
                           rules[k].name, rules[k].r.up_thresh,
                           rules[k].r.down_thresh, rules[k].r.n_up,
                           rules[k].r.n_down, rules[k].looks, rules[k].alpha,
                           rules[k].bn);
          DP_REQUIRE (fclose (fr) == 0);
        }
    }

  /* Lock and its transitions, over the data. */
  const int64_t s_sym = dp_ber_lock_symbol (f_sym, n_blk, PI_SUSTAIN, 0.9);
  const int64_t s_cod = dp_ber_lock_symbol (f_cod, n_blk, PI_SUSTAIN, 0.9);
  const double  blk_s = (double)PI_PUSH / pi_fs;
  d->t_sym_s          = s_sym >= 0 ? (double)s_sym * blk_s : NAN;
  d->t_code_s         = s_cod >= 0 ? (double)s_cod * blk_s : NAN;
  int64_t first       = -1;
  d->sym_tog1_s = d->code_tog1_s = NAN;
  d->sym_tog = d->code_tog = -1;
  if (s_sym >= 0)
    {
      d->sym_tog = (int64_t)dp_ber_lock_transitions (f_sym, data, n_blk,
                                                     (size_t)s_sym, &first);
      if (first >= 0)
        d->sym_tog1_s = (double)first * blk_s;
    }
  if (s_cod >= 0)
    {
      d->code_tog = (int64_t)dp_ber_lock_transitions (f_cod, data, n_blk,
                                                      (size_t)s_cod, &first);
      if (first >= 0)
        d->code_tog1_s = (double)first * blk_s;
    }
  {
    int64_t *tog[3]  = { &d->car_tog, &d->dem_tog, &d->syn_tog };
    double  *last[3] = { &d->car_last_s, &d->dem_last_s, &d->syn_last_s };
    int     *up[3]   = { &d->car_up_end, &d->dem_up_end, &d->syn_up_end };
    for (int k = 0; k < 3; k++)
      {
        const int64_t s  = dp_ber_lock_symbol (f_x[k], n_blk, PI_SUSTAIN, 0.9);
        int64_t       f1 = -1;
        const double  ts = s >= 0 ? (double)s * blk_s : NAN;
        if (k == 0)
          d->t_car_s = ts;
        else if (k == 1)
          d->t_demod_s = ts;
        else
          d->t_sync_s = ts;
        *tog[k]  = s >= 0 ? (int64_t)dp_ber_lock_transitions (
                                f_x[k], data, n_blk, (size_t)s, &f1)
                          : -1;
        *last[k] = NAN;
        for (size_t b = n_blk; b-- > 1;)
          if (f_x[k][b] != f_x[k][b - 1])
            {
              *last[k] = (double)b * blk_s;
              break;
            }
        *up[k] = n_blk ? f_x[k][n_blk - 1] : 0;
      }
  }
  /* The loops' stress, against the design's baselines
     (docs/design/async-dsss-receiver.md §4.8, "The carrier loop's bandwidth":
     its two stresses; the loop as coded: one update a code period T, the loop
     filter's own ki and bn): the ramp's lag 2 pi R T^2 / ki noise-free, the
     jitter sqrt((bn / rho)(1 + K / (2 rho))) with rho the C/N0 at the antenna
     over T and K = 1 (the error is one coherent sum over the code-period
     window), and a hand-over step's peak 0.49 * 2 pi df T / (1.886 bn). */
  {
    const double T  = (double)SF / chip;
    const double bn = rx->car.lf.bn, ki = rx->car.lf.ki;
    const double rho = pow (10.0, cn0 / 10.0) * T;
    const double K   = 1.0;
    const double deg = 180.0 / M_PI;
    d->base_lag_deg  = deg * 2.0 * M_PI * fabs (d->rate) * T * T / ki;
    d->base_sd_deg   = deg * sqrt (bn / rho * (1.0 + K / (2.0 * rho)));
    d->base_ho_deg
        = deg * 0.49 * 2.0 * M_PI * fabs (d->ho_err_hz) * T / (1.886 * bn);
    DP_REQUIRE (dp_correlator_get_doppler_res_hz (rx->acq, &d->base_row_hz)
                == DP_OK);
    d->base_half_sample_chip
        = 0.5 / (rx->spc * (rx->srch_rs ? rx->srch_ratio : 1.0));
    d->base_unamb_hz = 1.0 / (4.0 * T);
    /* The pull-in at the bandwidth the loop ran at. */
    d->base_pullin_hz
        = DP_ASYNC_DSSS_RX_CARRIER_PULLIN_HZ (rx->car.lf.bn, chip, SF);
    d->bn_car                 = rx->car.lf.bn;
    d->base_half_spacing_chip = 0.5 * rx->dll->spacing;
    double sc = 0.0, sc2 = 0.0, sk = 0.0, sk2 = 0.0, pk = 0.0, spk = 0.0;
    size_t n_off = 0, n_all = 0;
    size_t n     = 0;
    d->car_slips = d->ho_slips = 0;
    /* The crossings (pi_cross, one definition). */
    for (size_t b = 0; b < n_blk; b++)
      cross[b] = (uint8_t)pi_cross (e_car, b);
    /* The baselines: what "a crossing preceded this change" and "the
       carrier error passed X in the second before it" are read against,
       each in the window a change's attribution reads. */
    {
      const size_t w1 = (size_t)(1.0 / blk_s);
      d->cross_win_frac
          = win_frac (cross, e_car, e_cod, n_blk, w1, blk_s, d->t_track_s);
      /* The lock statistic's own memory, in whole blocks (at least one):
         whether the excursion sits AT the change, not a second before. */
      d->lock_mem_s     = (double)rx->sym_blk / DP_CCSDS_415_SYM;
      const size_t wm   = (size_t)fmax (1.0, round (d->lock_mem_s / blk_s));
      uint8_t     *mark = dp_xmalloc (n_blk);
      for (size_t x = 0; x < 3; x++)
        {
          for (size_t b = 0; b < n_blk; b++)
            mark[b] = (uint8_t)(!isnan (e_car[b])
                                && fabs (360.0 * e_car[b]) > PI_EXC_DEG[x]);
          d->exc_win_frac[x]
              = win_frac (mark, e_car, e_cod, n_blk, w1, blk_s, d->t_track_s);
          d->exc_mem_frac[x]
              = win_frac (mark, e_car, e_cod, n_blk, wm, blk_s, d->t_track_s);
        }
      free (mark);
      d->coast_mem_frac
          = win_frac (coast, e_car, e_cod, n_blk, wm, blk_s, d->t_track_s);
    }
    for (size_t b = 0; b < n_blk; b++)
      {
        const double t = (double)b * blk_s;
        if (isnan (e_car[b]))
          continue;
        const int slip = cross[b];
        if (t < d->t_track_s + 0.5)
          {
            pk = fmax (pk, fabs (360.0 * e_car[b]));
            d->ho_slips += (size_t)slip;
          }
        if (t >= d->t_track_s + 1.0 && t < d->t_track_s + 1.5)
          spk = fmax (spk, fabs (360.0 * e_car[b]));
        if (t >= d->t_track_s + 1.0)
          {
            n_all++;
            if (fabs (e_cod[b]) > 0.5f)
              { /* off the emitter: not this loop's stress */
                n_off++;
                continue;
              }
            d->car_slips += (size_t)slip;
            sc += e_car[b];
            sc2 += (double)e_car[b] * e_car[b];
            sk += e_cod[b];
            sk2 += (double)e_cod[b] * e_cod[b];
            n++;
          }
      }
    d->off_code_frac   = n_all ? (double)n_off / (double)n_all : NAN;
    d->ho_peak_deg     = isnan (d->t_track_s) ? NAN : pk;
    d->steady_peak_deg = isnan (d->t_track_s) ? NAN : spk;
    const double mc = n ? sc / (double)n : NAN, mk = n ? sk / (double)n : NAN;
    d->car_mean_deg = 360.0 * mc;
    d->car_sd_deg
        = n ? 360.0 * sqrt (fmax (sc2 / (double)n - mc * mc, 0.0)) : NAN;
    d->code_mean_chip = mk;
    d->code_sd_chip   = n ? sqrt (fmax (sk2 / (double)n - mk * mk, 0.0)) : NAN;
  }

  if (hist)
    {
      const size_t c = (size_t)((dp_hist_t (*)[2][PQ_N])cell_hist - pi_hist);
      DP_REQUIRE (c < PI_CELLS);
      pi_rule[c][0] = dp_async_dsss_receiver_get_sym_lock_rule (rx);
      pi_rule[c][1] = dp_async_dsss_receiver_get_car_lock_rule (rx);
      pi_rule[c][2] = dp_async_dsss_receiver_get_code_lock_rule (rx);
      pi_rule[c][3] = dp_async_dsss_receiver_get_demod_lock_rule (rx);
      pi_rule[c][4] = dp_async_dsss_receiver_get_demod_sync_lock_rule (rx);
    }

  const size_t trans0 = pi_n_trans;
  /* Every change of the two flags after each was sustained, with its
     attribution (trans_t). Enumerated with the same counter the row's
     totals come from: each call from the last change, whose value is then
     the reference. */
  if (itlm)
    {
      const uint8_t          *fl[2]  = { f_sym, f_cod };
      const int64_t           sus[2] = { s_sym, s_cod };
      const float            *vs[2]  = { v_sym, v_cod };
      const int64_t           tot[2] = { d->sym_tog, d->code_tog };
      const dp_lockdet_rule_t rl[2]
          = { dp_async_dsss_receiver_get_sym_lock_rule (rx),
              dp_async_dsss_receiver_get_code_lock_rule (rx) };
      const size_t w1 = (size_t)(1.0 / blk_s), wh = (size_t)(0.5 / blk_s);
      for (int f = 0; f < 2; f++)
        {
          if (sus[f] < 0)
            continue;
          size_t  from = (size_t)sus[f], seen = 0;
          int64_t at = -1;
          while (dp_ber_lock_transitions (fl[f], data, n_blk, from, &at) > 0
                 && at >= 0)
            {
              const size_t k  = (size_t)at;
              trans_t      tr = { 0 };
              tr.fc = d->fc, tr.esn0 = d->esn0, tr.rate = d->rate;
              tr.seed = seed, tr.flag = f, tr.up = fl[f][k] != 0;
              tr.t_s     = (double)k * blk_s;
              tr.rule    = rl[f];
              tr.on_code = !isnan (e_cod[k]) && fabs (e_cod[k]) <= 0.5f;
              tr.stat    = NAN;
              for (size_t j = k + 1; j-- > 0 && isnan (tr.stat);)
                tr.stat = vs[f][j];
              double mx = 0.0, s2 = 0.0, kx = 0.0;
              size_t m = 0;
              for (size_t j = k > w1 ? k - w1 : 0; j < k; j++)
                {
                  if (isnan (e_car[j]))
                    continue;
                  tr.car_slips += cross[j];
                  mx = fmax (mx, fabs (360.0 * e_car[j]));
                  s2 += 360.0 * 360.0 * (double)e_car[j] * e_car[j];
                  kx = fmax (kx, fabs ((double)e_cod[j]));
                  m++;
                }
              tr.car_max_deg = m ? mx : NAN;
              {
                const size_t wm
                    = (size_t)fmax (1.0, round (d->lock_mem_s / blk_s));
                double mm = 0.0;
                size_t q  = 0;
                for (size_t j = k > wm ? k - wm : 0; j < k; j++)
                  if (!isnan (e_car[j]))
                    {
                      mm = fmax (mm, fabs (360.0 * e_car[j]));
                      q++;
                    }
                tr.car_max_mem_deg = q ? mm : NAN;
                for (size_t j = k > wm ? k - wm : 0; j <= k; j++)
                  tr.coast_mem |= coast[j];
                for (size_t j = k > w1 ? k - w1 : 0; j <= k; j++)
                  tr.coast_1s |= coast[j];
              }
              tr.car_rms_deg   = m ? sqrt (s2 / (double)m) : NAN;
              tr.code_max_chip = m ? kx : NAN;
              tr.evm_db        = NAN;
              tr.draw_evm_db   = NAN; /* the draw's, once it is scored */
              const size_t a   = k > wh ? k - wh : 0;
              const size_t z   = k + wh < n_blk ? k + wh : n_blk - 1;
              if (s_end[a] != SIZE_MAX && s_end[z] != SIZE_MAX
                  && s_gen[a] == gen && s_gen[z] == gen && s_end[z] > s_end[a]
                  && s_end[z] <= ns)
                tr.evm_db
                    = dp_test_evm_db_hard_range (syms, s_end[a], s_end[z], 2);
              if (pi_n_trans == pi_cap_trans)
                {
                  pi_cap_trans = pi_cap_trans ? 2 * pi_cap_trans : 256;
                  pi_trans
                      = realloc (pi_trans, pi_cap_trans * sizeof *pi_trans);
                  DP_REQUIRE (pi_trans != NULL);
                }
              pi_trans[pi_n_trans++] = tr;
              seen++;
              from = k;
            }
          DP_CHECK_MSG ((int64_t)seen == tot[f],
                        "every counted change is attributed");
        }
    }

  const uint64_t n_in = (uint64_t)n_blk * PI_PUSH;
  /* The live carrier (status().doppler_hz, where the emitter is now), not
     get_doppler_hz(), the hand-over's: under a ramp that one is the
     Doppler of tens of seconds ago. */
  d->end_resid_hz = dp_async_dsss_receiver_status (rx).doppler_hz
                    - dp_air_truth (&air, 0, n_in).car_hz;
  d->end_stale_hz = dp_async_dsss_receiver_get_doppler_hz (rx)
                    - dp_air_truth (&air, 0, n_in).car_hz;
  d->false_lock   = rx->state == DP_ASYNC_DSSS_RX_TRACKING
                    && fabs (d->end_resid_hz) >= 0.25 * DP_CCSDS_415_SYM;
  d->pulled_in    = rx->state == DP_ASYNC_DSSS_RX_TRACKING
                    && fabs (d->end_resid_hz) < d->base_pullin_hz;

  /* The error-rate window (async-dsss-receiver.md, "The error-rate
     window"): it opens at the latest of the five flags' sustained times,
     inside DP_CCSDS_415_LOCK_S of arrival (the draw's start); a draw outside
     it is "not locked in 20 s" and is never scored. The block's end is where
     the window opens, in the symbols of the track that is current at the end
     (s_end, s_gen). */
  d->t_lock_s = d->edge_hz = d->budget_s = NAN;
  d->lock20 = d->unaligned_lock = 0;
  d->early_lock                 = -1;
  size_t lock_sym               = SIZE_MAX;
  {
    const unsigned char *fl[DP_S415_N_FLAGS]
        = { f_sym, f_cod, f_x[0], f_x[1], f_x[2] };
    const int64_t s5
        = dp_ber_lock_all (fl, DP_S415_N_FLAGS, n_blk, PI_SUSTAIN, 0.9,
                           (size_t)(DP_CCSDS_415_LOCK_S / blk_s), NULL);
    if (s5 >= 0)
      {
        d->lock20   = 1;
        d->t_lock_s = (double)s5 * blk_s;
        if (s_gen[s5] == gen && s_end[s5] != SIZE_MAX)
          lock_sym = s_end[s5];
      }
  }
  /* The slip split (draw_t): the same crossings (cross[]) and the same
     on-code filter as car_slips, cut at the declared lock. */
  d->slips_pre = d->slips_post = 0;
  d->net_rev_post = d->net_pre = 0;
  d->post_s                    = NAN;
  if (d->lock20 && !isnan (d->t_track_s))
    {
      pi_d10_split (e_car, e_cod, n_blk, blk_s, d->t_track_s, d->t_lock_s, d);
      if (!pi_no_emitter && !pi_expect_broken)
        pi_forced_slip (e_car, e_cod, n_blk, blk_s, d);
    }
  /* The analytic budget, as a check where it predicts: a hand-over inside
     the loop's worst-start edge. A window that opens before the hand-over
     plus the budget is a flag that declared before its loops settled; it
     is a detector finding, and the window stays the observed one. */
  /* Not on a control: its claims are not asserted, and an opened loop's
     mean loop never settles, so the edge's bisection would run every trial
     to the cap. */
  if (!isnan (d->ho_err_hz) && !isnan (d->t_track_s) && !pi_expect_broken
      && !pi_no_emitter)
    {
      d->edge_hz = hb_edge_hz (fc, esn0, d->bn_car);
      if (fabs (d->ho_err_hz) <= d->edge_hz && rx->rx)
        {
          d->budget_s = (double)dp_ber_settle_syms (rx->rx->l.timing.bn,
                                                    rx->rx->l.bn_carrier)
                        / DP_CCSDS_415_SYM;
          if (d->lock20)
            d->early_lock = d->t_lock_s < d->t_track_s + d->budget_s;
        }
    }

  /* The error rate of the current track, against the payload as each
     symbol carried it, from the window's start to the draw's end. The
     meter aligns once, there; a failure is the verdict unaligned_lock. */
  d->evm_db = d->m2m4_db = NAN;
  /* Where the scoring takes its reference (#3602). With the code-only
     reference on, the receiver resolves its own polarity at its first
     declaration and flips its outputs from there, so a marker placed
     before it reads the unresolved sense and counts the resolved stream
     after it as inverted. The start marker is therefore placed from the
     later of the lock and the declaration; a draw with the reference on
     that never declares is scored from the lock and fails (undeclared).
     With the reference off the receiver never flips, and the lock is the
     reference as before. */
  d->ref_on           = dp_async_dsss_receiver_get_window_len (rx) > 0;
  d->decl_sym         = decl_sym;
  d->t_decl_s         = decl_blk < 0 ? NAN : (double)(decl_blk + 1) * blk_s;
  d->scored_from_decl = d->ref_on && decl_sym != SIZE_MAX;
  d->undeclared = d->ref_on && lock_sym != SIZE_MAX && !d->scored_from_decl;
  d->inverted   = 0;
  const size_t from_sym
      = d->scored_from_decl && lock_sym != SIZE_MAX && decl_sym > lock_sym
            ? decl_sym
            : lock_sym;
  if (lock_sym != SIZE_MAX && rx->state == DP_ASYNC_DSSS_RX_TRACKING
      && first_in != SIZE_MAX)
    {
      d->unaligned_lock = 1;
      long base         = dp_air_truth (&air, 0, first_in).symbol - 60;
      if (base < 0)
        base = 0;
      const size_t n_truth = (size_t)(secs * DP_CCSDS_415_SYM) + 1000;
      uint8_t     *truth   = dp_xmalloc (n_truth);
      for (size_t i = 0; i < n_truth; i++)
        {
          const int bit = dp_air_symbol_bit (&air, 0, base + (long)i);
          truth[i]      = (uint8_t)(bit > 0);
        }
      const size_t guard = (size_t)DP_BER_LAG_SPAN + DP_BER_SYNC_SYMS;
      if (from_sym + 2 * guard + 500 < ns)
        {
          dp_ber_marker_t mk = { NULL, DP_BER_SYNC_SYMS, 0, 0, 0 };
          size_t          at = dp_ber_marker_place (
              truth, n_truth, syms, ns, 2, from_sym + DP_BER_LAG_SPAN, 0,
              DP_BER_LAG_SPAN, DP_BER_SYNC_PFA, 1);
          mk.t0            = at == SIZE_MAX ? n_truth : at;
          dp_ber_sync_t sy = dp_ber_sync (syms, ns, truth, n_truth, &mk, 2,
                                          DP_BER_LAG_SPAN, DP_BER_SYNC_PFA);
          if (sy.ok)
            {
              d->aligned        = 1;
              d->unaligned_lock = 0;
              /* The resolver's promise: from its declaration the symbols
                 read the transmitted bits' own sense, the start's sync
                 phase near 0 (a 1 - 2b map). Near pi it declared wrong. */
              d->inverted = d->scored_from_decl && cos (sy.phase) < 0.0;
              /* A slip is a different alignment at the end; an end the
                 sync cannot place is judged on its tail under the start's
                 alignment (pi_end_verdict). */
              unsigned long tail_err;
              pi_end_verdict (syms, ns, truth, n_truth, &mk, &sy, esn0, 0,
                              &d->end_unsynced, &d->slipped, &tail_err);
              const long   end_rx_at    = pi_end_rx_at;
              const int    end_rx_ok    = pi_end_rx_ok;
              const double end_rx_phase = pi_end_rx_phase;
              if (!pi_no_emitter && !pi_expect_broken)
                if (!d->slipped && !d->end_unsynced)
                  pi_end_controls (syms, ns, truth, n_truth, &mk, &sy, esn0,
                                   d->slipped, d->end_unsynced);
              const long   lo_e = (long)(mk.t0 + mk.n) - sy.lag;
              const size_t lo   = (lo_e > 0 && (size_t)lo_e > from_sym)
                                      ? (size_t)lo_e
                                      : from_sym;
              dp_ber_t     acc;
              dp_ber_init (&acc, 2, ULONG_MAX);
              dp_ber_score (&acc, syms, lo, ns, truth, n_truth, &mk, &sy);
              d->errors = acc.errors;
              d->scored = acc.symbols;
              if (pi_windows)
                {
                  size_t h0 = SIZE_MAX;
                  for (size_t b = 0; b < n_blk && h0 == SIZE_MAX; b++)
                    if (s_gen[b] == gen && s_end[b] != SIZE_MAX)
                      h0 = s_end[b];
                  /* Scored from the declaration, the stretch before it
                     carries a sense the receiver has not resolved: it is
                     read in ONE sense for the whole stretch, the one with
                     the fewer errors over it, as a deframer searching for
                     its marker in both would (the payload trial's
                     pre_decl), and every symbol from the declaration in
                     the declared sense. One sense a stretch, not a
                     minimum a window, which would cap each window at
                     half and fold real timing errors down. pre_sense:
                     "up" the declared sense, "inv" its opposite, "none"
                     no stretch (scored from the lock, or a declaration
                     at or before the hand-over). */
                  dp_ber_sync_t sy_pre    = sy;
                  const char   *pre_sense = "none";
                  const size_t  pre_end
                      = d->scored_from_decl && h0 != SIZE_MAX && decl_sym > h0
                            ? (decl_sym < ns ? decl_sym : ns)
                            : 0;
                  if (pre_end)
                    {
                      dp_ber_sync_t sy_inv = sy;
                      sy_inv.phase         = sy.phase + M_PI;
                      dp_ber_t eu, ei;
                      dp_ber_init (&eu, 2, ULONG_MAX);
                      dp_ber_init (&ei, 2, ULONG_MAX);
                      dp_ber_score (&eu, syms, h0, pre_end, truth, n_truth,
                                    &mk, &sy);
                      dp_ber_score (&ei, syms, h0, pre_end, truth, n_truth,
                                    &mk, &sy_inv);
                      if (ei.errors < eu.errors)
                        sy_pre = sy_inv;
                      pre_sense = ei.errors < eu.errors ? "inv" : "up";
                      dp_ber_free (&eu);
                      dp_ber_free (&ei);
                    }
                  printf ("# windows fc %.1f esn0 %g rate %g seed %u "
                          "lock_sym %zu h0 %zu decl_sym %zu pre_sense %s "
                          "w %zu:",
                          fc / 1e9, esn0, rate_mag, (unsigned)seed, lock_sym,
                          h0, pre_end, pre_sense, pi_windows);
                  for (size_t k = 0; h0 != SIZE_MAX && k < PI_WINDOWS_N; k++)
                    {
                      const size_t a = h0 + k * pi_windows;
                      if (a + pi_windows > ns)
                        break;
                      const size_t z   = a + pi_windows;
                      const size_t cut = pre_end < a   ? a
                                         : pre_end > z ? z
                                                       : pre_end;
                      dp_ber_t     w;
                      dp_ber_init (&w, 2, ULONG_MAX);
                      if (cut > a)
                        dp_ber_score (&w, syms, a, cut, truth, n_truth, &mk,
                                      &sy_pre);
                      if (z > cut)
                        dp_ber_score (&w, syms, cut, z, truth, n_truth, &mk,
                                      &sy);
                      printf (" %lu", (unsigned long)w.errors);
                      dp_ber_free (&w);
                    }
                  printf ("\n");
                  /* The same windows and events on the capture's clock: a
                     symbol's time is the stamp of the call that emitted it
                     (block b's first sample, b PI_PUSH / fs), the stamp
                     the receiver's own once-a-call probes carry. */
                  /* The same windows against the truth's own sense: the
                     start's lag with no rotation, so a symbol is right
                     when it reads the library's 1 - 2b map of its bit. The
                     scoring above de-rotates by the start marker's phase,
                     which takes either sense there. */
                  dp_ber_sync_t sy0 = sy;
                  sy0.phase         = 0.0;
                  printf ("# abs_windows seed %u:", (unsigned)seed);
                  for (size_t k = 0; h0 != SIZE_MAX && k < PI_WINDOWS_N; k++)
                    {
                      const size_t a = h0 + k * pi_windows;
                      if (a + pi_windows > ns)
                        break;
                      dp_ber_t w;
                      dp_ber_init (&w, 2, ULONG_MAX);
                      dp_ber_score (&w, syms, a, a + pi_windows, truth,
                                    n_truth, &mk, &sy0);
                      printf (" %lu", (unsigned long)w.errors);
                      dp_ber_free (&w);
                    }
                  printf ("\n");
                  printf ("# windows_t seed %u:", (unsigned)seed);
                  for (size_t k = 0; h0 != SIZE_MAX && k < PI_WINDOWS_N; k++)
                    {
                      const size_t a = h0 + k * pi_windows;
                      if (a + pi_windows > ns)
                        break;
                      printf (" %.4f", pi_sym_time (s_end, s_gen, gen, n_blk,
                                                    a, blk_s));
                    }
                  printf ("\n");
                  const long st_rx = (long)mk.t0 - sy.lag;
                  printf (
                      "# markers seed %u: lock_s %.4f start_sym %ld "
                      "start_s %.4f end_sym %ld end_s %.4f end_ok %d "
                      "end_slipped %d pol_k %zu pol_sign_frac %g "
                      "start_phase_deg %.1f end_phase_deg %.1f\n",
                      (unsigned)seed, d->t_lock_s, st_rx,
                      pi_sym_time (s_end, s_gen, gen, n_blk, (size_t)st_rx,
                                   blk_s),
                      end_rx_at,
                      end_rx_at < 0 ? NAN
                                    : pi_sym_time (s_end, s_gen, gen, n_blk,
                                                   (size_t)end_rx_at, blk_s),
                      end_rx_ok, d->slipped, rx->ref_k,
                      (double)DP_ASYNC_DSSS_RX_REF_SIGN_FRAC,
                      sy.phase * 180.0 / M_PI, end_rx_phase * 180.0 / M_PI);
                  /* The code-only windows as the stream carries them:
                     syms[i] is air symbol base + i + lag, code-only when
                     its frame position is under the window's length. */
                  printf ("# code_windows_t seed %u:", (unsigned)seed);
                  for (size_t i = 0; i < ns;)
                    {
                      const long q = base + (long)i + sy.lag;
                      if (q < 0
                          || q % DP_CCSDS_415_FRAME_SYM
                                 >= DP_CCSDS_415_CODE_ONLY_SYM)
                        {
                          i++;
                          continue;
                        }
                      const size_t i0 = i;
                      while (i < ns
                             && (base + (long)i + sy.lag)
                                        % DP_CCSDS_415_FRAME_SYM
                                    < DP_CCSDS_415_CODE_ONLY_SYM)
                        i++;
                      printf (
                          " %.4f-%.4f",
                          pi_sym_time (s_end, s_gen, gen, n_blk, i0, blk_s),
                          pi_sym_time (s_end, s_gen, gen, n_blk, i - 1,
                                       blk_s));
                    }
                  printf ("\n");
                }
              d->evm_db  = dp_test_evm_db_hard (syms + lo, ns - lo);
              d->m2m4_db = dp_test_m2m4_snr_db (syms + lo, ns - lo);
              dp_ber_free (&acc);
            }
        }
      free (truth);
    }
  for (size_t i = trans0; i < pi_n_trans; i++)
    {
      pi_trans[i].draw_evm_db = d->evm_db;
      pi_trans[i].false_lock  = d->false_lock;
    }
  if (cell_hist)
    {
      for (int v = 0; v < 2; v++)
        {
          dp_hist_t *into = cell_hist + ((d->false_lock || v) ? PQ_N : 0);
          for (int q = 0; q < PQ_N; q++)
            {
              into[q].under += draw_hist[v][q].under;
              into[q].over += draw_hist[v][q].over;
              for (size_t k = 0; k < draw_hist[v][q].nb; k++)
                into[q].c[k] += draw_hist[v][q].c[k];
            }
        }
    }
  d->works      = pi_works (d);
  d->data_ended = dp_air_data_ended (&air);

  if (itlm)
    {
      (void)dp_async_dsss_receiver_set_telemetry (rx, NULL, NULL, 1);
      dp_tlm_destroy (itlm);
    }
  free (recs);
  free (e_car);
  free (e_cod);
  free (v_sym);
  free (v_cod);
  free (s_end);
  free (s_gen);
  free (cross);
  free (coast);
  {
    const int64_t sp = dp_ber_lock_symbol (f_pull, n_blk, PI_SUSTAIN, 0.9);
    d->t_pull_s      = sp >= 0 ? (double)sp * (double)PI_PUSH / pi_fs : NAN;
  }
  free (f_pull);
  /* The controls' verdicts (C12), one line a draw, stderr. */
  if (pi_no_emitter)
    {
      const int any = !isnan (d->t_sym_s) || !isnan (d->t_code_s)
                      || !isnan (d->t_car_s) || !isnan (d->t_demod_s)
                      || !isnan (d->t_sync_s);
      fprintf (stderr,
               "control no-emitter %.1f GHz %.1f dB seed %u bn %.4g: "
               "%s\n",
               fc / 1e9, esn0, seed, d->bn_car,
               any ? "FAIL, a flag sustains on noise"
                   : "PASS, no flag sustains");
      DP_CHECK_MSG (!any, "control: no flag sustains on the noise alone");
    }
  if (pi_expect_broken)
    {
      /* Which term of "works" refuses it, the first that does. */
      const char *why
          = isnan (d->t_sym_s)     ? "the symbol flag never sustains"
            : isnan (d->t_code_s)  ? "the code flag never sustains"
            : isnan (d->t_car_s)   ? "the carrier flag never sustains"
            : isnan (d->t_demod_s) ? "the demod carrier flag never sustains"
            : isnan (d->t_sync_s)  ? "the sync flag never sustains"
            : d->sym_tog || d->code_tog || d->car_tog || d->dem_tog
                    || d->syn_tog
                ? "a flag changes over the data"
            : d->slipped || d->end_unsynced ? "the data slips or loses sync"
            : d->false_lock                 ? "a false lock"
                                            : "a flag is down at the end";
      fprintf (stderr,
               "control %s %.1f GHz %.1f dB seed %u bn %.4g (pull-in %.4g "
               "Hz): %s%s%s; code %s, symbol %s, SER %lu / %lu\n",
               pi_carrier_null ? "carrier-null" : "opened-loop", fc / 1e9,
               esn0, seed, d->bn_car, d->base_pullin_hz,
               d->works ? "FAIL, it works" : "PASS, it does not work",
               d->works ? "" : ": ", d->works ? "" : why,
               isnan (d->t_code_s) ? "never sustains" : "sustains",
               isnan (d->t_sym_s) ? "never sustains" : "sustains", d->errors,
               d->scored);
      DP_CHECK_MSG (!d->works, "control: the broken receiver does not work");
      if (pi_carrier_null)
        DP_CHECK_MSG (isnan (d->t_code_s) && isnan (d->t_sym_s),
                      "control: with the carrier at the null the code and "
                      "symbol flags never sustain");
    }
  free (f_sym);
  free (f_cod);
  for (int k = 0; k < 3; k++)
    free (f_x[k]);
  free (data);
  free (x);
  free (syms);
  free (tmp);
  free (pay);
  dp_air_free (&air);
  free (lv_truth);
  dp_ber_free (&lv_acc);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}

/* The draw row's section and header, the sweep's and a capture's. */
#define PI_ROW_HEAD                                                           \
  "# pullin\nfc_ghz,esn0_db,rate_hz_s,seed,f0_hz,"                            \
  "frame_off,ho_err_hz,ho_src,seed_err_hz,seed_code_chip,seed_t_s,"           \
  "ho_code_chip,ho_age_s,t_track_s,t_sym_s,t_code_s,sym_tog,"                 \
  "sym_tog1_s,code_tog,code_tog1_s,car_tog,demod_tog,sync_tog,car_last_s,"    \
  "demod_last_s,sync_last_s,car_up_end,demod_up_end,sync_up_end,"             \
  "end_resid_hz,false_lock,"                                                  \
  "aligned,slipped,end_unsynced,errors,scored,evm_db,m2m4_db,works,car_mean_" \
  "deg,"                                                                      \
  "car_sd_deg,code_mean_chip,code_sd_chip,car_slips,ho_slips,cross_win_frac," \
  "exc30_win_frac,exc45_win_frac,exc60_win_frac,lock_mem_s,"                  \
  "exc30_mem_frac,exc45_mem_frac,exc60_mem_frac,coast_mem_frac,"              \
  "off_code_frac,"                                                            \
  "ho_peak_deg,steady_peak_deg,base_lag_deg,base_sd_deg,base_ho_deg,"         \
  "base_row_hz,base_half_sample_chip,base_unamb_hz,base_pullin_hz,"           \
  "base_half_spacing_chip,bn_car,win_natural_frac,"                           \
  "t_car_s,pulled_in,t_pull_s,t_demod_s,t_sync_s,t_lock_s,lock20,"            \
  "unaligned_lock,edge_hz,budget_s,early_lock,fine_err_hz,fine_snr_db,"       \
  "fine_n,slips_pre,slips_post,net_rev_post,post_s,ref_on,"                   \
  "scored_from_decl,t_decl_s,undeclared,inverted\n"

static void
emit_row (const draw_t *d, uint32_t seed)
{
  printf (
      "%.1f,%.1f,%.0f,%u,%.1f,%zu,%.2f,%d,%.2f,%.4f,%.4f,%.4f,%.4f,%."
      "4f,%.4f,%.4f,%lld,%.4f,"
      "%lld,%.4f,%lld,%lld,%lld,%.4f,%.4f,%.4f,%d,%d,%d,%.1f,%d,%d,%d,%d,%lu,%"
      "lu,%"
      ".3f,%.3f,%d,%.3f,%.3f,%.4f,%.4f,"
      "%zu,%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%.2f,"
      "%.3f,%.3f,%.3f,"
      "%.3f,%.4f,%.2f,%.2f,%.4f,%.4f,%.4f,"
      "%.4f,%d,%.4f,%.4f,%.4f,%.4f,%d,%d,%.2f,%.4f,%d,%.3f,%.2f,%zu,%zu,%zu,"
      "%ld,%.3f,%d,%d,%.4f,%d,%d\n",
      d->fc / 1e9, d->esn0, d->rate, seed, d->f0, d->frame_off, d->ho_err_hz,
      d->ho_src, d->seed_err_hz, d->seed_code_chip, d->seed_t_s,
      d->ho_code_chip, d->ho_age_s, d->t_track_s, d->t_sym_s, d->t_code_s,
      (long long)d->sym_tog, d->sym_tog1_s, (long long)d->code_tog,
      d->code_tog1_s, (long long)d->car_tog, (long long)d->dem_tog,
      (long long)d->syn_tog, d->car_last_s, d->dem_last_s, d->syn_last_s,
      d->car_up_end, d->dem_up_end, d->syn_up_end, d->end_resid_hz,
      d->false_lock, d->aligned, d->slipped, d->end_unsynced, d->errors,
      d->scored, d->evm_db, d->m2m4_db, d->works, d->car_mean_deg,
      d->car_sd_deg, d->code_mean_chip, d->code_sd_chip, d->car_slips,
      d->ho_slips, d->cross_win_frac, d->exc_win_frac[0], d->exc_win_frac[1],
      d->exc_win_frac[2], d->lock_mem_s, d->exc_mem_frac[0],
      d->exc_mem_frac[1], d->exc_mem_frac[2], d->coast_mem_frac,
      d->off_code_frac, d->ho_peak_deg, d->steady_peak_deg, d->base_lag_deg,
      d->base_sd_deg, d->base_ho_deg, d->base_row_hz, d->base_half_sample_chip,
      d->base_unamb_hz, d->base_pullin_hz, d->base_half_spacing_chip,
      d->bn_car, d->win_n ? (double)d->win_natural / (double)d->win_n : NAN,
      d->t_car_s, d->pulled_in, d->t_pull_s, d->t_demod_s, d->t_sync_s,
      d->t_lock_s, d->lock20, d->unaligned_lock, d->edge_hz, d->budget_s,
      d->early_lock, d->fine_err_hz, d->fine_snr_db, d->fine_n, d->slips_pre,
      d->slips_post, d->net_rev_post, d->post_s, d->ref_on,
      d->scored_from_decl, d->t_decl_s, d->undeclared, d->inverted);
}

static int
cmp_dbl (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

static void
print_cell (const draw_t *ds, size_t n)
{
  size_t        works = 0, acq = 0, fl = 0, al = 0, slip = 0, unsync = 0;
  size_t        slip_fine = 0, n_fine = 0; /* post-lock slips by source */
  size_t        late = 0, unal = 0, early = 0;
  unsigned long err = 0, sc = 0;
  double        t[PI_DRAWS * 4];
  size_t        nt = 0;
  for (size_t i = 0; i < n; i++)
    {
      works += (size_t)ds[i].works;
      acq += !isnan (ds[i].t_sym_s) && !isnan (ds[i].t_code_s);
      fl += (size_t)ds[i].false_lock;
      al += (size_t)ds[i].aligned;
      late += (size_t)!ds[i].lock20;
      unal += (size_t)ds[i].unaligned_lock;
      early += (size_t)(ds[i].early_lock == 1);
      slip += (size_t)(ds[i].aligned && ds[i].slipped);
      n_fine += (size_t)(ds[i].ho_src == DP_ASYNC_DSSS_RX_HO_FINE);
      slip_fine += (size_t)(ds[i].aligned && ds[i].slipped
                            && ds[i].ho_src == DP_ASYNC_DSSS_RX_HO_FINE);
      unsync += (size_t)(ds[i].aligned && ds[i].end_unsynced);
      if (ds[i].aligned && !ds[i].slipped)
        {
          err += ds[i].errors;
          sc += ds[i].scored;
        }
      if (!isnan (ds[i].t_sym_s) && nt < sizeof t / sizeof *t)
        t[nt++] = ds[i].t_sym_s;
    }
  qsort (t, nt, sizeof *t, cmp_dbl);
  double wl, wh;
  dp_wilson ((double)works, (double)n, &wl, &wh);
  const dp_ber_ci_t ci = dp_ber_ci (err, sc, 0.95);
  const double      loss
      = sc && err
            ? ds[0].esn0 - dp_ber_esn0_db_for_ser (2, (double)err / (double)sc)
            : NAN;
  dp_say (
      "  %.1f GHz %4.1f dB %+4.0f Hz/s works %2zu/%zu [%.2f, "
      "%.2f], acquired %zu, false %zu; lock %.2f/%.2f/%.2f s; not locked "
      "in %.0f s %zu, unaligned at lock %zu, early lock %zu; aligned "
      "%zu, slipped %zu, end unsynced %zu; SER %.2e [%.2e, %.2e] (%lu/%lu), "
      "loss %.2f dB\n",
      ds[0].fc / 1e9, ds[0].esn0, fabs (ds[0].rate), works, n, wl, wh, acq, fl,
      nt ? t[nt / 2] : NAN, nt ? t[(size_t)(0.9 * (double)nt)] : NAN,
      nt ? t[nt - 1] : NAN, DP_CCSDS_415_LOCK_S, late, unal, early, al, slip,
      unsync, ci.p_hat, ci.lo, ci.hi, err, sc, loss);
  /* Post-lock slips by the hand-over's source: the fine estimate's, and
     the fallback's (CarrierAcquisition's or the seed's). */
  dp_say ("    hand-over: fine %zu of %zu; slipped after lock: fine %zu, "
          "fallback %zu\n",
          n_fine, n, slip_fine, slip - slip_fine);
  /* The stretch between the lock and the polarity declaration (#3602):
     the receiver reports locked and delivers symbols in a sense it has
     not yet resolved. Printed for the contract's owner, not asserted. */
  double dt[PI_DRAWS * 4];
  size_t ndt = 0, from_decl = 0, undecl = 0, inv = 0, ref_on = 0;
  for (size_t i = 0; i < n; i++)
    {
      ref_on += (size_t)ds[i].ref_on;
      from_decl += (size_t)ds[i].scored_from_decl;
      undecl += (size_t)ds[i].undeclared;
      inv += (size_t)ds[i].inverted;
      if (ds[i].scored_from_decl && ds[i].lock20
          && ndt < sizeof dt / sizeof *dt)
        dt[ndt++] = ds[i].t_decl_s - ds[i].t_lock_s;
    }
  qsort (dt, ndt, sizeof *dt, cmp_dbl);
  printf ("# decl fc %.1f esn0 %g rate %g: reference on %zu of %zu; scored "
          "from the declaration %zu, from the lock %zu; undeclared %zu; "
          "inverted after the declaration %zu; declaration less lock over "
          "%zu draws: median %.4f s, worst %.4f s\n",
          ds[0].fc / 1e9, ds[0].esn0, fabs (ds[0].rate), ref_on, n, from_decl,
          n - from_decl, undecl, inv, ndt, ndt ? dt[ndt / 2] : NAN,
          ndt ? dt[ndt - 1] : NAN);
}

/* 415.1-B-1 §7.4.1 in every cell. Its form depends on what the cell's
   draws can say:
     demonstrate  the whole sweep (PI_DRAWS draws): the Wilson 95% LOWER
                  limit at or above PI_ACQ_P -- the claim shown;
     regression   --check (one draw) or a shard (part of a cell): the
                  UPPER limit at or above PI_ACQ_P -- not refuted, which a
                  receiver acquiring half the time also passes most runs,
                  so the line says it cannot demonstrate the claim.
   A cell that cannot demonstrate it fails the sweep: it is a gap, recorded
   with its issue, never relabeled "not refuted". */
static void
check_acq (const draw_t *ds, size_t n, int demonstrate, int emit)
{
  size_t pn = 0;
  for (size_t i = 0; i < n; i++)
    pn += !isnan (ds[i].t_code_s) && ds[i].t_code_s <= PI_ACQ_S;
  double pl, ph;
  dp_wilson ((double)pn, (double)n, &pl, &ph);
  if (!emit)
    dp_say (
        "    415.1-B-1 §7.4.1: PN lock within %.0f s %zu/%zu [%.3f, "
        "%.3f] against %.2f: %s\n",
        PI_ACQ_S, pn, n, pl, ph, PI_ACQ_P,
        demonstrate
            ? (pl >= PI_ACQ_P ? "DEMONSTRATED" : "NOT DEMONSTRATED (a gap)")
            : (ph >= PI_ACQ_P ? "not refuted (a regression check: "
                                "this run cannot demonstrate the claim)"
                              : "REFUTED"));
  if (demonstrate)
    DP_CHECK_MSG (pl >= PI_ACQ_P,
                  "415.1-B-1 §7.4.1: PN lock within 20 s at probability 0.9 "
                  "is demonstrated (Wilson 95% lower limit)");
  else
    DP_CHECK_MSG (ph >= PI_ACQ_P,
                  "415.1-B-1 §7.4.1: PN lock within 20 s at probability 0.9 "
                  "is not refuted (a regression check)");
}

/* The contract's cells: 10 dB, static, the receiver as built. */
static void
check_cell (const draw_t *ds, size_t n)
{
  if (ds[0].esn0 < 10.0 || ds[0].rate != 0.0)
    return;
  unsigned long err = 0, sc = 0;
  for (size_t i = 0; i < n; i++)
    {
      DP_CHECK_MSG (ds[i].works, "at 10 dB static every draw's link works");
      /* The error-rate window's two terms in "works", on a draw that
         works: the same draw not locked inside the allocation, or
         unaligned at its lock, does not. */
      draw_t late = ds[i], unal = ds[i];
      late.lock20  = 0;
      unal.aligned = 0;
      DP_CHECK_MSG (!pi_works (&late), "a link not locked in 20 s does not "
                                       "work, whatever its flags read");
      DP_CHECK_MSG (!pi_works (&unal), "a link the meter cannot align at its "
                                       "lock does not work");
      DP_CHECK_MSG (ds[i].aligned, "and aligns at the start");
      DP_CHECK_MSG (!ds[i].undeclared,
                    "with the code-only reference on, it declares its "
                    "polarity inside its window (#3602)");
      DP_CHECK_MSG (!ds[i].inverted,
                    "and from the declaration its symbols agree with the "
                    "transmitted bits (#3602)");
      DP_CHECK_MSG (!ds[i].slipped, "and holds that alignment to the end "
                                    "marker, about 0.2 s before the end "
                                    "(doppler#3294)");
      DP_CHECK_MSG (!ds[i].end_unsynced, "and the meter syncs at the end");
      err += ds[i].errors;
      sc += ds[i].scored;
    }
  const dp_ber_ci_t ci = dp_ber_ci (err, sc, 0.95);
  /* The claim is resolvable only where the symbols scored can put the
     interval under the bound at all: with no errors the 95% upper end is
     about 3 / sc, so the claim needs sc > 3 / bound. At 10 dB that is
     about 3,900 symbols; at 20 dB the bound is 6.8e-24 and no run is long
     enough, so the line says so and asserts nothing. */
  const double bound
      = dp_ber_theory_ser (2, pow (10.0, (ds[0].esn0 - PI_MARGIN_DB) / 10.0));
  /* In --check the cell is one whose bound a 20 s draw resolves (10 dB,
     about 3,900 symbols): scoring fewer, e.g. a lock that came late, would
     drop the claim to a print and leave the check green on nothing. */
  if (pi_check)
    DP_CHECK_MSG (sc > 0 && 3.0 / (double)sc < bound,
                  "--check scores enough symbols to resolve its error-rate "
                  "claim");
  if (sc > 0 && 3.0 / (double)sc >= bound)
    dp_say ("  %.1f GHz %4.1f dB: the error-rate claim needs %.2e symbols "
            "to resolve its bound (%.2e), %lu scored: not asserted\n",
            ds[0].fc / 1e9, ds[0].esn0, 3.0 / bound, bound, sc);
  else
    DP_CHECK_MSG (sc > 0 && ci.hi < bound,
                  "its error rate is under the bound's PI_MARGIN_DB lower");
}

/* The carrier lock's count, read independently of the formula that sized
   it. dp_async_dsss_receiver_carrier_lock_n_noncoh() takes the count from
   dp_det_ratio_pd()'s Gil-Pelaez inversion under a model (Gaussian jitter,
   independent term to term). This reads the two rates the count is sized
   for off the shipped object instead: carrier_nda, closed at the rule's
   bandwidth with the receiver's unit denominator and block lock, fed one
   window sum an update (unit noise plus, on signal, a static carrier at
   amplitude sqrt(gamma)). On noise alone the share of blocks whose ratio
   clears the threshold is the false-alarm rate, set for
   DP_ASYNC_DSSS_RX_CAR_LOCK_PFA; on signal at the floor the share that does
   not is the miss rate, sized for 1 - DP_ASYNC_DSSS_RX_CAR_LOCK_PD. The loop's
   own jitter (correlated term to term, which the model does not assume) is
   measured beside it. The data is left out: I^2 - Q^2 and I^2 + Q^2 are
   unchanged by z -> -z, so a BPSK symbol cannot move either sum. */
#define PI_CL_BLOCKS 200000u
/* The long noise-only read a carrier the false-alarm rate is asserted on. The
   loop on noise turns a change of rounding, so a change of compiler, into
   another independent read: whatever the seed, the check has to pass on any
   read of a right rate. So its interval is one such a read leaves with
   probability PI_CL_FALSE a run, both carriers together. 2,000 hits are
   expected at 1e-3, and it takes 1,776 to 2,224.
   What it must refuse is a rate PI_CL_OFF times off, either way: 2,600 hits
   on average, or 1,538 with a spread of 39, 6 spreads or more outside. */
#define PI_CL_LONG 2000000u
#define PI_CL_FALSE 1e-6
#define PI_CL_OFF 1.3
#define PI_SEG_MAX 16u /* --design's segment counts tried */
#define PI_CL_BOOT                                                            \
  64u /* blocks: the denominator's average and the loop settle */
typedef struct
{
  uint32_t n;       /* the count the receiver is built with          */
  double   thresh;  /* the block lock's threshold on R               */
  size_t   blocks;  /* blocks read on each population                */
  size_t   exceed;  /* noise-alone blocks over the threshold         */
  size_t   miss;    /* signal blocks at or under it                  */
  double   var_rad; /* the loop's measured phase variance, rad^2     */
  size_t   off[2];  /* exceed, were the threshold set for a false-alarm rate
                       PI_CL_OFF times the lock's, and 1 / PI_CL_OFF    */
} pi_cl_t;

static int
pi_car_lock_read (const dp_carrier_nda_state_t *rxc, uint32_t n, uint64_t seed,
                  size_t n_blocks, int noise_only, pi_cl_t *out)
{
  /* The receiver's own carrier loop's configuration (R2): its bandwidth,
     damping, order, unit denominator and block lock's pfa, read off the
     loop create() built, so a change there reaches this instrument. What
     differs is the update: one window sum a call here, so the loop's
     transport delay is one update (the receiver's is 1 to
     DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(segments), 1.75 at 4 segments). */
  const double gamma = rxc->den_gamma, bn = rxc->bn;
  pi_cl_t      r = { n, 0.0, n_blocks, 0, 0, NAN, { 0, 0 } };
  const double off_t[2]
      = { dp_det_ratio_threshold (rxc->blk_pfa * PI_CL_OFF, (int)n),
          dp_det_ratio_threshold (rxc->blk_pfa / PI_CL_OFF, (int)n) };
  const float amp    = dp_awgn_amplitude_for_snr (0.0f, 1.0f); /* unit noise */
  dp_awgn_state_t *g = dp_awgn_create (seed, amp);
  DP_REQUIRE (g != NULL);
  double e2 = 0.0;
  size_t ne = 0;
  for (int sig = 0; sig < (noise_only ? 1 : 2); sig++)
    {
      dp_carrier_nda_state_t *c
          = dp_carrier_nda_create (bn, rxc->zeta, 0.0, 8, 1, rxc->m);
      DP_REQUIRE (c != NULL);
      DP_REQUIRE (dp_carrier_nda_set_denominator (c, rxc->den_alpha, gamma)
                      == DP_OK
                  && dp_carrier_nda_set_block_lock (c, n, rxc->blk_pfa, 1, 1)
                         == DP_OK);
      r.thresh = dp_carrier_nda_get_block_thresh (c);
      /* A static carrier, 0.3 rad off the NCO's start: the loop pulls it
         in over the boot. */
      const double a         = sig ? sqrt (gamma) : 0.0;
      const float _Complex s = (float)a * cexpf (I * 0.3f);
      float _Complex w[1];
      size_t blocks = 0;
      for (size_t u = 0; blocks < n_blocks; u++)
        {
          DP_REQUIRE (dp_awgn_generate (g, 1, w, 1) == 1);
          const float _Complex x = s + w[0];
          const float _Complex z = dp_carrier_nda_wipeoff (c, x);
          dp_carrier_nda_update (c, z, 1.0);
          if (u < (size_t)PI_CL_BOOT * n) /* whole blocks, past the boot */
            continue;
          if (sig)
            {
              /* The NCO's phase against the carrier: z = x conj(lo), so
                 the signal's share of z is s z / x; modulo pi (M = 2). */
              double e = carg (z) - carg (x) + 0.3;
              e        = e - M_PI * floor (e / M_PI + 0.5);
              e2 += e * e;
              ne++;
            }
          if ((u + 1) % n)
            continue;
          blocks++;
          const double lock = dp_carrier_nda_get_lock (c);
          const int    over = lock > r.thresh;
          r.exceed += !sig && over;
          for (int k = 0; k < 2; k++)
            r.off[k] += !sig && lock > off_t[k];
          r.miss += sig && !over;
        }
      dp_carrier_nda_destroy (c);
    }
  dp_awgn_destroy (g);
  r.var_rad = ne ? e2 / (double)ne : NAN; /* NaN on noise only */
  *out      = r;
  return 0;
}

/* The `# design` section: see the file comment. Delays 0, 1 and
   DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY(4), 1.75: the derived worst case, the
   window's age at the update (under one update: lag.epoch_T, which the
   --check run holds under it) plus the look-back's borrow (at most 3 of 4
   chunks, by the Dll's candidate loop). The run's bandwidth row is the built
   DP_ASYNC_DSSS_RX_BN_CARRIER, or --bn-carrier's. */
static void
pi_design (const double fcs[2], const double esn0s[4])
{
  /* The use case's dynamics: the envelope on the 50 km grid and on the
     halved one, how far the maxima move, and R_env. */
  const dp_pass_scope_t sc = dp_s415_scope ();
  dp_pass_env_t         pe[2];
  dp_pass_envelope (&sc, 50.0, &pe[0]);
  dp_pass_envelope (&sc, 25.0, &pe[1]);
  printf ("# pass\nstep_km,passes,f2_raw_max_hz_s2,timing_max_hz_s,"
          "prop_max_hz_s,prop_pass_h_km,prop_pass_el_deg,prop_pass_fc_ghz,"
          "prop_pass_eps,rotation,r_env_hz_s,o2_lag_at_r_env_deg,"
          "o2_lag_at_prop_max_deg,res_f2_max_hz_s2");
  for (int i = 0; i < DP_PASS_BINS; i++)
    printf (",env_%.0f",
            (double)(i + 1) * DP_CCSDS_415_SPAN_HZ / DP_PASS_BINS);
  printf ("\n");
  for (int g = 0; g < 2; g++)
    {
      const double rot = dp_pass_rotation (pe[g].w_min);
      /* The order-2 lag at the rule's bn, the larger of the carriers'. */
      double lag_per = 0.0;
      for (int f = 0; f < 2; f++)
        {
          dp_loop_filter_state_t lf;
          const double T = (double)SF / (dp_ccsds_415_chip_rate (fcs[f]));
          dp_loop_filter_init (&lf, pi_bn_rule (fcs[f]), 0.707, 1.0);
          lag_per = fmax (
              lag_per,
              360.0 * dp_state_filter_steady_error (2, lf.ki, 0.0, 2, T * T));
        }
      const double r_env = dp_s415_r_env_of (pe[g].timing_max, rot);
      printf ("%.0f,%d,%.3f,%.3f,%.3f,%.0f,%.1f,%.1f,%.4f,%.4f,%.0f,%.3f,"
              "%.3f,%.3f",
              pe[g].step_km, pe[g].n_pass, pe[g].f2_max, pe[g].timing_max,
              pe[g].prop_max, pe[g].prop_h_km, pe[g].prop_el_deg,
              pe[g].prop_fc / 1e9, pe[g].prop_eps, rot, r_env, lag_per * r_env,
              lag_per * pe[g].prop_max, pe[g].res_f2_max);
      for (int i = 0; i < DP_PASS_BINS; i++)
        printf (",%.3f", pe[g].env[i]);
      printf ("\n");
    }
  DP_CHECK_MSG (pe[0].n_pass > 0 && pe[0].timing_max > 0.0,
                "the pass model has passes in scope");

  /* The pool scene's pass table (pool-constellation-scene.md §5.1): one row
     per in-scope pass, then the three spreads of §5.2 per carrier and over
     both. (a) between passes at their peaks, (b) within one pass, peak to
     mask, (c) instantaneous, the shortest peak against the longest mask. */
  static dp_s415_pass_row_t prow[64];
  const size_t              np = dp_s415_pass_table (prow, 64);
  printf ("# pass_table\ncarrier_ghz,alt_km,el_deg,dur_s,peak_km,mask_km,"
          "worst30_db\n");
  for (size_t i = 0; i < np; i++)
    printf ("%.1f,%.0f,%.2f,%.1f,%.1f,%.1f,%.3f\n", prow[i].fc_hz / 1e9,
            prow[i].alt_km, prow[i].el_deg, prow[i].dur_s, prow[i].peak_km,
            prow[i].mask_km, prow[i].worst30_db);
  printf ("# spreads\ncarrier_ghz,a_between_peaks_db,b_within_pass_db,"
          "c_instantaneous_db,passes\n");
  for (int c = -1; c < 2; c++)
    {
      /* c = -1 is both carriers; 0 and 1 are the carriers. */
      double pmin = INFINITY, pmax = 0.0, mmax = 0.0, bmax = 0.0;
      size_t n = 0;
      for (size_t i = 0; i < np; i++)
        {
          if (c >= 0 && prow[i].carrier != c)
            continue;
          n++;
          pmin = fmin (pmin, prow[i].peak_km);
          pmax = fmax (pmax, prow[i].peak_km);
          mmax = fmax (mmax, prow[i].mask_km);
          bmax = fmax (bmax, 20.0 * log10 (prow[i].mask_km / prow[i].peak_km));
        }
      if (!n)
        continue;
      printf ("%s,%.2f,%.2f,%.2f,%zu\n",
              c < 0 ? "both" : (c == 0 ? "2.2" : "2.8"),
              20.0 * log10 (pmax / pmin), bmax, 20.0 * log10 (mmax / pmin), n);
    }

  /* Carrier-only pre-compensation (owner 11-17: "Assume it only corrects
     carrier - worst-case"): the code clock keeps the raw pass's Doppler.
     The search's coherent block and its stacked dwell, read from the
     receiver as the cells build it, and the code drift over each at the
     raw peak, chips. */
  printf ("# search\nfc_ghz,esn0_db,coherent_bins,n_noncoh,block_ms,"
          "dwell_ms,raw_ppm_max,code_doppler_chips_s,drift_block_chips,"
          "drift_dwell_chips,pd_predicted\n");
  for (int f = 0; f < 2; f++)
    for (int k = 0; k < 2; k++)
      {
        const double esn0 = k ? 10.0 : 4.0;
        const double chip = dp_ccsds_415_chip_rate (fcs[f]);
        uint8_t      code[SF];
        for (size_t i = 0; i < SF; i++)
          code[i] = (uint8_t)(i & 1u);
        dp_async_dsss_receiver_state_t *rx
            = dp_s415_rx_at (code, fcs[f], true, pi_fs);
        size_t nc = 0;
        double pd = NAN; /* at the design C/N0 */
        if (!rx || dp_correlator_get_n_noncoh (rx->acq, &nc) != DP_OK
            || dp_correlator_get_pd_predicted (rx->acq, &pd) != DP_OK)
          {
            DP_CHECK_MSG (0, "the search's dwell is readable");
            dp_async_dsss_receiver_destroy (rx);
            continue;
          }
        const size_t db    = dp_async_dsss_receiver_get_coherent_bins (rx);
        const double per   = (double)SF / chip;
        const double ppm   = pe[0].raw_ppm_max[f];
        const double cdopp = chip * ppm * 1e-6;
        printf ("%.1f,%.0f,%zu,%zu,%.2f,%.2f,%.3f,%.2f,%.3f,%.3f,%.6f\n",
                fcs[f] / 1e9, esn0, db, nc, 1e3 * (double)db * per,
                1e3 * (double)(db * nc) * per, ppm, cdopp,
                cdopp * (double)db * per, cdopp * (double)(db * nc) * per, pd);
        dp_async_dsss_receiver_destroy (rx);
      }
  /* The receiver's detector delay at its segment count (4):
     DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY, the bound the carrier lock is sized at;
     0 and 1 beside it. */
  /* The receiver as the floor builds it: its carrier loop's form for the
     slope instrument, and its segment count for the delay. */
  uint8_t pcode[SF];
  for (size_t i = 0; i < SF; i++)
    pcode[i] = (uint8_t)(i & 1u);
  dp_async_dsss_receiver_state_t *prx
      = dp_s415_rx_at (pcode, fcs[0], true, pi_fs);
  if (!prx)
    {
      DP_CHECK_MSG (0, "the floor's receiver builds");
      return;
    }
  const double delays[3]
      = { 0.0, 1.0, DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (prx->segments) };
  printf ("# design\nfc_ghz,esn0_db,order,bn_source,bn,"
          "T_us,rho,kw,slope,delay,bn_delivered,lsnr_rule_db,lsnr_sq_db,"
          "lag_r_env_deg\n");
  for (int f = 0; f < 2; f++)
    for (int e = 0; e < 4; e++)
      {
        const double chip = dp_ccsds_415_chip_rate (fcs[f]),
                     T    = (double)SF / chip;
        const double rho  = pi_rho (fcs[f], esn0s[e]);
        /* One coherent sum over the code-period window: one update. */
        const int      kw = 1;
        const uint64_t sd = 4410u + (uint64_t)(f * 8 + e * 2 + 1);
        const double   k  = pi_slope (&prx->car, rho, 0, sd);
        /* The instrument's failing case: the limiter form on the same
           noise reads a lower gain, by its law, at the floor's rho. The
           unit form's holds near 1 at every rho. */
        const double kl = pi_slope (&prx->car, rho, 1, sd);
        DP_CHECK_MSG (fabs (k - 1.0) < 0.05,
                      "the unit denominator's slope is about 1 at every "
                      "rho");
        if (esn0s[e] <= DP_CCSDS_415_FLOOR_ESN0_DB + 1e-9)
          DP_CHECK_MSG (kl < k - 0.05, "control: the limiter form's gain "
                                       "falls at the floor");
        /* The rule's, and the run's: the receiver's own (built at the
           floor, so the rule's too) unless --bn-carrier names one. */
        const double bns[2]
            = { pi_bn_rule (fcs[f]), pi_bn_rule_on || isnan (pi_bn_car)
                                         ? pi_bn_rule (fcs[f])
                                         : pi_bn_car };
        /* The loop is second order (carrier_nda's PI filter). */
        const int order = 2;
        for (int b = 0; b < 2; b++)
          for (int di = 0; di < 3; di++)
            {
              dp_loop_filter_state_t lf;
              dp_loop_filter_init (&lf, bns[b], 0.707, 1.0);
              const double bd = dp_state_filter_loop_bandwidth (
                  order, lf.kp, lf.ki, 0.0, delays[di], k);
              /* The page's claim (4.9): at every level and measured
                 delay, the loop is stable at the detector's slope. */
              DP_CHECK_MSG (!isnan (bd), "the loop is stable at the "
                                         "detector's slope");
              printf ("%.1f,%.1f,%d,%s,%.5f,%.2f,%.4f,%d,%.4f,%.2f,"
                      "%.6f,%.2f,%.2f,%.3f\n",
                      fcs[f] / 1e9, esn0s[e], order, b ? "run" : "rule",
                      bns[b], T * 1e6, rho, kw, k, delays[di], bd,
                      10.0 * log10 (rho / (2.0 * bns[b])),
                      10.0
                          * log10 (k * k * rho
                                   / (4.0 * bd * (1.0 + kw / (2.0 * rho)))),
                      360.0
                          * dp_state_filter_steady_error (
                              order, lf.ki, 0.0, 2, dp_s415_r_env () * T * T));
            }
      }

  /* The carrier lock's count at the floor, as the receiver is built, and
     the two rates it is sized for, read off carrier_nda (see
     pi_car_lock_read()). The counts are pinned at their literals as well:
     a change to the sizing moves them, and this section says what they
     then deliver. */
  dp_async_dsss_receiver_destroy (prx);

  printf ("# carrier_lock\nfc_ghz,esn0_db,segments,delay,gamma,bn,"
          "phase_var_model,phase_var_meas,n_noncoh,thresh,blocks,pfa,exceed,"
          "exceed_rate,exceed_lo,exceed_hi,pd,miss,miss_rate,miss_lo,"
          "miss_hi\n");
  /* At the floor and the receiver's 4 segments: 34 at 2.2 GHz, 43 at 2.8
     (the delay-0 sizing gives 33 / 43: test_async_dsss_receiver_core.c's
     sabotage). */
  static const uint32_t pinned[2]   = { 34u, 43u };
  size_t                pool_exceed = 0, pool_blocks = 0;
  for (int f = 0; f < 2; f++)
    {
      uint8_t code[SF];
      for (size_t i = 0; i < SF; i++)
        code[i] = (uint8_t)(i & 1u);
      dp_async_dsss_receiver_state_t *rx
          = dp_s415_rx_at (code, fcs[f], true, pi_fs);
      if (!rx)
        {
          DP_CHECK_MSG (0, "the floor's receiver builds");
          continue;
        }
      const uint32_t n
          = (uint32_t)dp_async_dsss_receiver_get_carrier_lock_n_noncoh (rx);
      const size_t seg = rx->segments;
      const double g   = rx->car.den_gamma;
      const double var = dp_async_dsss_receiver_carrier_phase_var (
          dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB),
          dp_ccsds_415_chip_rate (fcs[f]), SF, seg);
      DP_CHECK_MSG (n == pinned[f], "the carrier lock's count at the floor "
                                    "is 34 at 2.2 GHz and 43 at 2.8 GHz");
      /* The count, then one fewer, each read off the receiver's loop. The
         count's miss reaches 1 - Pd; one fewer is printed, not asserted:
         at 2.2 GHz 33's miss interval straddles 1 - Pd at these blocks
         (not separable), so the sizing's failing case is the test's
         delay-0 sabotage instead. */
      for (int k = 0; k < 2; k++)
        {
          pi_cl_t r;
          if (pi_car_lock_read (&rx->car, n - (uint32_t)k,
                                4510u + (uint64_t)(2 * f + k), PI_CL_BLOCKS, 0,
                                &r)
              != 0)
            {
              DP_CHECK_MSG (0, "the carrier lock's rates are read");
              continue;
            }
          double el, eh, ml, mh;
          dp_wilson ((double)r.exceed, (double)r.blocks, &el, &eh);
          dp_wilson ((double)r.miss, (double)r.blocks, &ml, &mh);
          printf ("%.1f,%.1f,%zu,%.2f,%.4f,%.5f,%.6f,%.6f,%u,%.6f,%zu,%.0e,"
                  "%zu,%.3e,%.3e,%.3e,%.2f,%zu,%.3e,%.3e,%.3e\n",
                  fcs[f] / 1e9, DP_CCSDS_415_FLOOR_ESN0_DB, seg,
                  DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (seg), g, rx->car.bn, var,
                  r.var_rad, r.n, r.thresh, r.blocks, rx->car.blk_pfa,
                  r.exceed, (double)r.exceed / (double)r.blocks, el, eh,
                  DP_ASYNC_DSSS_RX_CAR_LOCK_PD, r.miss,
                  (double)r.miss / (double)r.blocks, ml, mh);
          /* The false-alarm rate is asserted on the long reads below; these
             reads' intervals are printed. */
          pool_exceed += r.exceed;
          pool_blocks += r.blocks;
          if (k == 0)
            DP_CHECK_MSG (ml <= 1.0 - DP_ASYNC_DSSS_RX_CAR_LOCK_PD,
                          "the carrier lock's miss rate at the floor is "
                          "within 1 - Pd");
        }
      dp_async_dsss_receiver_destroy (rx);
    }
  /* The false-alarm rate, asserted on one long noise-only read a carrier at
     the count (PI_CL_LONG blocks, its own seed), each row held to the
     Wilson interval two rows of a right rate leave with probability
     PI_CL_FALSE together (half of it a row). The threshold is exact
     for independent terms; the terms here come from the closed loop on
     noise, so this is the measurement that says whether it holds there.
     The short reads above and their pool are printed only. */
  const double z = dp_det_q_inv (PI_CL_FALSE / 2.0 / 2.0); /* rows, sides */
  printf ("# carrier_lock_pfa\nfc_ghz,n_noncoh,blocks,exceed,rate,lo,hi,z,"
          "exceed_pfa_up,exceed_pfa_down\n");
  printf ("pooled_short,,%zu,%zu,%.4e,,,,,\n", pool_blocks, pool_exceed,
          pool_blocks ? (double)pool_exceed / (double)pool_blocks : NAN);
  for (int f = 0; f < 2; f++)
    {
      uint8_t code[SF];
      for (size_t i = 0; i < SF; i++)
        code[i] = (uint8_t)(i & 1u);
      dp_async_dsss_receiver_state_t *rx
          = dp_s415_rx_at (code, fcs[f], true, pi_fs);
      if (!rx)
        {
          DP_CHECK_MSG (0, "the floor's receiver builds");
          continue;
        }
      const uint32_t n
          = (uint32_t)dp_async_dsss_receiver_get_carrier_lock_n_noncoh (rx);
      pi_cl_t r;
      if (pi_car_lock_read (&rx->car, n, 4610u + (uint64_t)f, PI_CL_LONG, 1,
                            &r)
          != 0)
        DP_CHECK_MSG (0, "the carrier lock's long read runs");
      else
        {
          const double pfa = rx->car.blk_pfa;
          double       pl, ph;
          dp_wilson_z ((double)r.exceed, (double)r.blocks, z, &pl, &ph);
          printf ("%.1f,%u,%zu,%zu,%.4e,%.4e,%.4e,%.4f,%zu,%zu\n",
                  fcs[f] / 1e9, n, r.blocks, r.exceed,
                  (double)r.exceed / (double)r.blocks, pl, ph, z, r.off[0],
                  r.off[1]);
          DP_CHECK_MSG (pl <= pfa && pfa <= ph,
                        "the carrier lock's false-alarm rate on noise is "
                        "its Pfa (long read)");
          /* The failing cases, off the same noise. */
          for (int k = 0; k < 2; k++)
            {
              dp_wilson_z ((double)r.off[k], (double)r.blocks, z, &pl, &ph);
              DP_CHECK_MSG (pfa < pl || ph < pfa,
                            "and a lock set for another false-alarm rate "
                            "is told apart");
            }
        }
      dp_async_dsss_receiver_destroy (rx);
    }

  /* The count at every segment count create() accepts at the floor (1 to
     PI_SEG_MAX tried), with the delay DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY gives
     each, so a reader sees where 33 / 34 falls. */
  printf ("# carrier_lock_segments\nfc_ghz,segments,accepted,delay,"
          "phase_var,n_noncoh\n");
  for (int f = 0; f < 2; f++)
    for (size_t seg = 1; seg <= PI_SEG_MAX; seg++)
      {
        const double chip = dp_ccsds_415_chip_rate (fcs[f]);
        const double cn0  = dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB);
        uint8_t      code[SF];
        for (size_t i = 0; i < SF; i++)
          code[i] = (uint8_t)(i & 1u);
        dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
            code, DP_CCSDS_415_SF, chip, DP_CCSDS_415_SYM, pi_fs, 2, cn0, 1e-3,
            0.9, DP_CCSDS_415_SPAN_HZ, seg, 8, 0, 0.5, 4, 14.0, 64, 8, false,
            100000, fcs[f], 0.0, false,
            (double)DP_CCSDS_415_CODE_ONLY_SYM / DP_CCSDS_415_SYM,
            dp_s415_r_env (), true);
        const uint32_t n = dp_async_dsss_receiver_carrier_lock_n_noncoh (
            cn0, chip, SF, seg);
        printf ("%.1f,%zu,%d,%.4f,%.6f,%u\n", fcs[f] / 1e9, seg, rx != NULL,
                DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY (seg),
                dp_async_dsss_receiver_carrier_phase_var (cn0, chip, SF, seg),
                n);
        if (rx)
          DP_CHECK_MSG (dp_async_dsss_receiver_get_carrier_lock_n_noncoh (rx)
                            == n,
                        "create() sizes the lock at its own segment count");
        dp_async_dsss_receiver_destroy (rx);
      }
}

/* --lock-counts: the verify counts create() gives the code, carrier and
   timing locks: the 415.1-B-1 floor at both carriers, then a generic
   3 Mcps link at three symbol rates and two levels. */
static void
pi_lock_counts (void)
{
  static const struct
  {
    double fc, chip, sym, fs, esn0;
  } d[] = {
    { DP_CCSDS_415_FC_LO, 0, DP_CCSDS_415_SYM, 0, DP_CCSDS_415_FLOOR_ESN0_DB },
    { DP_CCSDS_415_FC_HI, 0, DP_CCSDS_415_SYM, 0, DP_CCSDS_415_FLOOR_ESN0_DB },
    { DP_CCSDS_415_FC_LO, 3e6, 1500, 6e6, 4 },
    { DP_CCSDS_415_FC_LO, 3e6, 1500, 6e6, 10 },
    { DP_CCSDS_415_FC_LO, 3e6, 2000, 6e6, 4 },
    { DP_CCSDS_415_FC_LO, 3e6, 2000, 6e6, 10 },
    { DP_CCSDS_415_FC_LO, 3e6, 2700, 6e6, 4 },
    { DP_CCSDS_415_FC_LO, 3e6, 2700, 6e6, 10 },
  };
  uint8_t code[SF];
  for (size_t i = 0; i < SF; i++)
    code[i] = (uint8_t)(i & 1u);
  printf ("# lock_counts\nfc_ghz,chip_mcps,sym_rate,esn0_db,flag,"
          "interval_ms,n_up,n_down\n");
  for (size_t i = 0; i < sizeof d / sizeof *d; i++)
    {
      const double chip
          = d[i].chip > 0.0 ? d[i].chip : dp_ccsds_415_chip_rate (d[i].fc);
      dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create (
          code, SF, chip, d[i].sym, d[i].fs > 0.0 ? d[i].fs : pi_fs, 2,
          d[i].esn0 + 10.0 * log10 (d[i].sym), 1e-3, 0.9, DP_CCSDS_415_SPAN_HZ,
          4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, d[i].fc, 0.0, false,
          0.0, dp_s415_r_env (), true);
      DP_CHECK_MSG (rx != NULL, "--lock-counts: the design is built");
      if (!rx)
        continue;
      const struct
      {
        const char       *name;
        double            s; /* seconds a decision, from the loop */
        dp_lockdet_rule_t r;
      } f[] = {
        { "code",
          dp_dll_get_lock_interval (rx->dll) / (chip * (double)rx->spc),
          dp_async_dsss_receiver_get_code_lock_rule (rx) },
        { "car",
          dp_carrier_nda_get_lock_interval (&rx->car)
              / (chip * (double)rx->spc),
          dp_async_dsss_receiver_get_car_lock_rule (rx) },
        { "demod_sync",
          dp_ratesync_loop_lock_interval (&rx->rx->l.timing) / d[i].sym,
          dp_async_dsss_receiver_get_demod_sync_lock_rule (rx) },
      };
      for (size_t k = 0; k < sizeof f / sizeof *f; k++)
        printf ("%.1f,%.4f,%.0f,%.0f,%s,%.2f,%u,%u\n", d[i].fc / 1e9,
                chip / 1e6, d[i].sym, d[i].esn0, f[k].name, 1e3 * f[k].s,
                f[k].r.n_up, f[k].r.n_down);
      dp_async_dsss_receiver_destroy (rx);
    }
}

/* ── The refine's choice of a rate search (doppler#4130) ────────────────────
 * The refine may leave the Doppler rate out of its estimate. The frequency it
 * hands over is then the one at the middle of its dwell, and stale by what the
 * carrier drifts in the other half, R D / 2. The receiver compares dwells only
 * when it chooses, so at some designs that is enough of the loop's no-slip
 * edge to lose starts.
 *
 * Two such cells are here, one a carrier, at the rates of the link without
 * pre-compensation. Beside each is its control, the design a quarter of a
 * decibel weaker, which does search the rate; and first, a cell where leaving
 * the search out is right. It is the stale frequency that loses the starts:
 * this receiver's carrier loop is second order and is given no rate either
 * way, so a control starts with the whole rate too.
 *
 * What tells the cells apart is a budget, and it is not this receiver's own.
 * It is the rule the third-order receiver is to meet (doppler#982), applied
 * here ahead of it. A third-order loop that is given no rate starts with two
 * errors at once, the whole rate R and the stale frequency, which share it:
 *
 *     R T^2 / (0.1 bn^2) + (R D / 2 + 3 sd) / edge  <=  1
 *
 * with T the code period, bn the loop's bandwidth, D the dwell, sd the
 * estimate's own spread, and edge the no-slip edge of the loop the receiver
 * runs, at the C/N0 it is designed for: a receiver designed for a stronger
 * signal has a wider loop and a higher edge than the floor's.
 *
 * `predicted` is that rule's: up to 1, no start lost is expected; at 1.5 the
 * third-order loop alone lost 1 to 13 % (#982's sweep of starts with no rate
 * given), by its bandwidth and by how the sum was shared. */
typedef struct
{
  double fc, up_db, rate; /* carrier, design over the floor, Hz/s           */
  int    searches;        /* the refine searches the rate                   */
  int    holds;           /* the budget holds. 0: it is broken there today,
                             asserted so that the change that mends it has to
                             say so here, in both fields (doppler#4130)     */
  const char *predicted;  /* starts lost, by the budget: a third-order loop */
} pi_refine_t;
static const pi_refine_t pi_refine[] = {
  { DP_CCSDS_415_FC_HI, 4.0, 400.0, 0, 1, "none expected" },
  { DP_CCSDS_415_FC_LO, 5.5, 1335.0, 0, 0, "1 to 13 % at a sum of 1.5" },
  { DP_CCSDS_415_FC_LO, 5.25, 1335.0, 1, 1, "none expected" },
  { DP_CCSDS_415_FC_HI, 5.75, 1700.0, 0, 0, "1 to 13 % at a sum of 1.5" },
  { DP_CCSDS_415_FC_HI, 5.5, 1700.0, 1, 1, "none expected" },
};
#define PI_REFINE_S 3.0 /* a draw: the lock is declared within 1 s or so */

/* The budget's sum for a receiver that searched no rate; 0 for one that did,
   which a third-order loop then starts from. The one place it is written. */
static double
pi_refine_sum (const dp_async_dsss_receiver_state_t *rx, double esn0)
{
  if (rx->fine.n_rate > 1)
    return 0.0;
  const double T = (double)rx->code_len / rx->chip_rate;
  const double D = (double)rx->fine.blocks * (double)rx->refine_n_fft
                   / ((double)rx->refine_samples_per_symbol * rx->symbol_rate);
  const double bn    = rx->bn_carrier;
  const double edge  = hb_edge_hz (rx->carrier_freq_hz, esn0, bn);
  const double drift = 0.5 * rx->doppler_rate * D;
  return rx->doppler_rate * T * T / (0.1 * bn * bn)
         + (drift + 3.0 * rx->fine.sd_hz) / edge;
}

/* --refine-scan: the budget over designs and rates, a line each, for the
   shipped code at both carriers. Designs from the floor to 10 dB over it, a
   quarter of a decibel apart; rates from the use case's residual on the
   pre-compensated link (DP_CCSDS_415_R_ENV_HZ_S) to the most without
   pre-compensation, 1,700 Hz/s. A design the receiver refuses is a line that
   says so: rates 0 and no sum. `over` is 1 where the refine left the rate out
   past its budget. */
static int
pi_refine_scan (const uint8_t *code)
{
  static const double fcs[2]  = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  static const double rates[] = { DP_CCSDS_415_R_ENV_HZ_S,
                                  50.0,
                                  100.0,
                                  200.0,
                                  300.0,
                                  400.0,
                                  600.0,
                                  800.0,
                                  1000.0,
                                  1335.0,
                                  1700.0 };
  printf ("# refine_scan\nfc_ghz,design_up_db,rate_hz_s,rates,dwell_blocks,"
          "sd_hz,bn,edge_hz,sum,over\n");
  for (size_t f = 0; f < 2; f++)
    for (int i = 0; i <= 40; i++)
      for (size_t k = 0; k < sizeof rates / sizeof *rates; k++)
        {
          const double up                    = 0.25 * i;
          const double esn0                  = DP_CCSDS_415_FLOOR_ESN0_DB + up;
          pi_design_cn0                      = dp_ccsds_415_cn0 (esn0);
          pi_design_rate                     = rates[k];
          dp_async_dsss_receiver_state_t *rx = pi_rx (code, fcs[f]);
          if (!rx || !rx->fine_on)
            printf ("%.1f,%.2f,%.4g,0,0,nan,nan,nan,nan,0\n", fcs[f] / 1e9, up,
                    rates[k]);
          else
            {
              const double sum = pi_refine_sum (rx, esn0);
              printf ("%.1f,%.2f,%.4g,%zu,%zu,%.3f,%.5f,%.2f,%.3f,%d\n",
                      fcs[f] / 1e9, up, rates[k], rx->fine.n_rate,
                      rx->fine.blocks, rx->fine.sd_hz, rx->bn_carrier,
                      hb_edge_hz (fcs[f], esn0, rx->bn_carrier), sum,
                      sum > 1.0);
            }
          dp_async_dsss_receiver_destroy (rx);
        }
  pi_design_cn0 = pi_design_rate = NAN;
  return 0;
}

/* Every cell: the budget on the receiver built there, and, over draws, the
   starts lost: a hand-over whose five flags never sustained in the draw, or
   whose loop moved two lock points or more before they did. One point is not a
   loss: a start near the fold settles on the neighbor, as the edge's own
   definition has it (carrier_edge.h). The ramp is up on odd seeds and down on
   even ones. draws 0: the budget alone. */
static int
pi_refine_rows (const uint8_t *code, unsigned draws, unsigned shard,
                unsigned shards, unsigned spc, int emit)
{
  if (emit)
    printf ("# refine\nfc_ghz,design_up_db,rate_hz_s,rates,dwell_blocks,"
            "sd_hz,bn,edge_hz,sum,draws,handed,fine,lost,lost_lo,lost_hi,"
            "ho_rms_hz,ho_max_hz\n");
  for (size_t c = 0; c < sizeof pi_refine / sizeof *pi_refine; c++)
    {
      const pi_refine_t *p    = &pi_refine[c];
      const double       esn0 = DP_CCSDS_415_FLOOR_ESN0_DB + p->up_db;
      pi_design_cn0           = dp_ccsds_415_cn0 (esn0);
      pi_design_rate          = p->rate;
      dp_async_dsss_receiver_state_t *rx = pi_rx (code, p->fc);
      DP_REQUIRE_MSG (rx != NULL && rx->fine_on, "the refine cell is built");
      const double sum  = pi_refine_sum (rx, esn0);
      const double bn   = rx->bn_carrier;
      const double edge = hb_edge_hz (p->fc, esn0, bn);
      dp_say ("  refine: %.1f GHz, designed %.2f dB over the floor, %.0f "
              "Hz/s: %zu rate(s), dwell %zu blocks, bn %.4f, edge %.1f Hz, "
              "budget %.2f of 1\n",
              p->fc / 1e9, p->up_db, p->rate, rx->fine.n_rate, rx->fine.blocks,
              bn, edge, sum);
      DP_CHECK_MSG ((rx->fine.n_rate > 1) == p->searches,
                    "the refine searches the rate where this table says");
      if (p->holds)
        DP_CHECK_MSG (sum <= 1.0, "a rate left out is inside its budget");
      else
        DP_CHECK_MSG (sum > 1.0,
                      "doppler#4130: the refine leaves the rate out past its "
                      "budget. Mended? Set this cell's two fields");
      size_t n = 0, handed = 0, fine = 0, lost = 0;
      double sq = 0.0, mx = 0.0;
      for (uint32_t s = 1; s <= draws; s++)
        {
          if ((s - 1) % shards != shard)
            continue;
          draw_t d;
          DP_REQUIRE (run_draw (code, p->fc, esn0, p->rate, s, PI_REFINE_S,
                                spc, NULL, NULL, &d)
                      == 0);
          n++;
          if (isnan (d.ho_err_hz))
            continue;
          handed++;
          fine += (size_t)(d.ho_src == DP_ASYNC_DSSS_RX_HO_FINE);
          lost += (size_t)(!d.lock20 || labs (d.net_pre) >= 2);
          sq += d.ho_err_hz * d.ho_err_hz;
          mx = fmax (mx, fabs (d.ho_err_hz));
        }
      double lo = NAN, hi = NAN;
      if (handed)
        dp_wilson ((double)lost, (double)handed, &lo, &hi);
      const double rms = handed ? sqrt (sq / (double)handed) : NAN;
      if (n)
        dp_say ("    %zu draws of %.0f s, %zu handed over (%zu the fine "
                "estimate's), %.1f Hz off rms, %.1f at most; starts lost "
                "%zu, %.1f %% [%.1f, %.1f]; a third-order loop: %s\n",
                n, PI_REFINE_S, handed, fine, rms, mx, lost,
                handed ? 100.0 * (double)lost / (double)handed : NAN,
                100.0 * lo, 100.0 * hi, p->predicted);
      if (emit)
        printf ("%.1f,%.2f,%.0f,%zu,%zu,%.3f,%.5f,%.2f,%.3f,%zu,%zu,%zu,%zu,"
                "%.4f,%.4f,%.2f,%.2f\n",
                p->fc / 1e9, p->up_db, p->rate, rx->fine.n_rate,
                rx->fine.blocks, rx->fine.sd_hz, bn, edge, sum, n, handed,
                fine, lost, lo, hi, rms, mx);
      dp_async_dsss_receiver_destroy (rx);
    }
  pi_design_cn0 = pi_design_rate = NAN;
  return 0;
}

int
main (int argc, char **argv)
{
  int         refine = 0, refine_scan = 0;
  int         check = 0, emit = 0, design = 0, other_fs = 0;
  int         lock_counts = 0;
  unsigned    draws = PI_DRAWS, shard = 0, shards = 1, spc = 0;
  double      secs = PI_DRAW_S, from_s = 0.0, to_s = PI_DRAW_S;
  const char *tlm_dir = NULL, *one = NULL;
  double      only_fc = NAN, only_es = NAN, only_rate = NAN; /* NAN: all */
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      pi_check = check;
      emit |= strcmp (argv[i], "--emit") == 0;
      if (strcmp (argv[i], "--draws") == 0 && i + 1 < argc)
        draws = (unsigned)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--secs") == 0 && i + 1 < argc)
        secs = strtod (argv[++i], NULL);
      else if (strcmp (argv[i], "--fs") == 0 && i + 1 < argc)
        {
          other_fs = 1;
          pi_fs    = strtod (argv[++i], NULL) * 1e6;
          DP_REQUIRE (isfinite (pi_fs) && pi_fs > 0.0);
        }
      else if (strcmp (argv[i], "--spc") == 0 && i + 1 < argc)
        spc = (unsigned)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--telemetry") == 0 && i + 1 < argc)
        tlm_dir = argv[++i];
      else if (strcmp (argv[i], "--draw") == 0 && i + 1 < argc)
        one = argv[++i];
      else if (strcmp (argv[i], "--fc") == 0 && i + 1 < argc)
        only_fc = strtod (argv[++i], NULL) * 1e9;
      else if (strcmp (argv[i], "--esn0") == 0 && i + 1 < argc)
        only_es = strtod (argv[++i], NULL);
      else if (strcmp (argv[i], "--rate") == 0 && i + 1 < argc)
        only_rate = strtod (argv[++i], NULL);
      else if (strcmp (argv[i], "--from") == 0 && i + 1 < argc)
        from_s = strtod (argv[++i], NULL);
      else if (strcmp (argv[i], "--to") == 0 && i + 1 < argc)
        to_s = strtod (argv[++i], NULL);
      else if (strcmp (argv[i], "--bn-carrier") == 0 && i + 1 < argc)
        {
          if (strcmp (argv[++i], "rule") == 0)
            pi_bn_rule_on = 1;
          else
            {
              /* 0 is the opened loop (the C12 control): the loop filter
                 takes it, with zero gains, so the NCO holds the hand-over's
                 frequency and the pull-in bound is 0 Hz. */
              pi_bn_car = strtod (argv[i], NULL);
              DP_REQUIRE (pi_bn_car >= 0.0 && pi_bn_car < 0.25);
            }
        }
      else if (strcmp (argv[i], "--dynamics") == 0 && i + 1 < argc)
        {
          ++i;
          DP_REQUIRE (strcmp (argv[i], "pass") == 0
                      || strcmp (argv[i], "ramp") == 0);
          pi_dyn_pass = strcmp (argv[i], "pass") == 0;
        }
      else if (strcmp (argv[i], "--no-emitter") == 0)
        pi_no_emitter = 1;
      else if (strcmp (argv[i], "--expect-broken") == 0)
        pi_expect_broken = 1;
      else if (strcmp (argv[i], "--carrier-null") == 0)
        pi_carrier_null = 1;
      else if (strcmp (argv[i], "--fine-k1") == 0)
        pi_fine_k1 = 1;
      else if (strcmp (argv[i], "--windows") == 0 && i + 1 < argc)
        pi_windows = (size_t)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--design") == 0)
        design = 1;
      else if (strcmp (argv[i], "--lock-counts") == 0)
        lock_counts = 1;
      else if (strcmp (argv[i], "--refine") == 0)
        refine = 1;
      else if (strcmp (argv[i], "--refine-scan") == 0)
        refine_scan = 1;
      else if (strcmp (argv[i], "--shard") == 0 && i + 1 < argc)
        DP_REQUIRE (sscanf (argv[++i], "%u/%u", &shard, &shards) == 2
                    && shards > 0 && shard < shards);
    }
  /* Under --emit stdout is the CSV a report parses with the strict
     block reader; the readable text goes to stderr (#3801). */
  DP_SAY_TO (emit ? stderr : stdout);
  if (check && !tlm_dir) /* the sweep's spot check; a capture keeps --secs */
    {
      draws = 1;
      secs  = PI_CHECK_S;
    }
  DP_REQUIRE (draws >= 1 && draws <= PI_DRAWS * 4);
  DP_REQUIRE (!other_fs || !check);
  uint8_t code[SF];
  dp_dsss_gold_1023 (code);

  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  /* The sweep's four levels, and a fifth only --esn0 selects: 20 dB, a
     high-SNR cell where the code lock's statistic reads its signal term
     with the max-over-windows selection's noise bias negligible. */
  static const double esn0s[5] = { 4.0, 5.0, 7.0, 10.0, 20.0 };
  double              rates[2] = { 0.0, DP_S415_RATE_HZ_S };
  /* --dynamics pass: the moving cell holds R_env, the use case's
     conservative residual rate, from the 50 km envelope. */
  if (pi_dyn_pass)
    {
      pi_pass_r_env = dp_s415_r_env ();
      rates[1]      = pi_pass_r_env;
    }
  /* A slice flag that names no cell is refused: a run that measured
     nothing must not exit as if it had. */
  {
    int ok_fc = isnan (only_fc), ok_es = isnan (only_es),
        ok_r = isnan (only_rate);
    for (size_t k = 0; k < 2; k++)
      ok_fc |= fabs (fcs[k] - only_fc) <= 1e6;
    for (size_t k = 0; k < 5; k++)
      ok_es |= fabs (esn0s[k] - only_es) <= 1e-9;
    for (size_t k = 0; k < 2; k++)
      ok_r |= fabs (rates[k] - only_rate) <= 1e-9;
    if (!ok_fc || !ok_es || !ok_r)
      {
        DP_TEST_ERR ("validate_async_dsss_receiver_pullin: --fc/--esn0/"
                     "--rate names no cell (fc 2.2 or 2.8; esn0 4, 5, 7, "
                     "10 or 20; rate 0 or %g)\n",
                     rates[1]);
        return 2;
      }
  }

  /* One named draw with its telemetry: --telemetry DIR --draw
     FC_GHZ,ESN0,RATE,SEED [--from S --to S]. The capture is the
     receiver's probes and the scene's truth over the window, beside it
     the five lock rules; the draw's row is printed as the sweep prints
     it, so the capture is of a row the record has. */
  if (tlm_dir)
    {
      double   g = 0, es = 0, rt = 0;
      unsigned sd   = 0;
      int      used = 0;
      /* Exactly four fields: a fifth (the retired carrier window) is
         refused, not read as the seed. */
      DP_REQUIRE_MSG (
          one
              && sscanf (one, "%lf,%lf,%lf,%u%n", &g, &es, &rt, &sd, &used)
                     == 4
              && one[used] == '\0',
          "--telemetry names its draw with --draw");
      /* One stem names the draw's files: the capture and its rules. */
      char stem[256], path[1100], rules[1100], bn_tag[32] = "";
      if (pi_bn_rule_on)
        (void)snprintf (bn_tag, sizeof bn_tag, "_bnrule");
      else if (!isnan (pi_bn_car))
        (void)snprintf (bn_tag, sizeof bn_tag, "_bn%g", pi_bn_car);
      (void)snprintf (stem, sizeof stem,
                      "pullin_%.1fGHz_%.0fdB_%.0fHzs_s%u%s%s", g, es, rt, sd,
                      spc ? (spc == 2 ? "_spc2" : "_spcN") : "", bn_tag);
      (void)snprintf (path, sizeof path, "%s/%s.tlm", tlm_dir, stem);
      (void)snprintf (rules, sizeof rules, "%s/%s.rules.csv", tlm_dir, stem);
      const capture_t cp = { path, rules, from_s, to_s };
      draw_t          d;
      DP_REQUIRE (
          run_draw (code, g * 1e9, es, rt, sd, secs, spc, &cp, NULL, &d) == 0);
      DP_CHECK_MSG (!d.data_ended, "the payload outlasted the run");
      /* --check (the ctest): the capture holds the receiver's probes and
         the truth, then is removed, so the run leaves nothing behind. */
      if (check)
        {
          FILE *fc = fopen (path, "rb");
          DP_CHECK_MSG (fc != NULL, "the capture was written");
          if (fc)
            {
              DP_CHECK (fseek (fc, 0, SEEK_END) == 0 && ftell (fc) > 0);
              (void)fclose (fc);
            }
          char aux[1200];
          (void)snprintf (aux, sizeof aux, "%s-meta", path);
          DP_CHECK (remove (aux) == 0);
          DP_CHECK (remove (rules) == 0);
          DP_CHECK (remove (path) == 0);
        }
      printf ("%s", PI_ROW_HEAD);
      emit_row (&d, sd);
      DP_TEST_EMIT_END ("validate_async_dsss_receiver_pullin --telemetry");
      DP_TEST_END ("validate_async_dsss_receiver_pullin --telemetry");
    }
  if (lock_counts)
    {
      pi_lock_counts ();
      DP_TEST_END ("validate_async_dsss_receiver_pullin --lock-counts");
    }
  if (refine_scan)
    {
      DP_REQUIRE (pi_refine_scan (code) == 0);
      DP_TEST_EMIT_END ("validate_async_dsss_receiver_pullin --refine-scan");
      DP_TEST_END ("validate_async_dsss_receiver_pullin --refine-scan");
    }
  if (refine)
    {
      DP_REQUIRE (pi_refine_rows (code, draws, shard, shards, spc, emit) == 0);
      if (emit)
        DP_TEST_EMIT_END ("validate_async_dsss_receiver_pullin --refine");
      DP_TEST_END ("validate_async_dsss_receiver_pullin --refine");
    }
  if (design)
    {
      pi_design (fcs, esn0s);
      DP_TEST_EMIT_END ("validate_async_dsss_receiver_pullin --design");
      DP_TEST_END ("validate_async_dsss_receiver_pullin --design");
    }
  if (emit)
    printf ("%s", PI_ROW_HEAD);
  else
    dp_say ("pull-in: 415.1-B-1, %g MSa/s, 3000 sym/s, %u draw(s) of %.0f s "
            "a cell; C/N0 at the antenna; works = sustained, no change over "
            "the data, not false\n",
            pi_fs / 1e6, draws, secs);
  draw_t *ds = dp_xmalloc (draws * sizeof *ds);
  for (size_t f = check ? 1 : 0; f < 2; f++)
    for (size_t e = check ? 3 : 0; e < (isnan (only_es) ? 4u : 5u); e++)
      for (size_t r = 0; r < (check ? 1u : 2u); r++)
        {
          /* --fc / --esn0 / --rate: one slice of the grid. */
          if ((!isnan (only_fc) && fabs (fcs[f] - only_fc) > 1e6)
              || (!isnan (only_es) && fabs (esn0s[e] - only_es) > 1e-9)
              || (!isnan (only_rate) && fabs (rates[r] - only_rate) > 1e-9))
            continue;
          size_t n = 0;
          DP_REQUIRE (pi_n_cells < PI_CELLS);
          dp_hist_t *h = &pi_hist[pi_n_cells][0][0];
          for (int v = 0; v < 2; v++)
            for (int q = 0; q < PQ_N; q++)
              dp_hist_init (&pi_hist[pi_n_cells][v][q], PQ[q].lo, PQ[q].hi,
                            PQ[q].nb);
          pi_cell_key[pi_n_cells][0] = fcs[f];
          pi_cell_key[pi_n_cells][1] = esn0s[e];
          pi_cell_key[pi_n_cells][2] = rates[r];
          pi_n_cells++;
          for (uint32_t s = 1; s <= draws; s++)
            {
              if ((s - 1) % shards != shard)
                continue;
              DP_REQUIRE (run_draw (code, fcs[f], esn0s[e], rates[r], s, secs,
                                    spc, NULL, h, &ds[n])
                          == 0);
              DP_CHECK_MSG (!ds[n].data_ended,
                            "the payload outlasted the run");
              /* The slip gate: no net pi reversal after the declared lock.
                 Slips before it are printed (slips_pre) and never gated: the
                 lock declares the link, so a reversal it has not declared is
                 the pull-in's. Its failing case is pi_forced_slip(). */
              if (!pi_no_emitter && !pi_expect_broken)
                DP_CHECK_MSG (ds[n].net_rev_post == 0,
                              "no net pi reversal after the declared "
                              "lock");
              if (emit)
                emit_row (&ds[n], s);
              n++;
            }
          if (!n)
            continue;
          if (!emit)
            print_cell (ds, n);
          /* A control's draws are built not to work: the cell's own claims
             do not apply to them, their verdicts above do. */
          if (!pi_no_emitter && !pi_expect_broken)
            {
              check_cell (ds, n);
              check_acq (ds, n, !check && shards == 1 && draws >= PI_DRAWS,
                         emit);
            }
        }
  free (ds);
  /* The failing cases the slip gate and the end verdict rest on run on the
     first draw that qualifies; a run where none did has not shown either
     gate can fail, so it says so. Not on a control: its draws are built
     not to work. */
  if (!pi_no_emitter && !pi_expect_broken)
    {
      DP_CHECK_MSG (
          pi_forced_slip_done,
          "the slip gate's failing case ran: a draw declared lock with a "
          "second of on-code tracking after it");
      DP_CHECK_MSG (pi_end_controls_done,
                    "the end verdict's failing cases ran: a draw aligned");
      /* The carrier lock is sized at DP_ASYNC_DSSS_RX_CAR_LOOP_DELAY, whose
         first term, the window's age at the update, is derived under one
         update: the lag instrument's reading holds under it. The control:
         a derivation half as large would be red (the age reaches past
         0.5). The borrow term (at most 3 of 4 chunks) the Dll does not
         report; it is bounded by its candidate loop. */
      dp_say ("  carrier loop delay: the window's age read up to %.3f "
              "updates (derived under 1)\n",
              pi_age_max);
      DP_CHECK_MSG (pi_age_max < 1.0, "the window's age at the update is "
                                      "under one update, as derived");
      DP_CHECK_MSG (!(pi_age_max <= 0.5),
                    "control: a derived age of half an update is red");
    }
  if (check)
    {
      /* An out-of-use-case stress, printed and not gated: a 400 Hz/s
         ramp (DP_S415_RATE_HZ_S, the raw pass's peak rate, which the
         receiver does not meet: async-dsss-receiver.md §1.8; the owner,
         11-17, "We don't want to test what will never happen"). At the
         rule's bandwidth an order-2 loop lags that ramp past the check's
         limit, so it is printed, not gated. The receiver is configured for
         R_env (dp_s415_r_env()). The draw is sized so the hand-over's Doppler
         is past the false-lock limit. */
      draw_t rd;
      DP_REQUIRE (run_draw (code, DP_CCSDS_415_FC_HI, 10.0, DP_S415_RATE_HZ_S,
                            1, PI_RAMP_CHECK_S, spc, NULL, NULL, &rd)
                  == 0);
      const double lim = 0.25 * DP_CCSDS_415_SYM;
      dp_say ("  ramp: 2.8 GHz 10 dB +/-400 Hz/s, %.0f s: live "
              "carrier %.1f Hz off the truth; the hand-over's Doppler "
              "%.0f Hz off, %.2fx the %.0f Hz limit\n",
              PI_RAMP_CHECK_S, rd.end_resid_hz, rd.end_stale_hz,
              fabs (rd.end_stale_hz) / lim, lim);
      dp_say ("  ramp (out of the use case, not gated): long enough %d, "
              "the live carrier holds it %d\n",
              fabs (rd.end_stale_hz) > 1.2 * lim, !rd.false_lock);

      /* #3134, pinned at its cause, the sizing: at 2.8 GHz, 10 dB,
         static, a code lock sized at the cell's own C/N0 (3 at that cell)
         changed over the data after it sustained (16 of 60 draws at the
         time). The receiver sizes it at its design C/N0, the floor's, at
         every cell: the 10 dB draw's receiver must carry the floor's count
         and not the cell's, which a receiver built at the cell's C/N0
         reads (the failing case). The draw's behaviour is printed and
         asserted as a regression row: seed 5, earliest to change then,
         holds now. No seed is known on which the cell's 3 changes at this
         head (seed 5 at 3 holds; at 2 it changes), so no behaviour row
         stands in for the sizing one. The first conjunct compares the
         draw's receiver with dp_s415_rx()'s, so it is red exactly when
         run_draw stops building through dp_s415_rx() at the floor's C/N0:
         #3134's cause was on that side, the harness building at the
         cell's C/N0, which is what it holds. */
      {
        draw_t cd;
        pi_code_nl = 0;
        DP_REQUIRE (run_draw (code, DP_CCSDS_415_FC_HI, 10.0, 0.0, PI_CL_SEED,
                              PI_CL_CHECK_S, spc, NULL, NULL, &cd)
                    == 0);
        dp_async_dsss_receiver_state_t *fl
            = dp_s415_rx_at (code, DP_CCSDS_415_FC_HI, true, pi_fs);
        dp_async_dsss_receiver_state_t *cell = dp_async_dsss_receiver_create (
            code, DP_CCSDS_415_SF, dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI),
            DP_CCSDS_415_SYM, pi_fs, 2, dp_ccsds_415_cn0 (10.0), 1e-3, 0.9,
            DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000,
            DP_CCSDS_415_FC_HI, 0.0, false,
            (double)DP_CCSDS_415_CODE_ONLY_SYM / DP_CCSDS_415_SYM,
            dp_s415_r_env (), true);
        DP_REQUIRE (fl && cell);
        const size_t n_floor = fl->dll->n_looks, n_cell = cell->dll->n_looks;
        dp_say ("  code lock, 2.8 GHz 10 dB static seed %u: sized at %zu "
                "(the floor's %zu, the cell's own %zu); changes %lld times "
                "over the data (#3134)\n",
                PI_CL_SEED, cd.code_nl, n_floor, n_cell,
                (long long)cd.code_tog);
        DP_CHECK_MSG (cd.code_nl == n_floor && n_floor != n_cell,
                      "#3134: the 10 dB cell's code lock is sized at the "
                      "design C/N0, not the cell's own");
        DP_CHECK_MSG (!isnan (cd.t_code_s) && cd.code_tog == 0,
                      "#3134: the code lock does not change over the data "
                      "once sustained");
        dp_async_dsss_receiver_destroy (fl);
        dp_async_dsss_receiver_destroy (cell);
      }
      /* The refine's rule on the receivers built at its cells; no draws. */
      DP_REQUIRE (pi_refine_rows (code, 0, 0, 1, spc, 0) == 0);
    }
  if (emit)
    pi_design (fcs, esn0s);
  if (emit)
    {
      /* The cells' histograms, and every attributed change. The rate is
         the cell's magnitude; a draw's sign is in its row. */
      printf ("# hist\nfc_ghz,esn0_db,rate_hz_s,draws,"
              "quantity,lo,hi,count\n");
      for (size_t c = 0; c < pi_n_cells; c++)
        for (int v = 0; v < 2; v++)
          for (int q = 0; q < PQ_N; q++)
            {
              char pre[160];
              (void)snprintf (pre, sizeof pre, "%.1f,%.1f,%.0f,%s,%s",
                              pi_cell_key[c][0] / 1e9, pi_cell_key[c][1],
                              pi_cell_key[c][2], v ? "off" : "on", PQ[q].name);
              dp_hist_emit (&pi_hist[c][v][q], pre);
            }
      printf ("# rule\nfc_ghz,esn0_db,rate_hz_s,rule,"
              "up_thresh,down_thresh,n_up,n_down\n");
      for (size_t c = 0; c < pi_n_cells; c++)
        for (int k = 0; k < PI_RULES; k++)
          printf ("%.1f,%.1f,%.0f,%s,%.6g,%.6g,%u,%u\n",
                  pi_cell_key[c][0] / 1e9, pi_cell_key[c][1],
                  pi_cell_key[c][2], pi_rule_name[k], pi_rule[c][k].up_thresh,
                  pi_rule[c][k].down_thresh, pi_rule[c][k].n_up,
                  pi_rule[c][k].n_down);
      printf ("# transition\nfc_ghz,esn0_db,rate_hz_s,seed,"
              "flag,up,t_s,stat,up_thresh,down_thresh,car_max_deg,"
              "car_rms_deg,car_slips,code_max_chip,evm_db,draw_evm_db,"
              "false_lock,on_code,car_max_mem_deg,coast_mem,coast_1s\n");
      for (size_t i = 0; i < pi_n_trans; i++)
        {
          const trans_t *t = &pi_trans[i];
          printf ("%.1f,%.1f,%.0f,%u,%s,%d,%.4f,%.4g,%.4g,%.4g,%.2f,%.2f,"
                  "%zu,%.4f,%.3f,%.3f,%d,%d,%.2f,%d,%d\n",
                  t->fc / 1e9, t->esn0, t->rate, t->seed,
                  t->flag ? "code" : "sym", t->up, t->t_s, t->stat,
                  t->rule.up_thresh, t->rule.down_thresh, t->car_max_deg,
                  t->car_rms_deg, t->car_slips, t->code_max_chip, t->evm_db,
                  t->draw_evm_db, t->false_lock, t->on_code,
                  t->car_max_mem_deg, t->coast_mem, t->coast_1s);
        }
    }
  free (pi_trans);
  if (emit)
    DP_TEST_EMIT_END ("validate_async_dsss_receiver_pullin");
  DP_TEST_END ("validate_async_dsss_receiver_pullin");
}
