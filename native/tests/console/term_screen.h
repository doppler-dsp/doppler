/**
 * @file term_screen.h
 * @brief A terminal for the console's tests: it understands the codes that
 *        the console sends and no others, and keeps what they show.
 */
#ifndef TERM_SCREEN_H
#define TERM_SCREEN_H

#include "console_private.h"
#include "dp_test.h"
#include <string.h>

enum
{
  ROWS = 24,
  COLS = 80,
  TALL = 120 /* the most rows a test may use */
};

typedef struct
{
  dp_view_cell_t cell[TALL * COLS];
  size_t         y, x;
  unsigned char  color, look;
  int            second, cursor, wrap; /* as the last codes left them */
  int            wide;           /* whether it draws ● over two columns */
  size_t         drawn;          /* characters so far */
  char           plain[1 << 16]; /* what came outside the second screen */
  size_t         n_plain;
} screen_t;

static inline int
code (screen_t *s, const char *at, char end)
{
  int         n[8] = { 0 }, k = 0;
  const int   own = *at == '?';
  const char *p   = at + own;
  for (; *p != end; p++)
    if (*p == ';')
      k++;
    else
      n[k] = 10 * n[k] + *p - '0';
  if (own)
    {
      int *const what = n[0] == 1049 ? &s->second
                        : n[0] == 25 ? &s->cursor
                        : n[0] == 7  ? &s->wrap
                                     : NULL;
      DP_REQUIRE (what && (end == 'h' || end == 'l'));
      *what = end == 'h';
    }
  else if (end == 'H')
    {
      s->y = (size_t)n[0] - 1u;
      s->x = (size_t)n[1] - 1u;
    }
  else if (end == 'G')
    s->x = (size_t)n[0] - 1u;
  else if (end == 'J')
    for (size_t c = 0; c < TALL * COLS; c++)
      s->cell[c] = (dp_view_cell_t){ .c = " " };
  else
    {
      DP_REQUIRE (end == 'm');
      static const unsigned char COLOR[] = { 0,
                                             DP_VIEW_RED,
                                             DP_VIEW_GREEN,
                                             DP_VIEW_YELLOW,
                                             DP_VIEW_BLUE,
                                             DP_VIEW_MAGENTA,
                                             DP_VIEW_CYAN };
      for (int i = 0; i <= k; i++)
        if (n[i] == 0)
          s->color = s->look = 0;
        else if (n[i] < 3)
          s->look |= (unsigned char)n[i];
        else if (n[i] == 41)
          s->look = DP_VIEW_ALARM;
        else if (n[i] < 37)
          s->color = COLOR[n[i] - 30];
    }
  return 0;
}

static inline int
feed (screen_t *s, const char *text, size_t n)
{
  for (size_t k = 0; k < n;)
    {
      if (text[k] == 0x1b)
        {
          size_t e = k + 2;
          DP_REQUIRE (text[k + 1] == '[');
          while (e < n && !(text[e] >= '@' && text[e] <= '~'))
            e++;
          DP_REQUIRE (e < n);
          if (code (s, text + k + 2, text[e]))
            return 1;
          k = e + 1;
          continue;
        }
      size_t m = 1;
      while (k + m < n && ((unsigned char)text[k + m] & 0xc0) == 0x80)
        m++;
      if (!s->second && s->n_plain + m < sizeof s->plain)
        {
          memcpy (s->plain + s->n_plain, text + k, m);
          s->n_plain += m;
        }
      if (s->y < TALL && s->x < COLS)
        {
          dp_view_cell_t *c = &s->cell[s->y * COLS + s->x];
          *c = (dp_view_cell_t){ .color = s->color, .look = s->look };
          memcpy (c->c, text + k, m);
        }
      s->x += s->wide && m == 3 && !memcmp (text + k, "\xe2\x97\x8f", 3) ? 2u
                                                                         : 1u;
      s->drawn++;
      k += m;
    }
  return 0;
}

/* How much of it is whole: a piece can end inside a code or a character. */
static inline size_t
whole (const char *text, size_t n)
{
  for (size_t back = 1; back <= 16 && back <= n; back++)
    {
      const unsigned char c    = (unsigned char)text[n - back];
      const size_t        need = c >= 0xe0 ? 3u : c >= 0xc0 ? 2u : 1u;
      if (c >= 0x80 && c < 0xc0)
        continue;
      if (c >= 0xc0)
        return need > back ? n - back : n;
      if (c == 0x1b)
        return n - back;
      if (c >= '@' && c <= '~' && c != '[')
        return n;
    }
  return n;
}

/* Row `y` as text, without the spaces at its end. */
static inline const char *
row_of (const screen_t *s, size_t y)
{
  static char out[4 * COLS + 1];
  size_t      at = 0, end = 0;
  for (size_t x = 0; x < COLS; x++)
    {
      const char  *c = s->cell[y * COLS + x].c;
      const size_t n = strlen (c);
      memcpy (out + at, c, n);
      at += n;
      if (n > 1 || (n && *c != ' '))
        end = at;
    }
  out[end] = 0;
  return out;
}

#endif /* TERM_SCREEN_H */
