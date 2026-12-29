/**
 * @file async_dsss_receiver_common.h
 * @brief The certification's operating point, receiver and stimulus, shared
 *        by the two harnesses that measure the receiver there.
 *
 * `async_dsss_receiver_lock.c` (arrival, dropout, EVM and false lock) and
 * `async_dsss_receiver_ber.c` (the error rate against the BPSK bound) measure
 * ONE receiver on ONE stimulus, so its geometry, its configuration and the
 * stimulus helpers live here once. A second copy would let the two drift
 * apart, and the error rate would then describe a receiver the rest of the
 * certification never ran.
 *
 * Operating point. A 1023-chip Gold code (CCSDS #365) at 3.069 Mcps, two
 * samples a chip, so one code epoch -- the feed block -- is 2,046 samples,
 * 333.3 us, and 1/T_E is 3 kHz; asynchronous BPSK data at 2,700 sym/s. The
 * receiver is the searching flavor at the binding's defaults (pfa 1e-3, the
 * 0.5 dB look-back, the refine's 64-point FFT), its own search over
 * +/-1/T_E and its design C/N0 the true one.
 *
 * Stimulus. The emitter is the shipped continuous-DSSS synth
 * (dp_dsss_cont_emitter) sending the harness's own bits, one per symbol, and
 * the noise the shipped awgn generator, sized by dp_awgn_amplitude_for_snr()
 * from the C/N0 for a unit-power emitter. Nothing here builds a chip, a bit
 * or a sigma by hand.
 */
#ifndef ASYNC_DSSS_RECEIVER_COMMON_H
#define ASYNC_DSSS_RECEIVER_COMMON_H

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/clib_common.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "dp_rng_test.h"
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SF 1023u
#define SPC 2u
#define TE (SF * SPC) /* one epoch, the feed block: 2046 samples */
#define CHIP_RATE 3.069e6
#define FS (CHIP_RATE * (double)SPC)
#define SYM_RATE 2700.0
#define CPS (CHIP_RATE / SYM_RATE) /* chips a symbol, 1136.7 */
#define SPAN (FS / (double)TE)     /* 1/T_E: 3,000 Hz                */
#define EPOCH_MS (1e3 * (double)TE / FS)

/* C/N0 for an Es/N0 at this symbol rate. */
static inline double
cn0_of (double esn0_db)
{
  return esn0_db + 10.0 * log10 (SYM_RATE);
}

/* The receiver: the searching flavor at the binding's defaults
   (objects/async_dsss_receiver.toml), its own search over +/-1/T_E. */
static inline dp_async_dsss_receiver_state_t *
make_rx (const uint8_t *code, double cn0_dbhz)
{
  return dp_async_dsss_receiver_create (
      code, SF, CHIP_RATE, SYM_RATE, CHIP_RATE * (double)SPC, 2, cn0_dbhz,
      1e-3, 0.9, SPAN, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000, 0.0, 0.0,
      false, NULL, 0.0, true, -1, 0, 0.0);
}

/* The noise: the shipped awgn, its amplitude the library's answer for a
   unit-power emitter at this C/N0 over fs. */
static inline dp_awgn_state_t *
make_noise (uint32_t seed, double cn0_dbhz)
{
  return dp_awgn_create (
      seed * 7919u + 1u,
      dp_awgn_amplitude_for_snr ((float)(cn0_dbhz - 10.0 * log10 (FS)), 1.0f));
}

/* A trial's own stream: adjacent seeds share their first xorshift draws,
   so the golden-ratio mix spreads them (dp_rng_test.h's note). */
static inline uint32_t
trial_rng (uint32_t seed)
{
  uint32_t st = seed * 0x9e3779b9u;
  for (int w = 0; w < 4; w++)
    (void)dp_xs32 (&st);
  return st;
}

/* The data, one 0/1 bit a symbol, from the trial's stream. */
static inline uint8_t *
draw_bits (uint32_t *st, size_t n)
{
  uint8_t *bits = dp_xmalloc (n);
  for (size_t i = 0; i < n; i++)
    bits[i] = dp_bit (st) < 0 ? 1u : 0u;
  return bits;
}

/* The symbol carrying sample `n` of the emitter's stream: its chip over
   the chips a symbol, the synth's own clock to within one symbol. */
static inline size_t
symbol_at (size_t n)
{
  return (size_t)((double)n / (double)SPC / CPS);
}

/* Whole blocks covering `samples`. */
static inline size_t
blocks_for (size_t samples)
{
  return (samples + TE - 1) / TE;
}

