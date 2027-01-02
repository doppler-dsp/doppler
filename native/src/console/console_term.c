/**
 * @file console_term.c
 * @brief The terminal: escape codes for a screen, its keys, its size, and
 *        everything given back at the end.
 *
 * On Linux and macOS it is opened anew, in a mode where a write never waits.
 * Windows has no such mode, so there a write can take as long as the console
 * does.
 */
#include "console_private.h"

#include "doppler/clib_common.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#endif

/* The second screen, cleared, with no cursor; and a character in the last
   column doesn't go on in the next row. */
#define TAKE "\x1b[?1049h\x1b[?25l\x1b[?7l"
#define GIVE "\x1b[0m\x1b[?7h\x1b[?25h\x1b[?1049l"

/* ── bytes ────────────────────────────────────────────────────────────── */

static void
put (dp_term_bytes_t *b, const char *s, size_t n)
{
  if (n > b->room - b->n)
    {
      b->room = 2u * b->room + n + 256u;
      b->text = (char *)dp_xrealloc (b->text, b->room);
    }
  memcpy (b->text + b->n, s, n);
  b->n += n;
}

static void
say_look (dp_term_bytes_t *b, const dp_view_cell_t *c)
{
  static const char *const COLOR[]
      = { [DP_VIEW_PLAIN] = "",     [DP_VIEW_GREEN] = ";32",
          [DP_VIEW_YELLOW] = ";33", [DP_VIEW_RED] = ";31",
          [DP_VIEW_BLUE] = ";34",   [DP_VIEW_CYAN] = ";36",
          [DP_VIEW_MAGENTA] = ";35" };
  char      s[40];
  const int n = snprintf (s, sizeof s, "\x1b[0%s%s%s%sm", COLOR[c->color],
                          c->look & DP_VIEW_BOLD ? ";1" : "",
                          c->look & DP_VIEW_DIM ? ";2" : "",
                          c->look & DP_VIEW_ALARM ? ";1;37;41" : "");
  put (b, s, (size_t)n);
}

void
dp__term_paint (const dp_view_grid_t *g, const dp_view_grid_t *before,
                dp_term_bytes_t *out)
{
  const size_t cols = g->cols;
  const int anew = !before || before->rows != g->rows || before->cols != cols;
  char      s[40];
  if (anew)
    put (out, "\x1b[0m\x1b[2J", 8);
  for (size_t y = 0; y < g->rows; y++)
    {
      const dp_view_cell_t *row = &g->cell[y * cols];
      if (!anew && !memcmp (row, &before->cell[y * cols], cols * sizeof *row))
        continue;
      put (out, s, (size_t)snprintf (s, sizeof s, "\x1b[%zu;1H", y + 1u));
      for (size_t x = 0; x < cols; x++)
        {
          const dp_view_cell_t *c = &row[x], *last = x ? c - 1 : NULL;
          if (!last || c->color != last->color || c->look != last->look)
            say_look (out, c);
          /* A run of one border character stays as it is: a terminal that
             draws it wide has no place for the screen anyway. */
          if (last && (last->c[0] & 0x80) && strcmp (c->c, last->c))
            put (out, s, (size_t)snprintf (s, sizeof s, "\x1b[%zuG", x + 1u));
          put (out, c->c, strlen (c->c));
        }
    }
}

/* ── what both systems have in common ─────────────────────────────────── */

struct dp_term
{
  dp_view_grid_t  shown;   /* what the terminal has, or is about to */
  dp_term_bytes_t waiting; /* and the bytes of it still to go */
  size_t          sent;    /* how many have gone */
#ifdef _WIN32
  HANDLE in, out;
  DWORD  in_was, out_was;
#else
  int            fd;
  struct termios was;
  int            escape; /* how much of an arrow key has come */
#endif
};

/* Send what is waiting. Returns 1 when nothing is any more. */
static int push (dp_term_t *t);

int
dp__term_show (dp_term_t *t, const dp_view_grid_t *g)
{
  const size_t n = g->rows * g->cols;
  if (!push (t))
    return 0;
  dp__term_paint (g, t->shown.cell ? &t->shown : NULL, &t->waiting);
  if (!t->shown.cell || t->shown.rows * t->shown.cols != n)
    t->shown.cell
        = (dp_view_cell_t *)dp_xreallocn (t->shown.cell, n, sizeof *g->cell);
  memcpy (t->shown.cell, g->cell, n * sizeof *g->cell);
  t->shown.rows = g->rows;
  t->shown.cols = g->cols;
  push (t);
  return 1;
}

