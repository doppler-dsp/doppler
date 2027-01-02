/**
 * @file test_console_draw.c
 * @brief The console's screen, drawn in memory: one receiver, a pool, one of
 *        it alone, and windows that are too small.
 */
#include "console_private.h"
#include "dp_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char           say[DP_VIEW_SAY];
static dp_view_grid_t grid;
static char           row[4 * 300 + 1];

/* What row `k` reads. */
static const char *
reads (size_t k)
{
  dp__view_row (&grid, k, row);
  return row;
}

/* Row `k` is exactly `want`. */
static void
is (size_t k, const char *want)
{
  const int ok = k < grid.rows && !strcmp (reads (k), want);
  if (!ok)
    printf ("got:  %s\nwant: %s\n", k < grid.rows ? row : "", want);
  DP_CHECK_MSG (ok, want);
}

/* Row `k` begins, or ends, with this. */
static void
starts (size_t k, const char *want)
{
  const int ok = k < grid.rows && !strncmp (reads (k), want, strlen (want));
  if (!ok)
    printf ("got:  %s\nwant: %s\n", k < grid.rows ? row : "", want);
  DP_CHECK_MSG (ok, want);
}

static void
ends (size_t k, const char *want)
{
  const size_t n = strlen (reads (k)), w = strlen (want);
  const int    ok = n >= w && !strcmp (row + n - w, want);
  if (!ok)
    printf ("got:  %s\nwant: %s\n", row, want);
  DP_CHECK_MSG (ok, want);
}

/* How the character looks where `text` begins in row `k`. */
static dp_view_cell_t
at (size_t k, const char *text)
{
  const char *in = strstr (reads (k), text);
  DP_CHECK_MSG (in, text);
  if (!in)
    return (dp_view_cell_t){ 0 };
  const char was = *in;
  *(char *)in    = 0;
  const size_t x = dp__view_columns (row);
  *(char *)in    = was;
  return grid.cell[k * grid.cols + x];
}

/* A receiver's values, as an item of a pool or as a whole message. */
static cJSON *
receiver (int k, cJSON *in)
{
  static const char *const LOCK[] = { "yes", "yes", "refining", "idle" };
  cJSON                   *o      = in ? in : cJSON_CreateObject ();
  const int                idle   = k % 4 == 3;
  char                     name[16];
  if (!in)
    {
      snprintf (name, sizeof name, "rx.%d", k);
      cJSON_AddStringToObject (o, "name", name);
    }
  cJSON_AddStringToObject (o, "lock", LOCK[k % 4]);
  if (idle)
    cJSON_AddNullToObject (o, "cn0");
  else
    cJSON_AddNumberToObject (o, "cn0", 44.9 - k);
  cJSON_AddNumberToObject (o, "esn0", 10.1);
  cJSON_AddNumberToObject (o, "doppler", 1234.5 - 500 * k);
  cJSON_AddNumberToObject (o, "code_phase", 412.7);
  cJSON_AddNumberToObject (o, "passed", 128 + 1000 * k);
  cJSON_AddNumberToObject (o, "failed", k);
  cJSON                   *f = cJSON_AddObjectToObject (o, "frame");
  static const char *const NAME[]
      = { "start", "version", "bypass", "ctrl_cmd", "spare",
          "scid",  "vcid",    "length", "seq",      "fecf" };
  static const double VALUE[] = { 60304, 0, 0, 0, 0, 42, 1, 261, 7, 41459 };
  for (int i = 0; i < 10; i++)
    cJSON_AddNumberToObject (f, NAME[i], VALUE[i]);
  char data[2 * 256 + 1];
  for (int i = 0; i < 256; i++)
    snprintf (data + 2 * i, 3, "%02x", (unsigned)(i & 0xff));
  cJSON_AddStringToObject (f, "data", data);
  cJSON_AddNumberToObject (f, "octets", 262);

  /* The newest 16 of 130 frames. Every fifth is bad, and they are of three
     lengths. */
  cJSON *l    = cJSON_AddObjectToObject (o, "frames");
  cJSON *rows = NULL;
  cJSON_AddNumberToObject (l, "total", 130);
  rows = cJSON_AddArrayToObject (l, "rows");
  for (int i = 0; i < 16; i++)
    {
      cJSON *one = cJSON_CreateObject ();
      cJSON_AddNumberToObject (one, "number", 130 - i);
      cJSON_AddStringToObject (one, "check", i % 5 == 1 ? "bad" : "ok");
      cJSON_AddNumberToObject (one, "seq", 130 - i);
      data[2 * (256 - 60 * (i % 3))] = 0;
      memcpy (data, "eb90", 4);
      memcpy (data + 2 * (256 - 60 * (i % 3)) - 4, "a1f3", 4);
      cJSON_AddStringToObject (one, "bits", data);
      for (int b = 0; b < 256; b++)
        snprintf (data + 2 * b, 3, "%02x", (unsigned)(b & 0xff));
      cJSON_AddItemToArray (rows, one);
    }
  return o;
}

