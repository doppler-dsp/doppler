/**
 * @file ccsds_415.h
 * @brief The CCSDS 415.1-B-1 specification point the async DSSS receiver
 *        is specified for, stated once: its numbers, the derived rates a
 *        scene at it needs, and (through the receiver's and the pool's
 *        `Ccsds415` views) the receiver built there.
 *
 * The point's numbers are rows of docs/design/async-dsss-receiver.md §1's
 * table, which names each source, and the frame's are §1.4's; none of them
 * is chosen. The receiver's other arguments, in dp_ccsds_415_rx(), are
 * the receiver binding's defaults. The receiver's runs at
 * this point are docs/design/async-dsss-receiver-measurements.md; its
 * certification record holds its limits at this point, in an 11 MSa/s
 * capture (async-dsss-receiver.md §1, The specification, whose paragraph on
 * what the certification covers lists them). A test, a
 * validator, a bench or an example that runs at the point reads these
 * names rather than restating them, so two programs cannot measure two
 * points under one name.
 *
 *   code         Gold, 1,023 chips: the mission's, so it is an argument
 *   chip rate    F_fwd x 31 / (221 x 96)                  table 4-1
 *   carrier      F_fwd 2.2 to 2.8 GHz                     owner
 *   symbols      the caller's rate, asynchronous to the   owner
 *                code; 3,000 sym/s by default, the rate
 *                the point is tested at
 *   capture      the caller's rate, complex; 11 MSa/s by   owner
 *                default, the rate the point is certified at
 *   Doppler      within +/-1,500 Hz                       owner
 *   its rate     R_env, 11 Hz/s                           §1.8
 *   floor        Es/N0 4 dB                               owner
 *   frame        1,000 symbols, the first 275 code alone  owner, §1.4
 *
 * The functions (native/src/ccsds_415/, a hand-owned c_dep as ccsds_tm
 * is, so a receiver links the point and not the TM coding chain) are
 * computed with fast math off (the precedent is
 * dp_wfm_dsss_cont_edge(), wfm_dsp.c): under -ffast-math a division is
 * rewritten differently by GCC and by Clang, and a rate one ulp apart
 * moves a bit error between two programs that should agree. The chip
 * rate and the scene are IEEE arithmetic alone, so they are the same bits
 * on every compiler: test_ccsds_415.c pins them to literals, and the
 * Python chip rate is checked bit for bit. C/N0 goes through the
 * platform's log10, so it is held to 1e-12, not bit for bit.
 *
 * A C caller uses the names declared here, `dp_ccsds_415_*`. The
 * `ccsds` module's dp_ccsds415_chip_rate() and dp_ccsds415_cn0()
 * (ccsds_core.h) are the same two functions under the Python module's
 * names, thin aliases that call these: one function each, not two.
 *
 * @code
 * #include <doppler/ccsds/ccsds_415.h>
 * #include <stdio.h>
 *
 * dp_ccsds_415_scene_t s = dp_ccsds_415_scene (DP_CCSDS_415_FC_LO, 2.0, -13.75,
 *                                              DP_CCSDS_415_FS);
 * printf ("%.6f chips/s, ratio %.6f\n", s.chip_rate, s.ratio);
 * // 3214555.052790 chips/s, ratio 1.710968
 * @endcode
 */
#ifndef DP_CCSDS_415_H
#define DP_CCSDS_415_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** Chips a code period. */
#define DP_CCSDS_415_SF 1023u
/** The mission's Gold code comes out of dp_gold_create(), which takes these
 *  five. Each mask's bit k is stage k+1. The generator is 415.0-G-1's, section
 *  5.2.2.4 and Figure 5-1: two registers of ten stages. */
#define DP_CCSDS_415_GOLD_STAGES 10u
/** Register A's feedback taps, Figure 5-1: stages 2, 3, 6, 8, 9 and 10. */
#define DP_CCSDS_415_GOLD_TAPS_A 934u
/** Register B's feedback taps, Figure 5-1: stages 1, 2, 3, 5, 6 and 10. */
#define DP_CCSDS_415_GOLD_TAPS_B 567u
/** Register B's initial value, Figure 5-1: stages 1, 4 and 7. The same for
 *  every mission. */
