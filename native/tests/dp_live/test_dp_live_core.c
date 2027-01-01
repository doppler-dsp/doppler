/**
 * @file test_dp_live_core.c
 * @brief dp_live: the values, the message, the file, and who may write it.
 */
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/dp_live/dp_live_core.h"
#include "doppler/stream/stream.h"
#include "doppler/timing/timing_core.h"
#include "doppler/version.h"
#include "dp_live_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

static char text[DP_LIVE_MAX_BYTES];

/* A path of this run's own. */
static const char *
path_of (const char *name)
{
  static char p[4][512];
  static int  k;
  char       *out = p[k++ % 4];
  snprintf (out, sizeof p[0], "%s/dp_live_%llu_%s", dp_test_tmpdir (),
            (unsigned long long)dp_real_ns (), name);
  return out;
}

static void
wait_period (void)
{
  const uint64_t end = dp_mono_ns () + (uint64_t)(DP_LIVE_PERIOD_S * 1.05e9);
  while (dp_mono_ns () < end)
    {
    }
}

/* The JSON text now, or "". */
static const char *
now (const dp_live_t *v)
{
  (void)dp_live_read_json (v, text, sizeof text);
  return text;
}

static int
has (const dp_live_t *v, const char *part)
{
  return strstr (now (v), part) != NULL;
}

static int
values (void)
{
  const char *why  = NULL;
  const char *path = path_of ("values");
  dp_live_t  *v    = dp__live_create_why (path, &why);
  DP_REQUIRE_MSG (v, why);
  DP_CHECK (dp_live_problem (v) == NULL);
  DP_CHECK (dp_live_path (v) && !strcmp (dp_live_path (v), path));
  DP_CHECK (dp_live_read (v, text, sizeof text) == 0); /* nothing sent */

  DP_CHECK (dp_live_set (v, "elapsed", 12.5) == DP_OK);
  DP_CHECK (dp_live_set_text (v, "lock", "yes") == DP_OK);
  DP_CHECK (dp_live_set (v, "cn0", NAN) == DP_OK);
  DP_CHECK (dp_live_set (v, "esn0", INFINITY) == DP_OK);
  DP_CHECK (dp_live_set (v, "doppler", -1234.5) == DP_OK);
  DP_CHECK (dp_live_set (v, "frame.version", 1) == DP_OK);
  DP_CHECK (dp_live_set_text (v, "frame.data", "0f3a") == DP_OK);
  DP_CHECK (dp_live_set_text (v, "note", "a \"b\"\n") == DP_OK);

  /* Names that are the message's, and names that are none. */
  static const char *const NO[] = {
    "form", "version", "items", "name",  "items.a", "",     ".",
    "a.",   ".a",      "a..b",  "frame", "lock.x",  "x.y.", "frame.data.end",
    "ended"
  };
  for (size_t k = 0; k < sizeof NO / sizeof *NO; k++)
    DP_CHECK_MSG (dp_live_set (v, NO[k], 1) == DP_ERR_INVALID, NO[k]);
  DP_CHECK (dp_live_set (v, NULL, 1) == DP_ERR_INVALID);
  DP_CHECK (dp_live_set_text (v, "form", "1") == DP_ERR_INVALID);
  DP_CHECK (dp__live_set_mean (v, "form", 1) == DP_ERR_INVALID);

  DP_CHECK (dp_live_send (v) == DP_OK);
  char want[400];
  snprintf (want, sizeof want,
            "{\"form\":1,\"version\":\"%s\",\"elapsed\":12.5,\"lock\":\"yes\","
            "\"cn0\":null,\"esn0\":null,\"doppler\":-1234.5,"
            "\"frame\":{\"version\":1,\"data\":\"0f3a\"},"
            "\"note\":\"a \\\"b\\\"\\n\"}",
            DP_DOPPLER_VERSION);
  DP_CHECK_MSG (!strcmp (now (v), want), text);

  /* The header, in front of the same text. */
  dp_header_t  h;
  const size_t n = dp_live_read (v, text, sizeof text);
  DP_REQUIRE (n == sizeof h + strlen (want));
  memcpy (&h, text, sizeof h);
  DP_CHECK (h.magic == DP_STREAM_MAGIC && h.version == DP_WIRE_VERSION);
  DP_CHECK (h.kind == DP_KIND_VALUES && h.format == 0 && h.flags == 0);
  DP_CHECK (h.payload_bytes == strlen (want) && h.num_samples == 1);
  DP_CHECK (h.sequence == 0);
  const int64_t age = (int64_t)(dp_real_ns () - h.timestamp_ns);
  DP_CHECK (age >= 0 && age < 60000000000LL);
  DP_CHECK (!memcmp (text + sizeof h, want, strlen (want)));
  /* A byte too little gets nothing, and never a part. */
  DP_CHECK (dp_live_read (v, text, n - 1) == 0);
  DP_CHECK (dp_live_read (v, text, n) == n);
  DP_CHECK (dp_live_read_json (v, text, strlen (want)) == 0);
  DP_CHECK (text[0] == '\0');
  DP_CHECK (dp_live_read_json (v, text, strlen (want) + 1) == strlen (want));

  /* A value changes its kind, and back. */
  dp_live_set_text (v, "cn0", "low");
  dp_live_set (v, "lock", 3);
  dp_live_set_text (v, "note", NULL);
  dp_live_set_text (v, "frame.data", "1");
  wait_period ();
  DP_CHECK (dp_live_send (v) == DP_OK);
  DP_CHECK (has (v, "\"lock\":3,\"cn0\":\"low\""));
  DP_CHECK (has (v, "\"note\":null") && has (v, "\"data\":\"1\""));
  dp_live_set_text (v, "lock", "yes");

  /* Not yet time: nothing is sent, and the end sends what is set then. */
  dp_live_set (v, "elapsed", 99);
  DP_CHECK (dp_live_send (v) == DP_OK);
  DP_CHECK (!has (v, "\"elapsed\":99") && !has (v, "ended"));
  dp_live_destroy (v);

  dp_live_t *r = dp_live_open (path, &why);
  DP_REQUIRE_MSG (r, why);
  DP_CHECK (has (r, "\"elapsed\":99,\"lock\":\"yes\""));
  DP_CHECK (has (r, ",\"ended\":true}"));
  dp_live_read (r, &h, sizeof h); /* too small: leaves h */
  DP_CHECK (dp_live_read (r, text, sizeof text) > sizeof h);
  memcpy (&h, text, sizeof h);
  DP_CHECK (h.sequence == 2);
  /* A viewer only reads. */
  DP_CHECK (dp_live_set (r, "a", 1) == DP_ERR_INVALID);
  DP_CHECK (dp_live_lost (r, 1) == DP_ERR_INVALID);
  DP_CHECK (dp_live_send (r) == DP_ERR_INVALID);
  DP_CHECK (dp_live_item (r, "rx", 0) == NULL);
  dp_live_destroy (r);
  dp_live_destroy (NULL);
  remove (path);
  return 0;
}

