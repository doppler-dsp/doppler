/**
 * @file test_console_term.c
 * @brief The console's terminal: what is sent shows the screen it was made
 *        from, and a real terminal is given back as it was.
 */
#include "console_private.h"
#include "doppler/clib_common.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "dp_test.h"
#include "term_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char say[DP_VIEW_SAY];

/* Whether the terminal shows that screen, in each place and color. */
static int
shows (const screen_t *s, const dp_view_grid_t *g)
{
  for (size_t c = 0; c < ROWS * COLS; c++)
    if (strcmp (s->cell[c].c, g->cell[c].c)
        || s->cell[c].color != g->cell[c].color
        || s->cell[c].look != g->cell[c].look)
      return 0;
  return 1;
}

/* A receiver's screen, with one value of ours in it. */
static int
draw (double cn0, dp_view_grid_t *g)
{
  static dp_view_t *v;
  char              text[256];
  v = v ? v : dp__view_load ("preset:ccsds415", say);
  DP_REQUIRE_MSG (v, say);
  snprintf (text, sizeof text,
            "{\"carrier\":2.2,\"lock\":\"yes\",\"cn0\":%.1f,"
            "\"input\":{\"lost\":12,\"lost_ago\":3}}",
            cn0);
  cJSON *m = cJSON_Parse (text);
  DP_REQUIRE (m);
  dp_view_source_t s    = { .view = v, .message = m };
  dp_view_hand_t   hand = { .keys = "q quit" };
  dp__view_draw (v, &s, 1, &hand, ROWS, COLS, g);
  cJSON_Delete (m);
  return 0;
}

static int
paint (void)
{
  static screen_t s;
  dp_view_grid_t  a = { 0 }, b = { 0 }, tiny = { .rows = 1, .cols = 1 };
  dp_term_bytes_t out = { 0 };
  if (draw (44.9, &a) || draw (51.0, &b))
    return 1;
  for (int wide = 0; wide < 2; wide++)
    {
      s     = (screen_t){ .wide = wide };
      out.n = 0;
      dp__term_paint (&a, NULL, &out);
      if (feed (&s, out.text, out.n))
        return 1;
      DP_CHECK (shows (&s, &a) && !shows (&s, &b));
      DP_CHECK (s.drawn == ROWS * COLS);
      /* One value is another: its row is sent, and nothing else. */
      out.n = 0;
      dp__term_paint (&b, &a, &out);
      s.drawn = 0;
      if (feed (&s, out.text, out.n))
        return 1;
      DP_CHECK (shows (&s, &b) && s.drawn == COLS);
      out.n = 0;
      dp__term_paint (&b, &b, &out);
      DP_CHECK (out.n == 0);
    }
  /* After a change of the window's size nothing is taken to be there. */
  out.n   = 0;
  s.drawn = 0;
  dp__term_paint (&b, &tiny, &out);
  if (feed (&s, out.text, out.n))
    return 1;
  DP_CHECK (s.drawn == ROWS * COLS && shows (&s, &b));
  free (out.text);
  free (a.cell);
  free (b.cell);
  return 0;
}

#ifndef _WIN32

/* ── a real one, and we are its other end ─────────────────────────────── */

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

static double
now_s (void)
{
  return 1e-9 * (double)dp_mono_ns ();
}

/* Read all that comes until nothing has for 50 ms. A system that takes a
   screen in pieces is asked again with `t` and that screen. */
static int
take (int fd, screen_t *s, dp_term_t *t, const dp_view_grid_t *g)
{
  static char   text[1 << 20];
  static size_t n; /* with what the last call left over */
  double        last = now_s ();
  while (now_s () - last < 0.05)
    {
      const ssize_t k = read (fd, text + n, sizeof text - n);
      if (k > 0)
        {
          n += (size_t)k;
          last = now_s ();
        }
      else
        {
          if (t)
            dp__term_show (t, g);
          dp_thread_sleep_us (1000);
        }
    }
  const size_t all = whole (text, n);
  if (feed (s, text, all))
    return 1;
  memmove (text, text + all, n - all);
  n -= all;
  return 0;
}

/* The next key, which may take the system a moment. */
static int
key (dp_term_t *t)
{
  const double end = now_s () + 2.0;
  int          k   = 0;
  while (!k && now_s () < end)
    k = dp__term_key (t);
  return k;
}

#ifndef PENDIN
#define PENDIN 0
#endif

/* All but PENDIN, which macOS sets by itself until the next read. */
static int
same_modes (const struct termios *a, const struct termios *b)
{
  return a->c_iflag == b->c_iflag && a->c_oflag == b->c_oflag
         && a->c_cflag == b->c_cflag
         && !((a->c_lflag ^ b->c_lflag) & ~(tcflag_t)PENDIN)
         && !memcmp (a->c_cc, b->c_cc, sizeof a->c_cc);
}

/* Fill a terminal that nobody reads. The system can refuse a write and take
   more a moment later, so it is full when it has refused for 100 ms. */
static int
fill (dp_term_t *t, const dp_view_grid_t *a, const dp_view_grid_t *b)
{
  const double end  = now_s () + 5.0;
  double       took = now_s ();
  while (now_s () < end && now_s () - took < 0.1)
    {
      if (dp__term_show (t, a) && dp__term_show (t, b))
        took = now_s ();
      else
        dp_thread_sleep_us (1000);
    }
  return now_s () < end;
}

