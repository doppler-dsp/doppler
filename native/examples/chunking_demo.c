/*
 * chunking_demo.c -- work through a recording in chunks.
 *
 * Writes a recording, then reads it, tunes and decimates it, and writes the
 * result, 65,536 samples at a time: the memory it needs is two chunks,
 * however long the recording is. Then one call on the whole recording has to
 * give the same bits.
 *
 *   make build
 *   ./build/native/examples/chunking_demo
 */
#include <doppler/doppler.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHUNK DP_STREAM_BLOCK
#define CHUNKS 10
#define FS 1e6 /* samples a second */
#define RECORDING "chunking_demo_in.raw"
#define RESULT "chunking_demo_out.raw"

/* A raw file of complex float samples, with no second file beside it. */
static dp_wfm_writer_state_t *
create_file (const char *path, double fs)
{
  return dp_wfm_writer_create (path, fs, DP_WFM_FT_RAW,
                               DP_WFM_READER_STYPE_CF32, 0, 0.0, 0, 0.0, 0.0,
                               false);
}

static dp_wfm_reader_state_t *
open_file (const char *path)
{
  return dp_wfm_reader_create (path, DP_WFM_READER_STYPE_CF32, 0);
}

int
main (void)
{
  /* The outputs of one call fit in a buffer of _max_out() samples. */
  dp_ddc_state_t *ddc = dp_ddc_create (-0.1, 0.25, 0);
  const size_t    cap = dp_ddc_execute_max_out (ddc, CHUNK);
  float _Complex *in  = malloc (CHUNK * sizeof *in);
  float _Complex *out = malloc (cap * sizeof *out);

  /* A signal doppler makes, written a chunk at a time. */
  dp_awgn_state_t       *noise = dp_awgn_create (1, 0.1f);
  dp_wfm_writer_state_t *w     = create_file (RECORDING, FS);
  for (int i = 0; i < CHUNKS; i++)
    dp_wfm_writer_write (w, in, dp_awgn_generate (noise, CHUNK, in, CHUNK));
  dp_wfm_writer_destroy (w);

  /* The loop: read() returns 0 at the end of the file. */
  dp_wfm_reader_state_t *r = open_file (RECORDING);
  size_t                 n, n_in = 0, n_out = 0;
  w = create_file (RESULT, FS * dp_ddc_get_rate (ddc));
  while ((n = dp_wfm_reader_read (r, CHUNK, in, CHUNK)) > 0)
    {
      n_in += n;
      n_out += dp_wfm_writer_write (w, out,
                                    dp_ddc_execute (ddc, in, n, out, cap));
    }
  dp_wfm_writer_destroy (w);
  dp_wfm_reader_destroy (r);

  /* The proof: everything in one call, from the start. */
  dp_ddc_reset (ddc);
  const size_t    all    = dp_ddc_execute_max_out (ddc, n_in);
  float _Complex *whole  = malloc (n_in * sizeof *whole);
  float _Complex *one    = malloc (all * sizeof *one);
  float _Complex *chunks = malloc (all * sizeof *chunks);

  r = open_file (RECORDING);
  n = dp_wfm_reader_read (r, n_in, whole, n_in);
  dp_wfm_reader_destroy (r);
  const size_t n_one = dp_ddc_execute (ddc, whole, n, one, all);

  r = open_file (RESULT);
  n = dp_wfm_reader_read (r, all, chunks, all);
  dp_wfm_reader_destroy (r);
  const int same = n == n_one && n == n_out && n > 0
                   && memcmp (chunks, one, n * sizeof *one) == 0;

  printf ("%zu samples in, %zu out, in chunks of %d\n", n_in, n_out, CHUNK);
  printf ("one call on everything: %s\n",
          same ? "the same bits" : "DIFFERENT");

  remove (RECORDING);
  remove (RESULT);
  free (chunks);
  free (one);
  free (whole);
  free (out);
  free (in);
  dp_awgn_destroy (noise);
  dp_ddc_destroy (ddc);
  return same ? 0 : 1;
}