static cJSON *
message (int n)
{
  cJSON *m = cJSON_CreateObject ();
  cJSON_AddNumberToObject (m, "form", 1);
  cJSON_AddNumberToObject (m, "carrier", 2.2);
  cJSON_AddNumberToObject (m, "elapsed", 12.3);
  cJSON_AddNumberToObject (m, "length", 20);
  cJSON_AddNumberToObject (m, "speed", 480.1);
  cJSON_AddNumberToObject (m, "sample_rate", 11);
  if (!n)
    return receiver (0, m);
  cJSON *all = cJSON_AddArrayToObject (m, "items");
  for (int k = 0; k < n; k++)
    cJSON_AddItemToArray (all, receiver (k, NULL));
  return m;
}

static dp_view_t *ccsds, *async, *nothing;

static int
one_receiver (void)
{
  cJSON           *m    = message (0);
  dp_view_hand_t   hand = { .keys = "q quit" };
  dp_view_source_t s    = { .view = ccsds, .message = m };
  dp__view_draw (ccsds, &s, 1, &hand, 24, 100, &grid);
  /* No wider than the screen as designed, in a window of any width. */
  is (0, " CCSDS 415 receiver · 2.2 GHz                                 "
         " Updated 0 s ago");
  is (1, "┌ Signal ─────────────────────────────┐┌ Last frame "
         "─────────────────────────┐");
  is (2, "│ Locked                        ● yes ││ Sync word             "
         "         eb90 │");
  is (5, "│ Doppler                  +1234.5 Hz ││ Spacecraft / channel  "
         "       42 / 1 │");
  is (9, "│ Frames failed CRC                 0 ││                       "
         "              │");
  /* The list of frames has the whole width, and the rows that are left. */
  starts (11, "┌ Frames · the newest 9 of 130 ─");
  DP_CHECK (dp__view_columns (reads (11)) == 100);
  starts (12, "│ Seq  CRC  Frame    ");
  starts (13, "│ 130  ok   eb900203040506");
  ends (13, "28292… │");
  starts (14, "│ 129  bad  eb900203");
  starts (21, "│ 122  ok   eb90");
  starts (22, "└──────");
  is (23, " ━━━━━━━━━━━━━━━───────── 12.3 / 20.0 s                        "
          "←→ move  q quit");
  DP_CHECK (at (13, "ok").color == DP_VIEW_GREEN
            && at (14, "bad").color == DP_VIEW_RED
            && at (13, "eb90").color == DP_VIEW_PLAIN);
  DP_CHECK (at (2, "● yes").color == DP_VIEW_GREEN);
  DP_CHECK (at (0, "CCSDS").look == DP_VIEW_BOLD);
  DP_CHECK (at (1, "┌").look == DP_VIEW_DIM
            && at (1, "Signal").look == DP_VIEW_BOLD);

  /* How long ago, and an end. */
  static const struct
  {
    double      age;
    const char *text;
  } AGE[] = { { 119.9, "Updated 119 s ago" },   { 120, "Updated 2 min ago" },
              { 7199, "Updated 119 min ago" },  { 10800, "Updated 3 h ago" },
              { 172800, "Updated 2 days ago" }, { -1, "Updated 0 s ago" } };
  for (size_t k = 0; k < sizeof AGE / sizeof *AGE; k++)
    {
      s.age_s = AGE[k].age;
      dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
      DP_CHECK_MSG (strstr (reads (0), AGE[k].text), AGE[k].text);
    }
  cJSON_AddBoolToObject (m, "ended", 1);
  s.age_s = 12;
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  DP_CHECK (strstr (reads (0), "Ended 12 s ago"));

  /* A live input has no length. How far behind stands in its place. */
  cJSON_DeleteItemFromObject (m, "length");
  cJSON_AddNumberToObject (cJSON_AddObjectToObject (m, "input"), "behind",
                           0.25);
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  is (23, " 0.2 s behind                                                  "
          "←→ move  q quit");

  /* A name that nobody sends: the last line says it. */
  cJSON_DeleteItemFromObject (m, "cn0");
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  DP_CHECK (!strncmp (reads (23), " preset:ccsds415, line ", 23)
            && strstr (row, "there is no value \"cn0\""));
  cJSON_Delete (m);

  /* Before the first message nothing is a mistake, and the place is known. */
  s.message = NULL;
  s.place   = "/run/a.live";
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  is (0, " CCSDS 415 receiver · – GHz                  Waiting for "
         "values at /run/a.live");
  is (3, "│ C/N0                              – ││ Version / spare       "
         "            – │");
  is (23, "                                                               "
          "         q quit");
  /* The list has its place already. */
  starts (10, "┌ Frames ────");
  starts (11, "│ Seq  CRC  Frame   ");
  starts (12, "│   –  –    –   ");
  starts (13, "└───");
  return 0;
}