static int
means (void)
{
  const char *path = path_of ("means");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  dp_live_t *at = dp_live_item (v, "rx", 1);
  DP_REQUIRE (at);
  dp__live_set_mean (at, "cn0", 40);
  dp__live_set_mean (at, "cn0", 43);
  dp__live_set_mean (v, "cn0", 7);
  dp_live_send (v);
  DP_CHECK (has (v, "{\"name\":\"rx.1\",\"cn0\":41.5}"));
  DP_CHECK (has (v, "\"cn0\":7"));
  /* The next has its own readings only; none leaves the last. */
  dp__live_set_mean (at, "cn0", 50);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "\"cn0\":50") && has (v, "\"cn0\":7"));
  /* None to read makes the mean none, and the next one starts it afresh. */
  dp__live_set_mean (at, "cn0", 90);
  dp__live_set_mean (at, "cn0", NAN);
  dp__live_set_mean (at, "cn0", 52);
  dp__live_set_mean (at, "cn0", 53);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "{\"name\":\"rx.1\",\"cn0\":52.5}"));
  dp__live_set_mean (at, "cn0", 50);
  dp__live_set_mean (at, "cn0", NAN);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "{\"name\":\"rx.1\",\"cn0\":null}"));
  dp__live_set_mean (at, "cn0", 51);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "{\"name\":\"rx.1\",\"cn0\":51}"));
  dp_live_destroy (v);
  remove (path);
  return 0;
}