/* The stream index of the receiver's polarity declaration (the code-only
   reference, dp_async_dsss_receiver_configure_reference()), polled once a
   call: the first time dp_async_dsss_receiver_get_polarity_known() reads 1
   after a call, `*decl` takes `n_before`, the outputs delivered BEFORE that
   call, and the poll returns 1. `*decl` is SIZE_MAX until then, and the
   caller resets it to SIZE_MAX to watch a new stream: a new track follows
   dp_async_dsss_receiver_reset(), which clears polarity_known (pinned by
   neither a test nor the getter's doc yet: #3624).

   Why the call's start. The receiver flips the output that completes its
   window and every output after it, inside the call that declares
   (adr_ref_apply: push, detect, then flip the same output), so outputs of
   that call are already corrected. The end of the call would read them in
   the old sense: one error a symbol the call carried before the end, which
   is what 2.2 GHz seed 6 (one output) and 2.8 GHz seed 12 (two) showed at
   10 dB in the pull-in cell (#3602).

   The bound. An exact index is not available to a caller: the getter is
   read once a call, and neither configure_reference nor
   get_polarity_known names the output the flip starts at. When the window
   completes at an output after the call's first, the outputs before it in
   that call are counted as declared while still unflipped: one-sided, at
   most (outputs in the call - 1), at most one at a 4096-sample push and
   3000 sym/s. The exact index is #3622.

   Shared by the harnesses that score from the declaration
   (payload_ber_trial.c, async_dsss_receiver_pullin.c), so "where the
   receiver's polarity is known" is one rule in both. */
static inline int
rx_note_declaration (const dp_async_dsss_receiver_state_t *rx, size_t *decl,
                     size_t n_before)
{
  if (*decl != SIZE_MAX || !dp_async_dsss_receiver_get_polarity_known (rx))
    return 0;
  *decl = n_before;
  return 1;
}

/* The lock rules the receiver decides by, read from the receiver at the end
   of a run, beside a --tlm-trace capture as <path>-rules. The capture's
   sidecar has no field for them, so they are their own file. */
static inline int
rx_tlm_rules_write (const dp_async_dsss_receiver_state_t *rx, const char *path)
{
  const size_t n    = strlen (path) + 7;
  char        *name = dp_xmalloc (n);
  (void)snprintf (name, n, "%s-rules", path);
  FILE *f = fopen (name, "w");
  if (!f)
    {
      free (name);
      return 1;
    }
  const struct
  {
    const char       *rule;
    const char       *probe;
    dp_lockdet_rule_t r;
  } rows[] = {
    { "sym", "rx.sym.lock", dp_async_dsss_receiver_get_sym_lock_rule (rx) },
    { "car", "rx.car.lock", dp_async_dsss_receiver_get_car_lock_rule (rx) },
    { "code", "rx.code.lock", dp_async_dsss_receiver_get_code_lock_rule (rx) },
    { "demod", "rx.demod.lock",
      dp_async_dsss_receiver_get_demod_lock_rule (rx) },
    { "demod_sync", "rx.demod.sync.lock",
      dp_async_dsss_receiver_get_demod_sync_lock_rule (rx) },
  };
  (void)fprintf (f, "rule,probe,up_thresh,down_thresh,n_up,n_down\n");
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    (void)fprintf (f, "%s,%s,%.17g,%.17g,%u,%u\n", rows[i].rule, rows[i].probe,
                   rows[i].r.up_thresh, rows[i].r.down_thresh, rows[i].r.n_up,
                   rows[i].r.n_down);
  free (name);
  return fclose (f) == 0 ? 0 : 1;
}

/* A --tlm-trace capture's end: close it (DP_OK means nothing was lost),
   destroy it and write the lock rules beside it as <path>-rules. Returns 0
   when all three succeed; the records the ring dropped go to *dropped. */
static inline int
rx_tlm_capture_finish (dp_tlm_capture_t                     *cap,
                       const dp_async_dsss_receiver_state_t *rx,
                       const char *path, uint64_t *dropped)
{
  const int rc = dp_tlm_capture_close (cap);
  if (dropped)
    *dropped = dp_tlm_capture_dropped (cap);
  dp_tlm_capture_destroy (cap);
  return rc == DP_OK && rx_tlm_rules_write (rx, path) == 0 ? 0 : 1;
}

/** @brief The receiver's carrier loop bandwidth, normalized to the symbol
 *  rate: what a settling budget in symbols takes. The loop updates once a
 *  code period; the demodulator's own carrier loop is off. */
static inline double
adsss_carrier_bn_symbol (const dp_async_dsss_receiver_state_t *rx)
{
  return rx->bn_carrier * rx->chip_rate
         / ((double)rx->code_len * rx->symbol_rate);
}

#endif /* ASYNC_DSSS_RECEIVER_COMMON_H */