static int
a_pool (void)
{
  cJSON           *m    = message (10);
  cJSON           *in   = cJSON_AddObjectToObject (m, "input");
  dp_view_hand_t   hand = { .keys = "q quit", .chosen = 2 };
  dp_view_source_t s    = { .view = ccsds, .message = m };
  cJSON_AddNumberToObject (in, "lost", 1284);
  cJSON_AddNumberToObject (in, "lost_ago", 3);
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  is (0, " CCSDS 415 receiver · 2.2 GHz     1,284 samples lost, 3 s ago  "
         "Updated 0 s ago");
  is (1, "   Receiver  Locked      C/N0 dB-Hz  Doppler Hz  Code phase  "
         "Passed  Failed");
  is (2, "   rx.0      ● yes             44.9     +1234.5       412.7     "
         "128       0");
  is (4, " > rx.2      ● refining        42.9      +234.5       412.7   "
         "2,128       2");
  is (5, "   rx.3      ● idle               –      -265.5       412.7   "
         "3,128       3");
  is (13, "│ Locked                   ● refining ││ Sync word            "
          "          eb90 │");
  const dp_view_cell_t lost = at (0, "1,284");
  DP_CHECK (lost.look == DP_VIEW_ALARM);
  DP_CHECK (at (4, "●").color == DP_VIEW_YELLOW
            && at (5, "●").color == DP_VIEW_PLAIN
            && at (2, "●").color == DP_VIEW_GREEN);
  /* The frames had no room, and the last line says so. */
  is (23, " ━━━━━━━───── 12.3 / 20.0 s  more in a larger window          "
          "          q quit");
  hand.keys = "\xe2\x86\x91\xe2\x86\x93 select  \xe2\x8f\x8e alone  "
              "s stop  q quit";
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  DP_CHECK (strstr (reads (23), " s  more "));

  /* Alone: its name in the title, and its frames. */
  hand.alone = 1;
  dp__view_draw (ccsds, &s, 1, &hand, 24, 80, &grid);
  DP_CHECK (!strncmp (reads (0), " rx.2 · CCSDS 415", 17));
  starts (11, "┌ Frames · the newest 9 of 130 ─");
  starts (13, "│ 130  ok   eb90");
  DP_CHECK (!strstr (reads (23), "more"));
  hand.alone = 0;

  /* The list scrolls no further than it has to, and not past its end. */
  static const struct
  {
    size_t chosen, first;
  } STEP[]   = { { 0, 0 },  { 4, 0 }, { 5, 1 }, { 9, 5 },
                 { 99, 5 }, { 5, 5 }, { 3, 3 } };
  hand.first = 0;
  for (size_t k = 0; k < sizeof STEP / sizeof *STEP; k++)
    {
      hand.chosen = STEP[k].chosen;
      dp__view_draw (ccsds, &s, 1, &hand, 8, 50, &grid);
      DP_CHECK (hand.first == STEP[k].first && hand.chosen <= 9);
      char want[16];
      snprintf (want, sizeof want, " > rx.%zu", hand.chosen);
      DP_CHECK (!strncmp (reads (2 + hand.chosen - hand.first), want, 7));
    }
  is (1, "   Receiver  Locked      C/N0 dB-Hz  Doppler Hz");

  /* Two programs: each has its name, and the one that lost input a mark. */
  cJSON           *other = message (0);
  dp_view_source_t two[2]
      = { { .name = "a", .view = ccsds, .message = m },
          { .name = "b", .view = async, .message = other } };
  hand.chosen = 10;
  dp__view_draw (ccsds, two, 2, &hand, 30, 80, &grid);
  DP_CHECK (!strncmp (reads (2), "  !a rx.0    ● yes", 18));
  DP_CHECK (!strncmp (reads (12), " > b         ● yes", 18));
  DP_CHECK (!strncmp (reads (0), " Async DSSS", 11));
  DP_CHECK (!strstr (reads (0), "lost"));
  cJSON_Delete (other);
  cJSON_Delete (m);
  return 0;
}