static int
items_and_input (void)
{
  const char *path = path_of ("items");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  DP_CHECK (!dp_live_item (v, NULL, 0) && !dp_live_item (v, "", 0));
  dp_live_t *a = dp_live_item (v, "rx", 0), *b = dp_live_item (v, "rx", 10);
  dp_live_t *c = dp_live_item (v, "r", 0);
  DP_REQUIRE (a && b && c);
  DP_CHECK (a != b && a != c && a == dp_live_item (v, "rx", 0));
  DP_CHECK (b == dp_live_item (v, "rx", 10) && c == dp_live_item (v, "r", 0));
  DP_CHECK (dp_live_set (a, "name", 1) == DP_ERR_INVALID);
  dp_live_set_text (a, "lock", "yes");
  dp_live_set_text (b, "lock", "idle");
  dp_live_set (v, "antenna", 2);
  DP_CHECK (dp_live_set_speed (v, 50.0, 11e6) == DP_OK);
  dp_live_send (v);
  DP_CHECK (has (v, "\"items\":[{\"name\":\"rx.0\",\"lock\":\"yes\"},"
                    "{\"name\":\"rx.10\",\"lock\":\"idle\"},"
                    "{\"name\":\"r.0\"}],\"antenna\":2,"
                    "\"speed\":20,\"sample_rate\":11}"));
  /* A program that reports no input sends nothing of it. */
  DP_CHECK (!has (v, "input"));
  dp_live_set_speed (v, 0.0, 11e6);
  DP_CHECK (dp_live_lost (v, 0) == DP_OK);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "\"input\":{\"lost\":0,\"lost_ago\":null}"));
  DP_CHECK (has (v, "\"speed\":null"));
  dp_live_lost (v, 1000);
  dp_live_lost (b, 24);
  dp_live_lost (v, 0);
  dp_live_behind (v, 1.5);
  wait_period ();
  dp_live_send (v);
  const char *ago = strstr (now (v), "\"lost\":1024,\"lost_ago\":");
  DP_REQUIRE (ago);
  const double s = atof (ago + strlen ("\"lost\":1024,\"lost_ago\":"));
  DP_CHECK (s >= DP_LIVE_PERIOD_S && s < 30.0);
  DP_CHECK (has (v, "\"behind\":1.5"));
  dp_live_destroy (v);
  remove (path);
  return 0;
}