#define DP_CCSDS_415_GOLD_SEED_B 73u
/** Register A's initial value the point is tested with. It is the mission's
 *  own, and this one is Figure 5-2's example: code number 365 of PN Code
 *  Library Table 1. */
#define DP_CCSDS_415_GOLD_SEED_A_TEST 350u
/** The default capture rate, complex samples a second. The rate is the
 *  caller's, not the point's. */
#define DP_CCSDS_415_FS 11e6
/** Data symbols a second the point is tested at; not the standard's only
 *  rate. */
#define DP_CCSDS_415_SYM_TEST 3000.0
/** The band's low end, F_fwd, Hz. */
#define DP_CCSDS_415_FC_LO 2.2e9
/** The band's high end, F_fwd, Hz. */
#define DP_CCSDS_415_FC_HI 2.8e9
/** The Doppler uncertainty about best lock, one side, Hz. */
#define DP_CCSDS_415_SPAN_HZ 1500.0
/** R_env, the residual Doppler's rate the receiver meets, Hz/s
 *  (async-dsss-receiver.md §1.8: the pass model's timing envelope times
 *  Earth's rotation factor, rounded up). The pass model is the test
 *  fixture's (dp_s415_r_env(), native/tests/dp_s415_test.h), and a test
 *  holds the two equal, so this is derived, never fitted. */
#define DP_CCSDS_415_R_ENV_HZ_S 11.0
/** The largest Doppler of a link with no pre-compensation, one side, ppm of
 *  the carrier: a pass from 350 km up, seen above 10 degrees, any
 *  inclination, the Earth turning. The pass model's, rounded up, and held to
 *  it by a test; no oscillator error is in it. */
#define DP_CCSDS_415_RAW_SPAN_PPM 25.51
/** The fastest that Doppler moves, ppm of the carrier a second: overhead, on
 *  the lowest pass. As #DP_CCSDS_415_RAW_SPAN_PPM. */
#define DP_CCSDS_415_RAW_RATE_PPM_S 0.607
/** The sensitivity floor, Es/N0 dB. */
#define DP_CCSDS_415_FLOOR_ESN0_DB 4.0
/** Symbols a frame. */
#define DP_CCSDS_415_FRAME_SYM 1000u
/** How long a 415.1 receiver holds on when the signal disappears, seconds: a
 *  new signal waits for the old one to be let go, so it is short. */
#define DP_CCSDS_415_FADE_HOLD_S 0.3
/** Of a frame's symbols, the code-only ones that open it. */
#define DP_CCSDS_415_CODE_ONLY_SYM 275u
/** The lock allocation from arrival, s: 415.1-B-1 §7.4.1's acquisition
 *  time, and the owner's "typically allocated 20 seconds to lock". */
#define DP_CCSDS_415_LOCK_S 20.0

/**
 * @brief Chips a second at carrier @p fc: F_fwd x 31 / (221 x 96)
 *        (415.1-B-1 table 4-1). Fast math off: the same bits everywhere.
 *        Python: doppler.ccsds.ccsds415_chip_rate().
 *
 * @param fc  The carrier, F_fwd, Hz.
 * @return The chip rate, chips/s.
 *
 * @code
 * printf ("%.6f\n", dp_ccsds_415_chip_rate (2.8e9));   // 4091251.885370
 * @endcode
 */
double dp_ccsds_415_chip_rate (double fc);

/**
 * @brief C/N0, dB-Hz, of an Es/N0 at @p symbol_rate.
 *        Python: doppler.ccsds.ccsds415_cn0().
 *
 * @param esn0_db      Es/N0, dB.
 * @param symbol_rate  Data symbols a second, > 0; DP_CCSDS_415_SYM_TEST
 *                     unless yours differs.
 * @return `esn0_db + 10 log10(symbol_rate)`, dB-Hz.
 *
 * @code
 * printf ("%.4f\n", dp_ccsds_415_cn0 (DP_CCSDS_415_FLOOR_ESN0_DB,
 *                                     DP_CCSDS_415_SYM_TEST)); // 38.7712
 * @endcode
 */