/* A frame by its fields, one that isn't there, and no screen file. */
static int
other_screens (void)
{
  cJSON           *m    = message (0);
  dp_view_hand_t   hand = { 0 };
  dp_view_source_t s    = { .view = async, .message = m };
  dp__view_draw (async, &s, 1, &hand, 24, 80, &grid);
  is (2, "│ Locked                        ● yes ││ start                 "
         "        60304 │");
  is (12, "│                                     ││ data "
          "000102030405060708090a0b0c0d0… │");
  /* A receiver without a frame says so, and has no panel for it. */
  static const char *const NONE[] = { "null", "{}" };
  for (int k = 0; k < 2; k++)
    {
      DP_REQUIRE (
          cJSON_ReplaceItemInObject (m, "frame", cJSON_Parse (NONE[k])));
      dp__view_draw (async, &s, 1, &hand, 24, 80, &grid);
      is (1, "┌ Signal ─────────────────────────────┐");
      DP_CHECK_MSG (!strstr (reads (23), "there is no"), row);
    }
  /* A group that nobody sends, or that is a value, is a mistake. */
  static const char *const WRONG[] = { NULL, "7" };
  for (int k = 0; k < 2; k++)
    {
      cJSON_DeleteItemFromObject (m, "frame");
      if (WRONG[k])
        cJSON_AddItemToObject (m, "frame", cJSON_Parse (WRONG[k]));
      dp__view_draw (async, &s, 1, &hand, 24, 80, &grid);
      is (1, "┌ Signal ─────────────────────────────┐");
      DP_CHECK_MSG (strstr (reads (23), "there is no group \"frame\". The"),
                    row);
    }
  cJSON_DeleteItemFromObject (m, "frame");

  s.view = nothing;
  cJSON_AddNumberToObject (cJSON_AddObjectToObject (m, "mine"), "odd", 1.5);
  dp__view_draw (nothing, &s, 1, &hand, 24, 80, &grid);
  DP_CHECK (!strncmp (reads (1), "┌ Values ─", 14));
  is (2, "│ carrier                                                       "
         "         2.2 │");
  is (14, "│ frames.total                                                  "
          "         130 │");
  is (15, "│ mine.odd                                                     "
          "          1.5 │");
  for (size_t k = 0; k < grid.rows; k++)
    DP_CHECK (!strstr (reads (k), " form "));
  cJSON_Delete (m);

  /* A panel with nothing in it is not there, the first one too. */
  dp_view_t *v = dp__view_parse ("[A; full width]\n{frame.*}\n"
                                 "[B; full width]\nx = {d}\n",
                                 "my.view", say);
  DP_REQUIRE_MSG (v, say);
  m = cJSON_Parse ("{\"d\":1}");
  DP_REQUIRE (m);
  s.view    = v;
  s.message = m;
  dp__view_draw (v, &s, 1, &hand, 10, 20, &grid);
  is (1, "┌ B ───────────────┐");
  cJSON_Delete (m);
  dp__view_free (v);

  /* A text longer than it may be ends in a sign of it. */
  v = dp__view_parse ("[D; full width, 20 characters]\n{d}\n", "my.view", say);
  DP_REQUIRE_MSG (v, say);
  m = cJSON_Parse ("{\"d\":\"abcdefghijklmnopqrstuvwxyz\"}");
  DP_REQUIRE (m);
  s.view    = v;
  s.message = m;
  dp__view_draw (v, &s, 1, &hand, 10, 20, &grid);
  is (2, "│ abcdefghijklmnop │");
  is (3, "│ qrs…             │");
  is (4, "└──────────────────┘");
  cJSON_Delete (m);
  dp__view_free (v);
  return 0;
}