static int
fields (void)
{
  const char *path = path_of ("fields");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);

  /* [sync:5 | (no name):3 | key:33 | data:32 | crc:16]: no length field. */
  static const uint8_t sync[5] = { 1, 0, 1, 1, 0 }, no[3] = { 1, 1, 1 };
  uint8_t              key[33] = { 1, 1, 0, 1 };
  const dp_wfm_seq_t   s
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = 5 };
  const dp_wfm_seq_t u = { .kind = DP_WFM_SEQ_LITERAL, .bits = no, .len = 3 };
  const dp_wfm_seq_t k
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = key, .len = 33 };
  const dp_wfm_seq_t  d = { .kind = DP_WFM_SEQ_DATA, .len = 32 };
  dp_wfm_frame_desc_t f;
  memset (&f, 0, sizeof f);
  DP_REQUIRE (dp_wfm_frame_add_field (&f, "sync", &s, 1) >= 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&f, "", &u, 1) >= 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&f, "key", &k, 1) >= 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&f, "data", &d, 1) >= 0);
  uint8_t data[32], bits[73];
  for (int i = 0; i < 32; i++)
    data[i] = (uint8_t)(0xF00DBEEFu >> (31 - i) & 1u);
  DP_REQUIRE (dp_wfm_frame_assemble_data (&f, NULL, data, bits, 73) == 73);
  key[32] = 1;
  DP_REQUIRE (dp_wfm_frame_assemble_data (&f, NULL, data, bits, 73) == 73);

  DP_CHECK (dp__live_set_frame (v, &f, NULL, 0) == DP_OK);
  dp_live_send (v);
  DP_CHECK (has (v, "\"frame\":{\"sync\":null,\"key\":null,\"data\":null,"
                    "\"octets\":null}"));
  DP_CHECK (dp__live_set_frame (v, &f, bits, 73) == DP_OK);
  wait_period ();
  dp_live_send (v);
  /* 33 bits 1101 0…0 1: nine digits, the first of one bit. */
  DP_CHECK (has (v, "\"frame\":{\"sync\":22,\"key\":\"1a0000001\","
                    "\"data\":4027432687,\"octets\":9.125}"));
  DP_CHECK (dp__live_set_frame (v, &f, bits, 72) == DP_ERR_INVALID);
  wait_period ();
  dp_live_send (v);
  DP_CHECK (has (v, "\"sync\":null") && has (v, "\"octets\":null"));
  dp_live_destroy (v);

  /* A length field: a receiver knows one description, and each frame has a
     length of its own. */
  dp_ccsds_415_frame_t g, known;
  DP_REQUIRE (!dp_ccsds_415_frame_desc (&known, NULL, 256, NULL));
  v = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  static const size_t OCTETS[] = { 1, 256, 1017 };
  for (size_t i = 0; i < 3; i++)
    {
      DP_REQUIRE (!dp_ccsds_415_frame_desc (&g, NULL, OCTETS[i], NULL));
      dp_wfm_frame_desc_layout_t l;
      DP_REQUIRE (!dp_wfm_frame_desc_layout (&g.desc, &l));
      uint8_t *in  = (uint8_t *)calloc (8 * OCTETS[i], 1);
      uint8_t *all = (uint8_t *)malloc (l.frame_bits);
      DP_REQUIRE (in && all);
      in[8 * OCTETS[i] - 1] = 1; /* the last data bit: no bit is off by one */
      DP_REQUIRE (
          dp_wfm_frame_assemble_data (&g.desc, NULL, in, all, l.frame_bits)
          == l.frame_bits);
      DP_CHECK (dp__live_set_frame (v, &known.desc, all, l.frame_bits)
                == DP_OK);
      if (i)
        wait_period ();
      dp_live_send (v);
      uint64_t crc = 0, scid = 0;
      dp_wfm_frame_desc_field (&g.desc, all, l.frame_bits, "fecf", &crc, NULL);
      dp_wfm_frame_desc_field (&g.desc, all, l.frame_bits, "scid", &scid,
                               NULL);
      char want[160];
      snprintf (want, sizeof want, "\"length\":%zu,\"seq\":", OCTETS[i] + 6);
      DP_CHECK_MSG (has (v, want), want);
      snprintf (want, sizeof want, "\"fecf\":%llu,\"octets\":%zu}",
                (unsigned long long)crc, OCTETS[i] + 7);
      DP_CHECK_MSG (has (v, want), want);
      snprintf (want, sizeof want, "\"scid\":%llu,", (unsigned long long)scid);
      DP_CHECK_MSG (has (v, want), want);
      DP_CHECK (has (v, OCTETS[i] == 1 ? "\"data\":1," : "0001\",\"fecf\""));
      /* A bit less is no frame of that length. */
      DP_CHECK (dp__live_set_frame (v, &known.desc, all, l.frame_bits - 1)
                == DP_ERR_INVALID);
      free (in);
      free (all);
    }
  dp_live_destroy (v);
  remove (path);
  return 0;
}

/* A message goes out five times a second. One that fell due after the program
   was told "not yet" waits, or it would have old values in it. */
static int
when_due (void)
{
  const char *path = path_of ("due");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  const uint64_t period = (uint64_t)(DP_LIVE_PERIOD_S * 1e9);
  DP_CHECK (dp__live_due (v) == 1);
  dp_live_set (v, "a", 1);
  const uint64_t t0 = dp_mono_ns ();
  DP_CHECK (dp_live_send (v) == DP_OK);
  DP_CHECK (has (v, "\"a\":1}"));
  dp_live_set (v, "a", 2);
  DP_CHECK (dp_live_send (v) == DP_OK);
  /* A machine that stood still for 0.2 s right here shows nothing. */
  if (dp_mono_ns () - t0 < period)
    DP_CHECK (has (v, "\"a\":1}"));

  dp_live_make_due (v);
  DP_CHECK (dp__live_due (dp_live_item (v, "rx", 0)) == 1);
  DP_CHECK (dp_live_send (v) == DP_OK);
  DP_CHECK (has (v, "\"a\":2,"));
  const uint64_t t1 = dp_mono_ns ();
  const int      no = dp__live_due (v);
  if (dp_mono_ns () - t1 < period)
    {
      DP_CHECK (no == 0);
      while (dp_mono_ns () < t1 + period)
        ;
      dp_live_set (v, "a", 3);
      DP_CHECK (dp_live_send (v) == DP_OK);
      DP_CHECK_MSG (has (v, "\"a\":2,"), "it waits for the next call");
      DP_CHECK (dp__live_due (v) == 1);
      DP_CHECK (dp_live_send (v) == DP_OK);
      DP_CHECK (has (v, "\"a\":3,"));
    }
  dp_live_t *r = dp_live_open (path, NULL);
  DP_CHECK (r && dp__live_due (r) == 0);
  dp_live_destroy (r);
  dp_live_destroy (v);
  remove (path);
  return 0;
}