double dp_ccsds_415_cn0 (double esn0_db, double symbol_rate);

/**
 * @brief The numbers a scene at the point is built from, at one carrier:
 *        what dp_ccsds_415_scene() returns.
 */
typedef struct
{
  /** Chips a second, dp_ccsds_415_chip_rate(). */
  double chip_rate;
  /** The rate converter's ratio from an emitter at `spc` samples a chip to
   *  the capture: sample_rate / (spc x chip_rate). */
  double ratio;
  /** The Doppler at the first sample in ppm of the carrier, the unit
   *  dp_doppler_channel_create() takes: start_hz / fc x 1e6. */
  double start_ppm;
  /** R_env in ppm of the carrier a second: DP_CCSDS_415_R_ENV_HZ_S / fc x
   *  1e6. */
  double rate_ppm_s;
} dp_ccsds_415_scene_t;

/**
 * @brief The scene's derived numbers at carrier @p fc, computed once so a
 *        C program and its Python twin read the same bits.
 *
 * @p spc and @p start_hz are the scene's choices, not the point's: the
 * emitter's samples a chip and the Doppler it starts at. Fast math is off,
 * so the result does not depend on the compiler. Its Python face is
 * `doppler.ccsds.ccsds415_scene()`, which returns a `Ccsds415Scene` record
 * (dp_ccsds415_scene() in `doppler/ccsds/ccsds_core.h`).
 *
 * @param fc           The carrier, Hz.
 * @param spc          The emitter's samples a chip, > 0.
 * @param start_hz     The Doppler at the scene's first sample, Hz.
 * @param sample_rate  The capture rate, samples/s, > 0.
 * @return The scene's numbers.
 *
 * @code
 * dp_ccsds_415_scene_t s = dp_ccsds_415_scene (2.2e9, 2.0, -13.75, 11e6);
 * printf ("%.17g %.17g\n", s.start_ppm, s.rate_ppm_s);
 * // -0.0062499999999999995 0.0050000000000000001
 * @endcode
 */
dp_ccsds_415_scene_t dp_ccsds_415_scene (double fc, double spc,
                                       double start_hz, double sample_rate);

/**
 * @brief The specification point at one carrier and capture rate: what a
 *        program needs to build a signal at the point, or to size an object
 *        for it. What dp_ccsds_415_point() returns.
 *
 * A field that is also an argument of dp_async_dsss_receiver_create() has
 * that argument's name.
 */
typedef struct
{
  double carrier_freq_hz;     /**< The caller's carrier, F_fwd, Hz. */
  double sample_rate;         /**< The caller's capture rate, samples/s. */
  double chip_rate;           /**< Chips a second at that carrier:
                                   dp_ccsds_415_chip_rate(). */
  double samples_per_chip;    /**< sample_rate / chip_rate; not a whole
                                   number in general. */
  double symbol_rate;         /**< The caller's data symbols a second. */
  double doppler_uncertainty; /**< The Doppler uncertainty about best lock,
                                   one side, Hz: DP_CCSDS_415_SPAN_HZ. */
  double doppler_rate;        /**< The fastest the residual Doppler moves,
                                   Hz/s: DP_CCSDS_415_R_ENV_HZ_S. */
  double floor_esn0_db;       /**< The sensitivity floor, Es/N0 dB:
                                   DP_CCSDS_415_FLOOR_ESN0_DB. */
  double cn0_dbhz;            /**< The C/N0 the receiver is sized at, dB-Hz:
                                   dp_ccsds_415_cn0() of floor_esn0_db, at
                                   symbol_rate. */
  double code_only_s;         /**< How long a frame's code-only opening
                                   lasts, s: code_only_sym / symbol_rate. */
  size_t code_len;            /**< Chips a code period: DP_CCSDS_415_SF. */
  size_t frame_sym;           /**< Symbols a frame:
                                   DP_CCSDS_415_FRAME_SYM. */
  size_t code_only_sym;       /**< Of a frame's symbols, the ones of code
                                   alone that open it:
                                   DP_CCSDS_415_CODE_ONLY_SYM. */
  double carrier_lo_hz;       /**< The band's low end, Hz:
                                   DP_CCSDS_415_FC_LO. */
  double carrier_hi_hz;       /**< The band's high end, Hz:
                                   DP_CCSDS_415_FC_HI. */
} dp_ccsds_415_point_t;

