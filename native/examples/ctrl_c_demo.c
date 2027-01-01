/* ctrl_c_demo.c -- doppler at full speed, until you press Ctrl+C.
 *
 * cc ctrl_c_demo.c -o ctrl_c_demo $(pkg-config --cflags --libs doppler_stream)
 *
 *   ./ctrl_c_demo            ten 415 receivers
 *   ./ctrl_c_demo disk       captures of 1 GB, over and over
 *   ./ctrl_c_demo record     a paced signal into a file
 *   ./ctrl_c_demo follow     reads that file as it grows
 *   ./ctrl_c_demo send       over NATS, as fast as it goes
 *   ./ctrl_c_demo receive    and takes them again
 *   ./ctrl_c_demo request    asks, and waits for the reply
 *   ./ctrl_c_demo reply      answers
 *
 * Samples into a pipe, on Linux and macOS, and in PowerShell:
 *
 *   ./ctrl_c_demo stdout | cat > /dev/null
 *   ./ctrl_c_demo stdout | Out-Null
 *
 * Start a pair in two windows and stop whichever you like: the other one
 * waits. Only `follow` needs its `record` first. The last four need a NATS
 * server on this machine: `nats-server -js`.
 */
#include <doppler/doppler.h>

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENDPOINT "nats://127.0.0.1:4222/ctrl_c_demo"
#define ASK ENDPOINT "_ask"
#define DISK "ctrl_c_demo.blue"
#define RECORD "ctrl_c_demo.cf32"
#define FS 1e6           /* of the file's signal, samples a second */
#define BLOCK (1u << 17) /* samples */
#define GB (1u << 30)    /* bytes */
#define RECEIVERS 10
#define OCTETS 2 /* of data in each 415 frame */

static float _Complex block[BLOCK];

/* Every mode calls this once a block. It returns 0 when it is time to stop.
   The status goes to stderr: stdout is for samples. */
static int
go_on (size_t samples)
{
  static uint64_t start, shown;
  static double   total;
  const uint64_t  now = dp_get_timestamp_ns ();
  if (!start)
    start = shown = now;
  total += (double)samples;
  if (now - shown > 250000000) /* ns */
    {
      shown = now;
      fprintf (stderr, "\r%10.0f MSa  %7.1f MSa/s", total / 1e6,
               total * 1e3 / (double)(now - start));
    }
  return !dp_interrupted ();
}

/* A stop is not an error. Anything else is, and says why. */
static int
ended (int rc)
{
  if (rc == DP_OK || dp_interrupted ())
    return 0;
  fprintf (stderr, "\n%s\n", dp_strerror (rc));
  return 1;
}

static int
no_server (void)
{
  if (dp_interrupted ())
    return 0;
  fprintf (stderr, "No NATS server answers on port 4222: start "
                   "`nats-server -js` first.\n");
  return 1;
}

static int
receivers (void)
{
  uint8_t          code[DP_CCSDS_415_SF];
  dp_gold_state_t *gold = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  if (!gold)
    return 1;
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);

  /* A second of one satellite's signal, received again and again. */
  const double             chips = dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_LO);
  const double             fs    = 2 * chips;
  const size_t             n     = (size_t)fs;
  dp_ccsds_415_frame_cfg_t cfg   = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  const uint8_t            data[8 * OCTETS] = { 1, 0, 1, 1 };
  uint8_t                  bits[8192];
  const size_t frame = dp_ccsds_415_period (&cfg, data, OCTETS, bits,
                                            sizeof bits, NULL, NULL);
  size_t       len = frame; /* one frame after another, for the whole second */
  while (frame && len <= DP_CCSDS_415_SYM_TEST && len + frame <= sizeof bits)
    {
      memcpy (bits + len, bits, frame);
      len += frame;
    }
  dp_wfm_synth_state_t *tx
      = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, fs, 0.0,
                             DP_WFM_SYNTH_SNR_CLEAN, 0, 1, 2, 15, 0, 0, 0.0);
  float _Complex             *signal = malloc (n * sizeof *signal);
  const char                 *why    = "out of memory";
  dp_async_dsss_pool_state_t *pool   = dp_async_dsss_pool_create_ccsds415 (
      code, sizeof code, RECEIVERS, DP_CCSDS_415_FC_LO, fs,
      DP_CCSDS_415_SYM_TEST, 0, &why);
  int rc = !tx || !signal || !pool
           || dp_wfm_synth_set_dsss_cont (tx, code, sizeof code,
                                          chips / DP_CCSDS_415_SYM_TEST,
                                          DP_WFM_DSSS_DATA_BITS, bits, len);
  if (rc)
    fprintf (stderr, "%s\n", why);
  else
    {
      dp_wfm_synth_steps (tx, signal, n);
      rc = dp_wfm_synth_data_ended (tx);
      if (rc)
        fprintf (stderr, "The frames ended before the second did.\n");
      else
        do
          dp_async_dsss_pool_push (pool, signal, n);
        while (go_on (n));
    }
  dp_async_dsss_pool_destroy (pool);
  dp_wfm_synth_destroy (tx);
  free (signal);
  return rc;
}