/* The values are found faster when they are set in the same order each time.
   In any other order they are found too, and none takes another's. */
static int
any_order (void)
{
  const char *path = path_of ("order");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  enum
  {
    N = 7
  };
  static const char *const NAME[N]
      = { "a", "ab", "g.a", "b", "a_b", "g.b", "z" };
  double   is[N] = { 0 };
  uint32_t st    = 3u;
  for (int k = 0; k < N; k++)
    dp_live_set (v, NAME[k], is[k] = k);
  /* An item's array stands between two values of the program. */
  dp_live_t *at = dp_live_item (v, "rx", 0);
  dp_live_set (v, "last", 1);
  for (int k = 0; k < 2000; k++)
    {
      const uint32_t r = dp_xs32 (&st);
      const int      j = (int)(r % N);
      dp_live_set (r & 0x10000u ? at : v, NAME[j], k);
      if (!(r & 0x10000u))
        is[j] = k;
      if (k % 5 == 0)
        {
          DP_CHECK (dp_live_set (v, "items", 1) == DP_ERR_INVALID);
          DP_CHECK (dp_live_set (v, "g", 1) == DP_ERR_INVALID);
          DP_CHECK (dp_live_set (v, "form", 1) == DP_ERR_INVALID);
          DP_CHECK (dp_live_set (at, "name", 1) == DP_ERR_INVALID);
        }
    }
  DP_CHECK (dp__live_send_now (v) == DP_OK);
  char want[200];
  snprintf (want, sizeof want,
            "\"a\":%g,\"ab\":%g,\"g\":{\"a\":%g,\"b\":%g},\"b\":%g,"
            "\"a_b\":%g,\"z\":%g,\"items\":[{\"name\":\"rx.0\",",
            is[0], is[1], is[2], is[5], is[3], is[4], is[6]);
  DP_CHECK_MSG (has (v, want), want);
  DP_CHECK (has (v, "}],\"last\":1}"));
  dp_live_destroy (v);
  remove (path);
  return 0;
}

/* What is in `path`: its size, and its first bytes in `head`. */
static long
file_of (const char *path, char *head, size_t n)
{
  FILE *f = fopen (path, "rb");
  if (!f)
    return -1;
  memset (head, 0, n);
  (void)!fread (head, 1, n, f);
  fseek (f, 0, SEEK_END);
  const long size = ftell (f);
  fclose (f);
  return size;
}