/**
 * @brief The point's numbers at carrier @p fc, for a capture at
 *        @p sample_rate, in one record.
 *
 * The constants are the ones named in this file; the chip rate, the samples
 * a chip and the C/N0 are computed from them. `chip_rate` is the value
 * dp_ccsds_415_rx() and dp_ccsds_415_scene() give at the same carrier.
 *
 * Nothing is refused and nothing is allocated: a carrier or a rate the point
 * cannot build a receiver at gives the arithmetic's result, and
 * dp_ccsds_415_rx() is what refuses it. The carrier may lie outside
 * `carrier_lo_hz` to `carrier_hi_hz`.
 *
 * Its Python face is `doppler.ccsds.ccsds415_point()`, which returns a
 * `Ccsds415Point` record (dp_ccsds415_point() in `doppler/ccsds/ccsds_core.h`).
 *
 * @param fc           The carrier, F_fwd, Hz, > 0.
 * @param sample_rate  The capture's rate, complex samples/s, > 0;
 *                     DP_CCSDS_415_FS unless yours differs.
 * @param symbol_rate  Data symbols a second, > 0; DP_CCSDS_415_SYM_TEST
 *                     unless yours differs.
 * @return The point's numbers.
 *
 * @code
 * dp_ccsds_415_point_t p
 *     = dp_ccsds_415_point (DP_CCSDS_415_FC_LO, DP_CCSDS_415_FS,
 *                           DP_CCSDS_415_SYM_TEST);
 * printf ("%.6f %zu %.0f\n", p.chip_rate, p.code_len, p.symbol_rate);
 * // 3214555.052790 1023 3000
 * @endcode
 */
dp_ccsds_415_point_t dp_ccsds_415_point (double fc, double sample_rate,
                                         double symbol_rate);

/** The lowest carrier the point builds a receiver at, Hz, for data at
 *  @p symbol_rate: where a symbol is one code period (DP_CCSDS_415_SF chips).
 *  Below it the chip rate is under that product, a symbol is shorter than a
 *  code period, and the receiver's carrier error, read over a code period
 *  free of symbol transitions, has no such period. About 2.1004 GHz at
 *  DP_CCSDS_415_SYM_TEST. */
#define DP_CCSDS_415_RX_FC_MIN(symbol_rate)                                  \
  ((double)DP_CCSDS_415_SF * (symbol_rate) * (221.0 * 96.0) / 31.0)
/** The highest carrier the point builds a receiver at, Hz, for a capture at
 *  @p sample_rate: where the chip rate reaches it. Above it a chip is
 *  shorter than a sample. About 7.528 and 8.213 GHz at 11 and 12 MSa/s. */
#define DP_CCSDS_415_RX_FC_MAX(sample_rate)                                  \
  ((sample_rate) * (221.0 * 96.0) / 31.0)

/**
 * @brief The async DSSS receiver's create arguments at the point, every
 *        one but the code and the frame: what dp_ccsds_415_rx() fills.
 *
 * One field per such parameter of dp_async_dsss_receiver_create(), in its
 * order and under its name; the point's frame is dp_ccsds_415_frame_default(); that function's documentation says what each does.
 * The receiver view (dp_async_dsss_receiver_create_ccsds415()), the pool
 * view (dp_async_dsss_pool_create_ccsds415()) and the receiver's test all
 * read this one record, so the point's arguments are written once.
 */