static void
free_term (dp_term_t *t)
{
  free (t->shown.cell);
  free (t->waiting.text);
  free (t);
}

#ifdef _WIN32

/* ── Windows ──────────────────────────────────────────────────────────── */

static int
push (dp_term_t *t)
{
  if (!t->waiting.n)
    return 1;
  /* In UTF-16, so the program's own code page is left alone. */
  const int n = MultiByteToWideChar (CP_UTF8, 0, t->waiting.text,
                                     (int)t->waiting.n, NULL, 0);
  wchar_t  *w = (wchar_t *)dp_xmallocn ((size_t)(n > 0 ? n : 1), sizeof *w);
  MultiByteToWideChar (CP_UTF8, 0, t->waiting.text, (int)t->waiting.n, w, n);
  for (int at = 0; at < n;)
    {
      /* A console takes no more than about 30,000 at once; and a character
         of two halves goes in one piece. */
      DWORD some = (DWORD)(n - at < 8000 ? n - at : 8000), took = 0;
      if (some == 8000 && w[at + 7999] >= 0xd800 && w[at + 7999] < 0xdc00)
        some--;
      if (!WriteConsoleW (t->out, w + at, some, &took, NULL) || !took)
        break; /* the window is closed */
      at += (int)took;
    }
  free (w);
  t->waiting.n = 0;
  return 1;
}