/* The list of frames: moved from a frame's first octet to its last, in windows
   of several sizes, and with nothing to list. */
static int
list_of_frames (void)
{
  cJSON           *m    = message (0);
  dp_view_hand_t   hand = { .keys = "q quit" };
  dp_view_source_t s    = { .view = ccsds, .message = m };
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  starts (10, "└───");
  starts (11, "┌ Frames · the newest 15 of 130 ─");
  starts (13, "│ 130  ok   eb90020304");
  ends (13, "1f2… │");

  /* Half a width at a time, every line alike, with a mark at either end. */
  DP_CHECK (dp__view_key (&hand, DP_TERM_RIGHT));
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  starts (12, "│ Seq  CRC  Frame  ");
  starts (13, "│ 130  ok   …");
  ends (13, "… │");
  starts (14, "│ 129  bad  …");
  /* To the end of the longest, and no further however often it is pressed. */
  for (int k = 0; k < 40; k++)
    (void)dp__view_key (&hand, DP_TERM_RIGHT);
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  const size_t end = hand.right;
  DP_CHECK (end > 2 && end < 40);
  starts (13, "│ 130  ok   …");
  ends (13, "fcfda1f3 │");
  starts (14, "│ 129  bad  …      ");
  DP_CHECK (dp__view_key (&hand, DP_TERM_LEFT));
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  DP_CHECK (hand.right == end - 1);
  ends (13, "… │");
  for (int k = 0; k < 40; k++)
    (void)dp__view_key (&hand, DP_TERM_LEFT);
  DP_CHECK (hand.right == 0);

  /* A wider window shows more of each, and needs fewer steps. */
  dp__view_draw (ccsds, &s, 1, &hand, 30, 160, &grid);
  DP_CHECK (dp__view_columns (reads (13)) == 160);
  ends (13, "… │");
  hand.right = 99;
  dp__view_draw (ccsds, &s, 1, &hand, 30, 160, &grid);
  ends (13, "fcfda1f3 │");
  DP_CHECK (hand.right < end);

  /* One line has room, and then none. */
  hand.right = 0;
  dp__view_draw (ccsds, &s, 1, &hand, 16, 80, &grid);
  starts (11, "┌ Frames · the newest 1 of 130 ─");
  starts (13, "│ 130  ok   eb90");
  starts (14, "└───");
  dp__view_draw (ccsds, &s, 1, &hand, 15, 80, &grid);
  for (size_t k = 0; k < 15; k++)
    DP_CHECK (!strstr (reads (k), "Frames ·"));
  DP_CHECK (strstr (reads (14), "more in a larger window")
            && !strstr (row, "move"));
  /* High enough for all that were sent: the rest was never in the message. */
  dp__view_draw (ccsds, &s, 1, &hand, 60, 80, &grid);
  starts (11, "┌ Frames · the newest 16 of 130 ─");
  starts (28, "│ 115  ok   eb90");
  starts (29, "└───");
  DP_CHECK (!grid.more);

  /* A damaged message: a row that is an array has no names. */
  cJSON *odd  = message (0);
  cJSON *told = cJSON_GetObjectItemCaseSensitive (odd, "frames");
  cJSON *rows = cJSON_Parse ("[[1,[2],{\"a\":3}]]");
  DP_REQUIRE (told && rows
              && cJSON_ReplaceItemInObjectCaseSensitive (told, "rows", rows));
  s.message = odd;
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  DP_CHECK_MSG (strstr (reads (29), "there is no value \"seq\". The"), row);
  starts (13, "│   –  –    –  ");
  cJSON_Delete (odd);
  s.message = m;

  /* A frame longer than a line of any other value is whole. */
  enum
  {
    LONG = 10000
  };
  char *bits = (char *)malloc (LONG + 1u);
  DP_REQUIRE (bits);
  for (size_t k = 0; k < LONG; k++)
    bits[k] = "0123456789abcdef"[k * 7u % 16u];
  strcpy (bits + LONG - 4, "beef");
  cJSON *list = cJSON_Parse ("{\"total\":1,\"rows\":[{\"seq\":1,"
                             "\"check\":\"ok\",\"bits\":\"\"}]}");
  DP_REQUIRE (list);
  cJSON *only = cJSON_GetArrayItem (cJSON_GetObjectItem (list, "rows"), 0);
  DP_REQUIRE (cJSON_ReplaceItemInObject (m, "frames", list));
  DP_REQUIRE (
      cJSON_ReplaceItemInObject (only, "bits", cJSON_CreateString (bits)));
  free (bits);
  hand.right = 9999;
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  ends (13, "beef │");

  /* A short one has nothing to move to, and the keys aren't offered. */
  DP_REQUIRE (cJSON_ReplaceItemInObject (only, "bits",
                                         cJSON_CreateString ("eb90a1f3")));
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  starts (11, "┌ Frames ─");
  starts (13, "│   1  ok   eb90a1f3   ");
  DP_CHECK (hand.right == 0 && !strstr (reads (29), "move"));

  /* No frame yet, and a receiver that has none. */
  DP_REQUIRE (cJSON_ReplaceItemInObject (
      m, "frames", cJSON_Parse ("{\"total\":0,\"rows\":[]}")));
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  starts (11, "┌ Frames ─");
  starts (13, "│   –  –    –  ");
  starts (14, "└───");
  DP_REQUIRE (cJSON_ReplaceItemInObject (m, "frames", cJSON_CreateNull ()));
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  DP_CHECK (!strncmp (reads (11), "", 1)
            && !strstr (reads (29), "there is no"));

  /* A list that nobody sends is a mistake, and the last line says it. */
  cJSON_DeleteItemFromObject (m, "frames");
  dp__view_draw (ccsds, &s, 1, &hand, 30, 80, &grid);
  DP_CHECK_MSG (strstr (reads (29), "there is no list \"frames\". The"), row);
  cJSON_Delete (m);
  return 0;
}