static int
one_place (void)
{
  const char *why = NULL;
  /* Names and addresses that are none. */
  static const char *const NO[] = { "a b", "a:b", "x\n", "nats://h:4222/a" };
  for (size_t k = 0; k < sizeof NO / sizeof *NO; k++)
    {
      why = NULL;
      DP_CHECK_MSG (!dp__live_create_why (NO[k], &why) && why, NO[k]);
      why = NULL;
      DP_CHECK_MSG (!dp_live_open (NO[k], &why) && why, NO[k]);
    }

  /* The viewer is first, and the program after it. */
  const char *path = path_of ("place");
  dp_live_t  *r    = dp_live_open (path, &why);
  DP_REQUIRE_MSG (r, why);
  char head[32];
  DP_CHECK (file_of (path, head, 32) == (long)DP_LIVE_BLOCK_BYTES);
  DP_CHECK (dp_live_read (r, text, sizeof text) == 0);
  dp_live_t *a = dp__live_create_why (path, &why);
  DP_REQUIRE (a && !dp_live_problem (a));
  dp_live_set (a, "who", 1);
  dp_live_send (a);
  DP_CHECK (has (r, "\"who\":1"));

  /* A second program runs on, in its own memory, and says so. */
  dp_live_t *b = dp__live_create_why (path, &why);
  DP_REQUIRE (b);
  DP_CHECK (dp_live_path (b) == NULL);
  DP_CHECK (dp_live_problem (b)
            && strstr (dp_live_problem (b), "another program writes to")
            && strstr (dp_live_problem (b), path));
  dp_live_set (b, "who", 2);
  DP_CHECK (dp_live_send (b) == DP_OK);
  DP_CHECK (has (b, "\"who\":2") && has (r, "\"who\":1"));
  dp_live_destroy (b);
  DP_CHECK (has (r, "\"who\":1"));
  /* The place is free when the first has ended, and not before. */
  dp_live_destroy (a);
  a = dp__live_create_why (path, &why);
  DP_REQUIRE (a && !dp_live_problem (a));
  dp_live_set (a, "who", 3);
  dp_live_send (a);
  DP_CHECK (has (r, "\"who\":3"));
  dp_live_destroy (a);
  dp_live_destroy (r);
  remove (path);

  /* A file that is something else is left as it is: a small one, and one of
     the very size. */
  for (int k = 0; k < 2; k++)
    {
      const char  *own  = path_of (k ? "own-large" : "own-small");
      const size_t size = k ? DP_LIVE_BLOCK_BYTES : 12u;
      FILE        *f    = fopen (own, "wb");
      DP_REQUIRE (f);
      for (size_t i = 0; i < size; i++)
        fputc ("dear diary, "[i % 12], f);
      fclose (f);
      why = NULL;
      DP_CHECK (!dp_live_open (own, &why) && why);
      a = dp__live_create_why (own, &why);
      DP_REQUIRE (a);
      DP_CHECK (dp_live_path (a) == NULL && dp_live_problem (a)
                && strstr (dp_live_problem (a), "is not a live view's file"));
      dp_live_set (a, "who", 4);
      dp_live_send (a);
      DP_CHECK (has (a, "\"who\":4"));
      dp_live_destroy (a);
      DP_CHECK (file_of (own, head, 12) == (long)size);
      DP_CHECK (!memcmp (head, "dear diary, ", 12));
      remove (own);
    }

  /* A file laid out by another release: a viewer can't read it. */
  path            = path_of ("layout");
  uint64_t *block = (uint64_t *)calloc (1, DP_LIVE_BLOCK_BYTES);
  DP_REQUIRE (block);
  for (int k = 0; k < 2; k++)
    {
      block[DP_LIVE_W_MARK]   = DP_LIVE_MARK;
      block[DP_LIVE_W_LAYOUT] = DP_LIVE_LAYOUT + (uint64_t)k;
      FILE *f                 = fopen (path, "wb");
      DP_REQUIRE (f
                  && fwrite (block, 1, DP_LIVE_BLOCK_BYTES, f)
                         == DP_LIVE_BLOCK_BYTES);
      fclose (f);
      r = dp_live_open (path, &why);
      DP_CHECK (k ? r == NULL : r != NULL);
      dp_live_destroy (r);
    }
  free (block);
  remove (path);

  /* A place that can't be written to. */
  a = dp__live_create_why ("/no/such/directory/a", &why);
  DP_REQUIRE (a);
  DP_CHECK (dp_live_problem (a) && !dp_live_path (a));
  dp_live_destroy (a);
  return 0;
}

/* A name's file is in a directory of this user's own. */
static int
named (void)
{
#ifndef _WIN32
#ifdef __APPLE__
  const char *var = "TMPDIR";
#else
  const char *var = "XDG_RUNTIME_DIR";
#endif
  const char *dir = path_of ("run");
  char        sub[600], file[640];
  struct stat st;
  DP_REQUIRE (mkdir (dir, 0700) == 0 && setenv (var, dir, 1) == 0);
  snprintf (sub, sizeof sub, "%s/doppler", dir);
  static const char *const WHERE[] = { NULL, "", "2.2GHz" };
  static const char *const IS[]    = { "default", "default", "2.2GHz" };
  for (int k = 0; k < 3; k++)
    {
      dp_live_t *v = dp__live_create_why (WHERE[k], NULL);
      DP_REQUIRE (v && dp_live_path (v));
      snprintf (file, sizeof file, "%s/%s.live", sub, IS[k]);
      DP_CHECK (!strcmp (dp_live_path (v), file));
      DP_CHECK (stat (file, &st) == 0 && (st.st_mode & 0777) == 0600);
      dp_live_destroy (v);
      remove (file);
    }
  DP_CHECK (stat (sub, &st) == 0 && (st.st_mode & 0777) == 0700);
  /* One that others can write to is not used. */
  DP_REQUIRE (chmod (sub, 0777) == 0);
  dp_live_t *v = dp__live_create_why (NULL, NULL);
  DP_REQUIRE (v);
  DP_CHECK (dp_live_path (v) == NULL && dp_live_problem (v));
  dp_live_destroy (v);
  rmdir (sub);
  rmdir (dir);
#else
  dp_live_t *v = dp__live_create_why ("dp-live-test", NULL);
  DP_REQUIRE (v && dp_live_path (v));
  DP_CHECK (strstr (dp_live_path (v), "\\doppler\\dp-live-test.live"));
  char path[600];
  snprintf (path, sizeof path, "%s", dp_live_path (v));
  dp_live_destroy (v);
  DP_CHECK (remove (path) == 0);
#endif
  return 0;
}