dp_term_t *
dp__term_open (const char *at, char *say)
{
  static const DWORD STD[]
      = { STD_OUTPUT_HANDLE, STD_ERROR_HANDLE, STD_INPUT_HANDLE };
  DWORD mode;
  int   have = 0;
  (void)at;
  for (size_t k = 0; k < sizeof STD / sizeof *STD; k++)
    have |= GetConsoleMode (GetStdHandle (STD[k]), &mode) != 0;
  dp_term_t *t = (dp_term_t *)dp_xcalloc (1, sizeof *t);
  t->in = CreateFileA ("CONIN$", GENERIC_READ | GENERIC_WRITE,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                       0, NULL);
  t->out = CreateFileA ("CONOUT$", GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, 0, NULL);
  if (!have || !GetConsoleMode (t->in, &t->in_was)
      || !GetConsoleMode (t->out, &t->out_was))
    {
      snprintf (say, DP_VIEW_SAY,
                "this is not a terminal. Start the program in one, or "
                "without its console.");
      goto fail;
    }
  if (!SetConsoleMode (t->out, t->out_was | ENABLE_PROCESSED_OUTPUT
                                   | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
    {
      snprintf (say, DP_VIEW_SAY,
                "this console can't show a screen. Use Windows 10 or later.");
      goto fail;
    }
  /* Ctrl+C stays an event, and the keys come as keys. */
  SetConsoleMode (t->in, (t->in_was
                          & ~(DWORD)(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT
                                     | ENABLE_VIRTUAL_TERMINAL_INPUT))
                             | ENABLE_PROCESSED_INPUT);
  put (&t->waiting, TAKE, sizeof TAKE - 1u);
  push (t);
  return t;
fail:
  if (t->in != INVALID_HANDLE_VALUE)
    CloseHandle (t->in);
  if (t->out != INVALID_HANDLE_VALUE)
    CloseHandle (t->out);
  free_term (t);
  return NULL;
}

void
dp__term_size (const dp_term_t *t, size_t *rows, size_t *cols)
{
  CONSOLE_SCREEN_BUFFER_INFO i;
  *rows = 24;
  *cols = 80;
  if (!GetConsoleScreenBufferInfo (t->out, &i)
      || i.srWindow.Bottom < i.srWindow.Top
      || i.srWindow.Right < i.srWindow.Left)
    return;
  *rows = (size_t)(i.srWindow.Bottom - i.srWindow.Top) + 1u;
  *cols = (size_t)(i.srWindow.Right - i.srWindow.Left) + 1u;
}

int
dp__term_key (dp_term_t *t)
{
  DWORD        n = 0;
  INPUT_RECORD r;
  while (GetNumberOfConsoleInputEvents (t->in, &n) && n
         && ReadConsoleInputW (t->in, &r, 1, &n) && n)
    {
      if (r.EventType != KEY_EVENT || !r.Event.KeyEvent.bKeyDown)
        continue;
      const WORD    key = r.Event.KeyEvent.wVirtualKeyCode;
      const wchar_t c   = r.Event.KeyEvent.uChar.UnicodeChar;
      if (key == VK_UP || key == VK_DOWN)
        return key == VK_UP ? DP_TERM_UP : DP_TERM_DOWN;
      if (key == VK_LEFT || key == VK_RIGHT)
        return key == VK_LEFT ? DP_TERM_LEFT : DP_TERM_RIGHT;
      if (c == L'\r' || c == L'\n')
        return DP_TERM_ENTER;
      if (c > 0 && c < 0x80)
        return (int)c;
    }
  return 0;
}

int
dp__term_close (dp_term_t *t, double limit_s)
{
  (void)limit_s;
  put (&t->waiting, GIVE, sizeof GIVE - 1u);
  push (t);
  SetConsoleMode (t->in, t->in_was);
  SetConsoleMode (t->out, t->out_was);
  CloseHandle (t->in);
  CloseHandle (t->out);
  free_term (t);
  return 0;
}

#else

/* ── Linux and macOS ──────────────────────────────────────────────────── */

static int
push (dp_term_t *t)
{
  while (t->sent < t->waiting.n)
    {
      const ssize_t n
          = write (t->fd, t->waiting.text + t->sent, t->waiting.n - t->sent);
      if (n > 0)
        t->sent += (size_t)n;
      else if (n < 0 && errno == EINTR)
        continue;
      else if (n == 0 || errno == EAGAIN || errno == EWOULDBLOCK)
        return 0;
      else
        break; /* the terminal is gone, and so is everything for it */
    }
  t->sent      = 0;
  t->waiting.n = 0;
  return 1;
}

dp_term_t *
dp__term_open (const char *at, char *say)
{
  for (int fd = 1; !at && fd < 4; fd++)
    if (isatty (fd % 3))
      {
        /* A container can have a terminal without a name for it. */
        at = ttyname (fd % 3);
        at = at ? at : "/dev/tty";
      }
  if (!at)
    {
      snprintf (say, DP_VIEW_SAY,
                "this is not a terminal. Start the program in one, or "
                "without its console.");
      return NULL;
    }
  dp_term_t *t = (dp_term_t *)dp_xcalloc (1, sizeof *t);
  t->fd        = open (at, O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
  if (t->fd < 0 || tcgetattr (t->fd, &t->was))
    {
      snprintf (say, DP_VIEW_SAY, "the terminal %.200s can't be opened: %s.",
                at, strerror (errno));
      if (t->fd >= 0)
        close (t->fd);
      free_term (t);
      return NULL;
    }
  /* No Ctrl+Z: it would stop the receiver, with the screen left behind. */
  struct termios now = t->was;
  now.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
  now.c_cc[VMIN]  = 0;
  now.c_cc[VTIME] = 0;
  now.c_cc[VSUSP] = _POSIX_VDISABLE;
  tcsetattr (t->fd, TCSANOW, &now);
  put (&t->waiting, TAKE, sizeof TAKE - 1u);
  push (t);
  return t;
}

void
dp__term_size (const dp_term_t *t, size_t *rows, size_t *cols)
{
  struct winsize w  = { 0 };
  const int      ok = !ioctl (t->fd, TIOCGWINSZ, &w);
  *rows             = ok && w.ws_row ? w.ws_row : 24u;
  *cols             = ok && w.ws_col ? w.ws_col : 80u;
}

int
dp__term_key (dp_term_t *t)
{
  unsigned char c;
  while (read (t->fd, &c, 1) == 1)
    {
      /* An arrow comes as ESC [ A or ESC O A, and not always at once. */
      const int was = t->escape;
      t->escape     = 0;
      if (c == 0x1b)
        t->escape = 1;
      else if (was == 1 && (c == '[' || c == 'O'))
        t->escape = 2;
      else if (was == 2 && (c == 'A' || c == 'B'))
        return c == 'A' ? DP_TERM_UP : DP_TERM_DOWN;
      else if (was == 2 && (c == 'C' || c == 'D'))
        return c == 'D' ? DP_TERM_LEFT : DP_TERM_RIGHT;
      else if (was == 2 && c < 0x40)
        t->escape = 2; /* the number in some other key's code */
      else if (was == 2)
        continue;
      else if (c == '\r' || c == '\n')
        return DP_TERM_ENTER;
      else if (c && c < 0x80)
        return c;
    }
  return 0;
}

int
dp__term_close (dp_term_t *t, double limit_s)
{
  const uint64_t end = dp_mono_ns () + (uint64_t)(limit_s * 1e9);
  int            done;
  put (&t->waiting, GIVE, sizeof GIVE - 1u);
  while (!(done = push (t)) && dp_mono_ns () < end)
    dp_thread_sleep_us (5000);
  tcsetattr (t->fd, TCSANOW, &t->was);
  close (t->fd);
  free_term (t);
  return done ? 0 : -1;
}

#endif