static int
to_stdout (void)
{
  int more = 1;
  while (more && fwrite (block, sizeof *block, BLOCK, stdout) == BLOCK)
    more = go_on (BLOCK);
  if (!more || errno != ENOSPC)
    return 0; /* stopped, or the program that reads our stdout has ended */
  perror ("\nstdout");
  return 1;
}

/* Write blocks to a new file until it holds `most` samples (0: no end) or
   it is time to stop. The pace, if there is one, is the clock's. Returns 1
   to go on, 0 after a stop, and -1 after an error, which it prints. */
static int
capture (const char *path, dp_wfm_filetype_t type, size_t most,
         dp_sample_clock_t *pace)
{
  FILE                  *f = fopen (path, "wb");
  dp_wfm_writer_state_t *w
      = f ? dp_wfm_writer_open (f, type, 0, 0, FS, 0.0, 0, 0.0) : NULL;
  int more = w ? 1 : -1;
  for (size_t n = 0; more > 0 && (!most || n < most); n += BLOCK)
    {
      if (pace)
        dp_sample_clock_pace (pace, BLOCK);
      more = dp_wfm_writer_write (w, block, BLOCK) == BLOCK ? go_on (BLOCK)
                                                            : -1;
    }
  if (w && dp_wfm_writer_close (w) != 0) /* completes the file */
    more = -1;
  if (more < 0)
    perror ("\nThe file is not complete");
  if (f)
    fclose (f);
  return more;
}

static int
disk (void)
{
  int more;
  do
    more = capture (DISK, DP_WFM_FT_BLUE, GB / sizeof *block, NULL);
  while (more > 0);
  return more < 0;
}

static int
record (void)
{
  dp_sample_clock_t clock;
  dp_sample_clock_init (&clock, FS, 0);
  return capture (RECORD, DP_WFM_FT_RAW, 0, &clock) < 0;
}

static int
follow (void)
{
  dp_wfm_reader_state_t *r = dp_wfm_reader_create_interruptible (RECORD, 0, 0);
  if (!r)
    {
      fprintf (stderr, "There is no recording yet: start `record` first.\n");
      return 1;
    }
  while (go_on (dp_wfm_reader_read_follow (r, BLOCK, block, BLOCK)))
    ;
  dp_wfm_reader_destroy (r);
  return 0;
}

static int
send (void)
{
  dp_pub_t *pub = dp_pub_create (ENDPOINT, DP_CF32);
  int       rc  = DP_OK;
  if (!pub)
    return no_server ();
  while (rc == DP_OK && go_on (BLOCK))
    rc = dp_pub_send_cf32 (pub, block, BLOCK, FS, 0.0);
  dp_pub_destroy (pub);
  return ended (rc);
}

static int
receive (void)
{
  dp_sub_t   *sub = dp_sub_create (ENDPOINT);
  dp_msg_t   *msg;
  dp_header_t header;
  int         rc;
  if (!sub)
    return no_server ();
  while ((rc = dp_sub_recv (sub, &msg, &header)) == DP_OK)
    {
      go_on (dp_msg_num_samples (msg));
      dp_msg_free (msg);
    }
  dp_sub_destroy (sub);
  return ended (rc);
}

static int
request (void)
{
  dp_req_t *line = dp_req_create (ASK);
  dp_msg_t *msg;
  size_t    size;
  int       rc;
  if (!line)
    return no_server ();
  dp_req_set_timeout (line, 1000); /* ms */
  while ((rc = dp_req_send (line, block, 8192)) == DP_OK)
    if ((rc = dp_req_recv (line, &msg, &size)) == DP_OK)
      {
        go_on (size / sizeof *block);
        dp_msg_free (msg);
      }
    else if (rc == DP_ERR_TIMEOUT) /* not started yet, or ended too early */
      fprintf (stderr, "\rWaiting for `reply`.");
    else
      break;
  dp_req_destroy (line);
  return ended (rc);
}

static int
reply (void)
{
  dp_rep_t *line = dp_rep_create (ASK);
  dp_msg_t *msg;
  size_t    size;
  int       rc;
  if (!line)
    return no_server ();
  while ((rc = dp_rep_recv (line, &msg, &size)) == DP_OK)
    {
      rc = dp_rep_send (line, dp_msg_data (msg), size);
      dp_msg_free (msg);
      if (rc != DP_OK)
        break;
      go_on (size / sizeof *block);
    }
  dp_rep_destroy (line);
  return ended (rc);
}

static const struct
{
  const char *name;
  int (*run) (void);
} modes[] = {
  { "receivers", receivers }, { "stdout", to_stdout }, { "disk", disk },
  { "record", record },       { "follow", follow },    { "send", send },
  { "receive", receive },     { "request", request },  { "reply", reply },
};

int
main (int argc, char **argv)
{
  dp_interrupt_on_signal (SIGINT); /* Ctrl+C ends every call that waits */
  const char *name = argc > 1 ? argv[1] : modes[0].name;
  for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++)
    if (strcmp (name, modes[i].name) == 0)
      {
        fprintf (stderr, "Press Ctrl+C to exit.\n");
        const int rc = modes[i].run ();
        if (dp_interrupted ())
          fprintf (stderr, "\nStopped.\n");
        return rc;
      }
  fprintf (stderr, "%s: no such mode\n", name);
  return 1;
}