static int
a_real_one (void)
{
  static screen_t s;
  dp_view_grid_t  g = { 0 }, h = { 0 };
  struct termios  was, now;
  size_t          rows, cols;
  const int       end = posix_openpt (O_RDWR | O_NOCTTY);
  DP_REQUIRE (end >= 0 && !grantpt (end) && !unlockpt (end));
  const char *name = ptsname (end);
  DP_REQUIRE (name);
  /* Held open, or the system forgets its modes in between. */
  const int keep = open (name, O_RDWR | O_NOCTTY);
  DP_REQUIRE (keep >= 0 && !tcgetattr (keep, &was));
  DP_REQUIRE (!fcntl (end, F_SETFL, O_NONBLOCK));
  const struct winsize size = { .ws_row = ROWS, .ws_col = COLS };
  DP_REQUIRE (!ioctl (end, TIOCSWINSZ, &size));
  s = (screen_t){ .cursor = 1, .wrap = 1 };

  DP_CHECK (!dp__term_open ("/no/such/terminal", say)
            && strstr (say, "/no/such/terminal can't be opened"));
  dp_term_t *t = dp__term_open (name, say);
  DP_REQUIRE_MSG (t, say);
  dp__term_size (t, &rows, &cols);
  DP_CHECK (rows == ROWS && cols == COLS);
  if (draw (44.9, &g) || draw (51.0, &h))
    return 1;
  DP_CHECK (dp__term_show (t, &g) == 1);
  if (take (end, &s, t, &g))
    return 1;
  DP_CHECK (s.second && !s.cursor && !s.wrap && shows (&s, &g));
  DP_REQUIRE (!tcgetattr (keep, &now));
  DP_CHECK (!(now.c_lflag & (ICANON | ECHO)) && (now.c_lflag & ISIG));
  DP_CHECK (now.c_cc[VINTR] == was.c_cc[VINTR]);

  /* Keys: none, a letter, arrows of both kinds, one that comes in halves,
     and another key, of which nothing is left over. */
  DP_CHECK (dp__term_key (t) == 0);
  DP_REQUIRE (write (end, "q\x1b[A\x1bOB\r\x1b[15~s\x1b[D\x1bOC\x1b[", 22)
              == 22);
  static const int WANT[] = { 'q', DP_TERM_UP,   DP_TERM_DOWN, DP_TERM_ENTER,
                              's', DP_TERM_LEFT, DP_TERM_RIGHT };
  for (size_t k = 0; k < sizeof WANT / sizeof *WANT; k++)
    DP_CHECK (key (t) == WANT[k]);
  DP_CHECK (dp__term_key (t) == 0);
  DP_REQUIRE (write (end, "B", 1) == 1);
  DP_CHECK (key (t) == DP_TERM_DOWN);

  /* The program's own writes still wait, as they did. */
  DP_CHECK (!(fcntl (keep, F_GETFL) & O_NONBLOCK));

  /* A terminal that takes nothing: no call waits, and the screen that shows
     in the end is the last one. */
  const double limit = 5.0;
  DP_REQUIRE_MSG (fill (t, &g, &h), "the terminal is full at some time");
  double start = now_s ();
  DP_CHECK (dp__term_show (t, &g) == 0 && now_s () - start < 0.5);
  start = now_s ();
  while (!dp__term_show (t, &h) && now_s () - start < limit)
    if (take (end, &s, NULL, NULL))
      return 1;
  if (take (end, &s, t, &h))
    return 1;
  DP_CHECK (shows (&s, &h));

  DP_CHECK (dp__term_close (t, 1.0) == 0);
  if (take (end, &s, NULL, NULL))
    return 1;
  DP_CHECK (!s.second && s.cursor && s.wrap && !s.color && !s.look);
  DP_REQUIRE (!tcgetattr (keep, &now));
  DP_CHECK_MSG (same_modes (&was, &now), "the modes are as they were");

  /* Once more, and it is stuck at the end: the limit holds, and the keys
     are back. */
  t = dp__term_open (name, say);
  DP_REQUIRE_MSG (t, say);
  DP_REQUIRE (fill (t, &g, &h));
  start = now_s ();
  DP_CHECK (dp__term_close (t, 0.3) == -1);
  const double took = now_s () - start;
  DP_CHECK_MSG (took > 0.25 && took < 1.0, "within its limit");
  DP_REQUIRE (!tcgetattr (keep, &now));
  DP_CHECK (same_modes (&was, &now));

  /* One that is gone is no reason to wait. */
  take (end, &s, NULL, NULL);
  t = dp__term_open (name, say);
  DP_REQUIRE_MSG (t, say);
  close (end);
  start = now_s ();
  DP_CHECK (dp__term_show (t, &g) == 1 && dp__term_key (t) == 0);
  DP_CHECK (dp__term_close (t, 5.0) == 0 && now_s () - start < 1.0);
  close (keep);
  free (g.cell);
  free (h.cell);
  return 0;
}

#endif

int
main (void)
{
  if (paint ())
    return 1;
#ifndef _WIN32
  if (a_real_one ())
    return 1;
#endif
  DP_TEST_END ("test_console_term");
}