static int
too_large (void)
{
  const char *path = path_of ("large");
  dp_live_t  *v    = dp__live_create_why (path, NULL);
  DP_REQUIRE (v);
  dp_live_set (v, "a", 1);
  dp_live_send (v);
  const size_t at    = sizeof (dp_header_t) + strlen (now (v));
  const size_t extra = strlen (",\"b\":\"\"");
  const size_t room  = DP_LIVE_MAX_BYTES - at - extra;
  char        *b     = (char *)malloc (room + 2);
  DP_REQUIRE (b);
  memset (b, 'x', room + 1);
  b[room + 1] = '\0';
  dp_live_set_text (v, "b", b);
  wait_period ();
  DP_CHECK (dp_live_send (v) == DP_ERR_TOO_LARGE);
  DP_CHECK (dp_live_problem (v)
            && strstr (dp_live_problem (v), "over the limit"));
  DP_CHECK (!has (v, "xxx") && has (v, "\"a\":1")); /* the one before */
  b[room] = '\0';
  dp_live_set_text (v, "b", b);
  wait_period ();
  DP_CHECK (dp_live_send (v) == DP_OK);
  DP_CHECK (dp_live_problem (v) == NULL);
  DP_CHECK (dp_live_read (v, text, sizeof text) == DP_LIVE_MAX_BYTES);
  free (b);
  dp_live_destroy (v);
  remove (path);
  return 0;
}

/* ── a writer and a reader at full speed ──────────────────────────────── */

static int
no_half_message (void)
{
  const char     *path = path_of ("race");
  dp_live_place_t w, r;
  char            say[1280];
  int             bad;
  DP_REQUIRE (!dp__live_place_open (&w, path, 1, say, sizeof say, &bad));
  DP_REQUIRE (!dp__live_place_open (&r, path, 0, say, sizeof say, &bad));
  DP_CHECK (w.word != r.word);
  dp_live_race_t c = { .w = w.word, .r = r.word, .rounds = 200000 };
  dp_live_race (&c);
  DP_CHECK (c.got > 0 && c.last);
  DP_CHECK_MSG (c.torn == 0, "a message was read half written");
  DP_CHECK_MSG (c.back == 0, "an older message came after a newer one");

  /* The control: the check finds a half message when the counter hides it. */
  uint64_t m[4] = { 5, 4, 5, 5 };
  dp__live_block_write (w.word, m, sizeof m);
  w.word[DP_LIVE_W_DATA + 3] = 6;
  DP_CHECK (dp__live_block_read (r.word, 0, m, sizeof m) == sizeof m
            && m[3] != m[0]);

  /* A writer killed while it wrote: nothing to read, and the next writer's
     message is whole. */
  w.word[DP_LIVE_W_COUNT]++;
  DP_CHECK (dp__live_block_read (r.word, 0, m, sizeof m) == 0);
  dp__live_block_write (w.word, m, sizeof m);
  DP_CHECK (w.word[DP_LIVE_W_COUNT] % 2u == 0);
  DP_CHECK (dp__live_block_read (r.word, 0, m, sizeof m) == sizeof m);
  /* A length that can't be is not followed. */
  w.word[DP_LIVE_W_BYTES] = DP_LIVE_MAX_BYTES + 1u;
  DP_CHECK (dp__live_block_read (r.word, 0, text, (size_t)-1) == 0);
  dp__live_place_close (&r);
  dp__live_place_close (&w);
  remove (path);
  return 0;
}

int
main (void)
{
  if (values () || means () || items_and_input () || when_due ()
      || any_order () || fields () || one_place () || named () || too_large ()
      || no_half_message ())
    return 1;
  DP_TEST_END ("test_dp_live_core");
}