typedef struct
{
  double chip_rate;   /**< dp_ccsds_415_chip_rate() of the carrier. */
  double symbol_rate; /**< The caller's; DP_CCSDS_415_SYM_TEST by
                           default. */
  double sample_rate; /**< The caller's; DP_CCSDS_415_FS by default. */
  int    m;           /**< 2: BPSK. */
  double cn0_dbhz;    /**< dp_ccsds_415_cn0() of the Es/N0 floor at that
                           symbol rate. */
  double pfa;         /**< 1e-3. */
  double pd;          /**< 0.9. */
  double doppler_uncertainty;       /**< DP_CCSDS_415_SPAN_HZ, or without
                                         pre-compensation
                                         DP_CCSDS_415_RAW_SPAN_PPM of the
                                         carrier. */
  size_t segments;                  /**< 4. */
  size_t sps;                       /**< 8. */
  int    differential;              /**< 0: coherent demap. */
  double refine_max_error_db;       /**< 0.5. */
  size_t refine_samples_per_symbol; /**< 4. */
  double refine_design_margin_db;   /**< 14.0. */
  size_t refine_n_fft;              /**< 64. */
  size_t refine_zero_pad;           /**< 8. */
  bool   refine_sequential;         /**< false. */
  size_t refine_max_n_blocks;       /**< 100000. */
  double carrier_freq_hz;           /**< The caller's carrier. */
  double fade_hold_s;            /**< The caller's. */
  bool   reacquire;              /**< true, unless fade_hold_s is 0. */
  double doppler_rate; /**< DP_CCSDS_415_R_ENV_HZ_S, or without
                            pre-compensation DP_CCSDS_415_RAW_RATE_PPM_S of
                            the carrier. */
  bool   refine;       /**< The caller's. */
} dp_ccsds_415_rx_t;

/**
 * @brief Fills @p a with the receiver's create arguments at the point, or
 *        refuses with the reason.
 *
 * The caller's choices are the code's length, the carrier, the
 * hold time, the refine stage, the capture's sample rate, the symbol rate
 * and whether the link is pre-compensated; everything
 * else is the point's (dp_ccsds_415_rx_t says which). Refused, each with
 * its own sentence in @p why: a code that is not DP_CCSDS_415_SF chips; a
 * sample rate or a symbol rate that is not finite and above 0; a carrier that
 * is not finite, below DP_CCSDS_415_RX_FC_MIN at that symbol rate or above
 * DP_CCSDS_415_RX_FC_MAX at that sample rate; a negative or NaN @p fade_hold_s.
 *
 * @param a                Filled on success; untouched on a refusal.
 * @param code_len         The code's chips; the point's is 1,023.
 * @param carrier_freq_hz  The carrier, F_fwd, Hz.
 * @param fade_hold_s      How long to hold on when the signal disappears, s:
 *                         #DP_CCSDS_415_FADE_HOLD_S unless yours differs.
 *                         After that the receiver searches again. 0 never
 *                         lets go, and turns `reacquire` off.
 * @param refine           The refine stage on or off.
 * @param sample_rate      The capture's rate, complex samples/s;
 *                         DP_CCSDS_415_FS unless yours differs.
 * @param precompensated   Whether the transmitter takes the pass's Doppler
 *                         out. It sets doppler_uncertainty and doppler_rate.
 * @param symbol_rate      Data symbols a second; DP_CCSDS_415_SYM_TEST unless
 *                         yours differs. It sets cn0_dbhz.
 * @param why              Set to the reason on a refusal; may be NULL.
 * @return 0, or -1 with @p why set.
 *
 * @code
 * dp_ccsds_415_rx_t a;
 * const char       *why = NULL;
 * if (dp_ccsds_415_rx (&a, 1023, 2.0e9, 0.0, true, DP_CCSDS_415_FS, true,
 *                      DP_CCSDS_415_SYM_TEST, &why))
 *   printf ("%s\n", why);
 * // carrier_freq_hz is below DP_CCSDS_415_RX_FC_MIN at this symbol_rate
 * // (about 2.1004 GHz at 3,000): its chip rate is under 1,023 x
 * // symbol_rate, so a symbol is shorter than a code period
 * @endcode
 */
int dp_ccsds_415_rx (dp_ccsds_415_rx_t *a, size_t code_len,
                     double carrier_freq_hz, double fade_hold_s,
                     bool refine, double sample_rate, bool precompensated,
                     double symbol_rate, const char **why);

#ifdef __cplusplus
}
#endif

#endif /* DP_CCSDS_415_H */
