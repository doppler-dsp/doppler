/* async_dsss_pool_signal.h -- the emitters of async_dsss_pool_demo.c, as they
 * arrive: what is on the air and when, and one chain for each.
 *
 * It shows nothing of the pool. Each emitter is one CCSDS 415 frame after
 * another (dp_ccsds_415_period()) with doppler's PN as their data, spread by
 * the shipped `wfm_synth` continuous DSSS, taken to the capture's rate by
 * `RateConverter` and moved by `doppler_channel`.
 */
#ifndef ASYNC_DSSS_POOL_SIGNAL_H
#define ASYNC_DSSS_POOL_SIGNAL_H
#include <doppler/doppler.h>
#include <stdint.h>
#include <stdlib.h>

/* ── Setup: the 415.1-B-1 forward link ──────────────────────────────────────
 * The point's numbers are the library's (doppler/ccsds/ccsds_415.h), at the
 * low end of the band, 2.2 GHz. Each emitter's Doppler climbs at the point's
 * fastest. */
#define SF DP_CCSDS_415_SF
#define FS DP_CCSDS_415_FS
#define SYM_RATE DP_CCSDS_415_SYM_TEST
#define CARRIER_HZ DP_CCSDS_415_FC_LO
#define SEED_NOISE 5u
#define TX_SPC 2    /* an emitter's samples per chip */
#define CHUNK 8192u /* emitter samples a pass through the rate converter */
#define STAGE_CAP (2u * CHUNK + 64u) /* a pass's output at FS, at most */
#define N_PUSHES 760u                /* 3.9 s */

/* The emitters: name, Doppler on arrival (Hz), offset (samples into its first
   push, so the code phases sit hundreds of chips apart), the pushes it is on
   the air, [first, end), and its Es/N0 at the input, dB. D is 16 dB below A,
   and 2 dB above the link's floor. One table, read by the stream, the checks
   and the report. */
struct emitter
{
  const char *name;
  double      hz;
  size_t      offset;
  size_t      first, end;
  double      esn0_db;
};
static const struct emitter EMITTERS[] = {
  { "A", 1000.0, 200, 20, 760, 22.0 },
  { "B", -1200.0, 2100, 65, 265, 10.0 },
  { "C", 400.0, 200, 115, 760, 10.0 },
  { "D", -600.0, 500, 335, 760, 6.0 },
};
#define N_EM (sizeof EMITTERS / sizeof EMITTERS[0])

#define OCTETS 16u /* data octets in each frame, which is then 0.2 s long */

/** @brief One emitter as it arrives, clean, streamed: its frames spread at
 *  two samples a chip, the converter to the capture's rate, and its motion,
 *  which shifts the carrier and stretches the code together. */
struct source
{
  dp_ccsds_415_scene_t        s;
  size_t                      start;  /* the stream sample it arrives at */
  double                      late;   /* the chain's delay, chips */
  uint8_t                    *sent;   /* its frames, a period after another */
  size_t                      period; /* one frame's symbols, gap included */
  size_t                      data_off; /* where its data starts in them */
  dp_wfm_synth_state_t       *syn;
  dp_RateConverter_state_t   *rc;
  dp_doppler_channel_state_t *ch;
  float complex               clean[CHUNK];
  float complex               conv[STAGE_CAP];
  float complex               stage[STAGE_CAP]; /* output not yet used */
  size_t                      stage_len, stage_pos;
};

static void
source_close (struct source *e)
{
  if (!e)
    return;
  dp_wfm_synth_destroy (e->syn);
  dp_RateConverter_destroy (e->rc);
  dp_doppler_channel_destroy (e->ch);
  free (e->sent);
  free (e);
}

/** @brief Open emitter @p k on a stream pushed @p push samples at a time. Its
 *  frames carry its number as their spacecraft number, and its own PN as
 *  their data. They outlast its time on the air: the synth sends them once.
 *  NULL if a stage fails. */
static struct source *
source_open (const uint8_t *code, size_t k, size_t push)
{
  const struct emitter    *em  = &EMITTERS[k];
  dp_ccsds_415_frame_cfg_t cfg = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  cfg.scid                     = (unsigned)k;
  struct source *e             = calloc (1, sizeof *e);
  if (!e)
    return NULL;
  e->s     = dp_ccsds_415_scene (CARRIER_HZ, TX_SPC, em->hz, FS);
  e->start = em->first * push + em->offset;
  e->period
      = dp_ccsds_415_period (&cfg, NULL, OCTETS, NULL, 0, &e->data_off, NULL);
  const double air_s = (double)((em->end - em->first) * push) / FS;
  const size_t n
      = (size_t)(air_s / ((double)e->period / SYM_RATE)) + 2; /* frames */
  e->sent           = malloc (n * e->period);
  dp_pn_state_t *pn = dp_pn_create_mls (0, k + 1, 15, DP_PN_GALOIS);
  e->syn = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, TX_SPC * e->s.chip_rate,
                                0.0, DP_WFM_SYNTH_SNR_CLEAN, 0, 0, TX_SPC, 15,
                                0, DP_PN_GALOIS, 0.0);
  e->rc  = dp_RateConverter_create (e->s.ratio, 0);
  e->ch  = dp_doppler_channel_create (FS, CARRIER_HZ, e->s.start_ppm,
                                      e->s.rate_ppm_s);
  int ok = e->sent && pn && e->syn && e->rc && e->ch;
  if (ok)
    {
      for (size_t i = 0; i < n; i++)
        {
          uint8_t data[8 * OCTETS];
          dp_pn_generate (pn, sizeof data, data, sizeof data);
          dp_ccsds_415_period (&cfg, data, OCTETS, e->sent + i * e->period,
                               e->period, NULL, NULL);
        }
      /* The converter's delay is in its own input samples. */
      e->late = dp_RateConverter_get_group_delay (e->rc) / TX_SPC
                + dp_doppler_channel_get_delay_samples (e->ch) * e->s.chip_rate
                      / FS;
      ok      = dp_wfm_synth_set_dsss_cont (
                    e->syn, code, SF, e->s.chip_rate / SYM_RATE,
                    DP_WFM_DSSS_DATA_BITS, e->sent, n * e->period)
                == 0;
    }
  dp_pn_destroy (pn);
  if (!ok)
    {
      source_close (e);
      return NULL;
    }
  return e;
}

/** @brief Add the emitter's next @p n samples to @p x, times @p level. */
static void
source_add (struct source *e, float complex *x, size_t n, float level)
{
  for (size_t k = 0; k < n;)
    {
      if (e->stage_pos == e->stage_len)
        {
          /* Both output lengths vary by a sample from call to call: a
             fractional rate, and the stretched clock slipping. */
          dp_wfm_synth_steps (e->syn, e->clean, CHUNK);
          const size_t m = dp_RateConverter_execute (e->rc, e->clean, CHUNK,
                                                     e->conv, STAGE_CAP);
          e->stage_len   = dp_doppler_channel_execute (e->ch, e->conv, m,
                                                       e->stage, STAGE_CAP);
          e->stage_pos   = 0;
        }
      const size_t left = e->stage_len - e->stage_pos;
      const size_t take = left < n - k ? left : n - k;
      for (size_t i = 0; i < take; i++)
        x[k + i] += level * e->stage[e->stage_pos + i];
      e->stage_pos += take;
      k += take;
    }
}

/** @brief Whether the emitter's data has run out, and only silence is left. */
static int
source_ended (const struct source *e)
{
  return dp_wfm_synth_data_ended (e->syn);
}

#endif /* ASYNC_DSSS_POOL_SIGNAL_H */