/* Every window has a screen, and nothing is written outside it. */
static int
any_size (void)
{
  cJSON *m[3] = { message (0), message (10), NULL };
  for (size_t rows = 1; rows < 40; rows++)
    for (size_t cols = 1; cols < 100; cols++)
      for (int k = 0; k < 6; k++)
        {
          const dp_view_t *v = k < 3 ? ccsds : nothing;
          dp_view_hand_t   hand
              = { .keys = "q quit", .chosen = 9, .right = cols % 7 };
          dp_view_source_t s = { .view = v, .message = m[k % 3] };
          dp__view_draw (v, &s, 1, &hand, rows, cols, &grid);
          DP_REQUIRE (grid.rows == rows && grid.cols == cols);
          for (size_t c = 0; c < rows * cols; c++)
            DP_REQUIRE (dp__view_columns (grid.cell[c].c) == 1);
        }
  cJSON_Delete (m[0]);
  cJSON_Delete (m[1]);
  return 0;
}

int
main (void)
{
  ccsds   = dp__view_load ("preset:ccsds415", say);
  async   = dp__view_load ("preset:async", say);
  nothing = dp__view_load (NULL, say);
  DP_REQUIRE_MSG (ccsds && async && nothing, say);
  if (one_receiver () || a_pool () || other_screens () || list_of_frames ()
      || any_size ())
    return 1;
  dp__view_free (ccsds);
  dp__view_free (async);
  dp__view_free (nothing);
  free (grid.cell);
  DP_TEST_END ("test_console_draw");
}
