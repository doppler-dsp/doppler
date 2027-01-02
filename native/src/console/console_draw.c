/**
 * @file console_draw.c
 * @brief The screen, put together in memory: a grid of characters, which a
 *        terminal or a test then reads.
 */
#include "console_private.h"

#include "doppler/clib_common.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** The screen is no wider than this, however wide the window is. */
#define WIDE 78u
/** Under this two panels have no room beside each other. */
#define TWO 60u
/** And under this not even one. */
#define NARROW 16u

/* ── characters in the grid ───────────────────────────────────────────── */

static size_t
bytes_of (const char *s)
{
  size_t n = 1;
  while (((unsigned char)s[n] & 0xc0) == 0x80)
    n++;
  return n;
}

/* `text` at a place, at most `room` columns, the last a … when it is cut.
   Returns the columns it took. */
static size_t
put (dp_view_grid_t *g, size_t row, size_t col, size_t room, const char *text,
     dp_view_color_t color, int look)
{
  if (row >= g->rows || col >= g->cols)
    return 0;
  if (room > g->cols - col)
    room = g->cols - col;
  const size_t n   = dp__view_columns (text);
  const size_t all = n < room ? n : room;
  for (size_t k = 0; k < all; k++)
    {
      dp_view_cell_t *c    = &g->cell[row * g->cols + col + k];
      const size_t    size = bytes_of (text);
      const char     *from = k + 1 == room && n > room ? "\xe2\x80\xa6" : text;
      const size_t    take = from == text ? size : 3u;
      memcpy (c->c, from, take);
      c->c[take] = 0;
      c->color   = (unsigned char)color;
      c->look    = (unsigned char)look;
      text += size;
    }
  return all;
}

/* The same with its end at column `end`, not before `from`. */
static size_t
put_right (dp_view_grid_t *g, size_t row, size_t from, size_t end,
           const char *text, dp_view_color_t color, int look)
{
  const size_t n    = dp__view_columns (text);
  const size_t room = end > from ? end - from : 0;
  return put (g, row, n < room ? end - n : from, room, text, color, look);
}

void
dp__view_row (const dp_view_grid_t *g, size_t row, char *out)
{
  size_t at = 0, end = 0;
  for (size_t k = 0; k < g->cols; k++)
    {
      const char  *c = g->cell[row * g->cols + k].c;
      const size_t n = strlen (c);
      memcpy (out + at, c, n);
      at += n;
      if (n != 1 || *c != ' ')
        end = at;
    }
  out[end] = 0;
}

/* ── what there is to show ────────────────────────────────────────────── */

/** A row of the list: an item of a source, or the source itself. */
typedef struct
{
  const dp_view_source_t *from;
  const cJSON            *item; /* or NULL */
} row_t;

static const cJSON *
items_of (const dp_view_source_t *s)
{
  const cJSON *all = cJSON_GetObjectItemCaseSensitive (s->message, "items");
  return cJSON_IsArray (all) && cJSON_GetArraySize (all) ? all : NULL;
}

static row_t *
all_rows (const dp_view_source_t *from, size_t n, size_t *n_rows)
{
  row_t *r = NULL;
  *n_rows  = 0;
  for (size_t s = 0; s < n; s++)
    {
      const cJSON *items = items_of (&from[s]);
      const size_t more  = items ? (size_t)cJSON_GetArraySize (items) : 1u;
      r = (row_t *)dp_xreallocn (r, *n_rows + more, sizeof *r);
      if (!items)
        r[(*n_rows)++] = (row_t){ &from[s], NULL };
      const cJSON *item;
      cJSON_ArrayForEach (item, items) r[(*n_rows)++]
          = (row_t){ &from[s], item };
    }
  return r;
}

size_t
dp__view_rows (const dp_view_source_t *from, size_t n, size_t chosen,
               size_t *whose)
{
  size_t       all;
  row_t       *row = all_rows (from, n, &all);
  const size_t at  = chosen < all ? chosen : all - 1u;
  if (whose)
    *whose = (size_t)(row[at].from - from);
  free (row);
  return all;
}

/* "pool rx.0", "rx.0", "2.2GHz", or "" for the only one. */
static void
name_of (const row_t *r, dp_view_shown_t *out)
{
  const cJSON *name = cJSON_GetObjectItemCaseSensitive (r->item, "name");
  out->text[0]      = 0;
  if (r->from->name)
    dp__view_add (out, r->from->name);
  if (r->from->name && cJSON_IsString (name))
    dp__view_add (out, " ");
  if (cJSON_IsString (name))
    dp__view_add (out, name->valuestring);
}

/** What drawing one screen needs at hand. */
typedef struct
{
  dp_view_grid_t *g;
  size_t          wide;             /* of the screen in the window */
  char            say[DP_VIEW_SAY]; /* the first mistake met */
  int             cut;              /* something had no room */
  int             moves;            /* Left and Right show more */
  dp_view_shown_t shown;            /* the line in hand */
} pen_t;

static int
show (pen_t *p, const row_t *r, const dp_view_t *v, const dp_view_line_t *l)
{
  /* Before the first message nothing is missing yet. */
  char *say = r->from->message && !p->say[0] ? p->say : NULL;
  return dp__view_show (v, l, r->from->message, r->item, &p->shown, say);
}

/* ── the title ────────────────────────────────────────────────────────── */

void
dp__view_ago (double s, char *out, size_t n)
{
  if (!(s > 0.0))
    s = 0.0;
  if (s < 120.0)
    snprintf (out, n, "%.0f s ago", floor (s));
  else if (s < 7200.0)
    snprintf (out, n, "%.0f min ago", floor (s / 60.0));
  else if (s < 172800.0)
    snprintf (out, n, "%.0f h ago", floor (s / 3600.0));
  else
    snprintf (out, n, "%.0f days ago", floor (s / 86400.0));
}

static int
ended (const dp_view_source_t *s)
{
  return cJSON_IsTrue (cJSON_GetObjectItemCaseSensitive (s->message, "ended"));
}

static void
title (pen_t *p, const row_t *r, int alone)
{
  dp_view_shown_t left = { .text = "" };
  char            when[64], right[600];
  size_t          end = p->wide;
  if (alone)
    name_of (r, &left);
  if (r->from->view->title.n
      && show (p, r, r->from->view, &r->from->view->title))
    {
      if (left.text[0])
        dp__view_add (&left, " \xc2\xb7 ");
      dp__view_add (&left, p->shown.text);
    }
  if (r->from->state)
    snprintf (right, sizeof right, "%.500s", r->from->state);
  else if (r->from->message)
    {
      dp__view_ago (r->from->age_s, when, sizeof when);
      snprintf (right, sizeof right, "%s %s",
                ended (r->from) ? "Ended" : "Updated", when);
    }
  else
    snprintf (right, sizeof right, "Waiting for values%s%.500s",
              r->from->place ? " at " : "",
              r->from->place ? r->from->place : "");
  /* When, then what was lost, then the title with what is left. */
  end -= put_right (p->g, 0, p->wide / 3, end, right, DP_VIEW_PLAIN, 0);
  for (size_t k = r->from->view->warning.n; k-- > 0;)
    if (show (p, r, r->from->view, &r->from->view->warning.line[k]) && end > 4)
      {
        end -= 2;
        end -= put_right (p->g, 0, 1, end, p->shown.text, DP_VIEW_PLAIN,
                          DP_VIEW_ALARM);
      }
  if (end > 3)
    put (p->g, 0, 1, end - 2, left.text, DP_VIEW_PLAIN, DP_VIEW_BOLD);
}

/* ── the list ─────────────────────────────────────────────────────────── */

/* A column of numbers has its figures under each other, at the right. */
static int
of_numbers (const dp_view_line_t *l)
{
  for (size_t k = 0; k < l->n; k++)
    if (l->part[k].value)
      return l->part[k].form != 0;
  return 0;
}

static int
warns (pen_t *p, const row_t *r)
{
  const dp_view_t *v = r->from->view;
  if (r->from->tail)
    return 1;
  for (size_t k = 0; k < v->warning.n; k++)
    if (show (p, r, v, &v->warning.line[k]))
      return 1;
  return 0;
}

/* From row `top` on, `tall` rows with the header. */
static void
list (pen_t *p, const dp_view_t *v, const row_t *row, size_t n_rows,
      int several, dp_view_hand_t *hand, size_t top, size_t tall)
{
  const size_t shown = tall - 1u;
  const size_t cols  = v->list.n;
  size_t      *wide  = (size_t *)dp_xcalloc (cols + 1u, sizeof *wide);
  size_t       names = 8; /* "Receiver" */
  if (hand->chosen < hand->first)
    hand->first = hand->chosen;
  if (hand->chosen >= hand->first + shown)
    hand->first = hand->chosen - shown + 1u;
  if (hand->first + shown > n_rows)
    hand->first = n_rows - shown;
  for (size_t c = 0; c < cols; c++)
    wide[c] = dp__view_columns (v->list.line[c].label);
  /* Every row counts, so that no column moves while the list scrolls. */
  for (size_t k = 0; k < n_rows; k++)
    {
      name_of (&row[k], &p->shown);
      const size_t n = dp__view_columns (p->shown.text);
      names          = n > names ? n : names;
      for (size_t c = 0; c < cols; c++)
        if (show (p, &row[k], v, &v->list.line[c]))
          {
            const size_t m = dp__view_columns (p->shown.text);
            wide[c]        = m > wide[c] ? m : wide[c];
          }
    }
  put (p->g, top, 3, names, "Receiver", DP_VIEW_PLAIN, DP_VIEW_DIM);
  for (size_t k = 0; k <= shown; k++)
    {
      const size_t at = hand->first + k - 1u;
      size_t       x  = 3u + names + 2u;
      if (k)
        {
          const int is = at == hand->chosen;
          name_of (&row[at], &p->shown);
          if (is)
            put (p->g, top + k, 1, 1, ">", DP_VIEW_PLAIN, DP_VIEW_BOLD);
          if (several && warns (p, &row[at]))
            put (p->g, top + k, 2, 1, "!", DP_VIEW_PLAIN, DP_VIEW_ALARM);
          name_of (&row[at], &p->shown);
          put (p->g, top + k, 3, names, p->shown.text, DP_VIEW_PLAIN,
               is ? DP_VIEW_BOLD : 0);
        }
      for (size_t c = 0; c < cols; c++)
        {
          const dp_view_line_t *l = &v->list.line[c];
          if (x + wide[c] > p->wide)
            {
              p->cut = 1;
              break;
            }
          const char     *text  = l->label;
          dp_view_color_t color = DP_VIEW_PLAIN;
          if (k)
            {
              text  = show (p, &row[at], v, l) ? p->shown.text : "";
              color = p->shown.color;
            }
          /* What has ended was so, and isn't any more: no color says so. */
          const int over = k && (row[at].from->state || ended (row[at].from));
          const int look = !k || over ? DP_VIEW_DIM : 0;
          if (over)
            color = DP_VIEW_PLAIN;
          if (of_numbers (l))
            put_right (p->g, top + k, x, x + wide[c], text, color, look);
          else
            put (p->g, top + k, x, wide[c], text, color, look);
          x += wide[c] + 2u;
        }
    }
  free (wide);
}

/* ── the panels ───────────────────────────────────────────────────────── */

/** One row inside a panel. */
typedef struct
{
  char           *label; /* or NULL */
  char           *text;
  dp_view_color_t color;
} inner_t;

typedef struct
{
  inner_t *row;
  size_t   n;
} inside_t;

static char *
copy (const char *s, size_t n)
{
  char *c = (char *)dp_xmalloc (n + 1u);
  memcpy (c, s, n);
  c[n] = 0;
  return c;
}

static void
inner (inside_t *in, const char *label, const char *text, size_t n,
       dp_view_color_t color)
{
  in->row = (inner_t *)dp_xreallocn (in->row, in->n + 1u, sizeof *in->row);
  in->row[in->n++] = (inner_t){ label ? copy (label, strlen (label)) : NULL,
                                copy (text, n), color };
}

static void
free_inside (inside_t *in)
{
  for (size_t k = 0; k < in->n; k++)
    {
      free (in->row[k].label);
      free (in->row[k].text);
    }
  free (in->row);
  in->row = NULL;
  in->n   = 0;
}

/* Every value in `at`, by its own name behind `before`. */
static void
each (pen_t *p, const row_t *r, const dp_view_t *v, const cJSON *at,
      const char *before, inside_t *in)
{
  const cJSON *one;
  cJSON_ArrayForEach (one, at)
  {
    static const char *const FORM[]
        = { "form", "version", "items", "name", "ended" };
    char name[256];
    int  form = 0;
    for (size_t k = 0; !before[0] && k < sizeof FORM / sizeof *FORM; k++)
      form |= !strcmp (one->string, FORM[k]);
    const int k = snprintf (name, sizeof name, "%s%s%s", before,
                            before[0] ? "." : "", one->string);
    if (form || k < 0 || (size_t)k >= sizeof name || cJSON_IsArray (one))
      continue;
    if (cJSON_IsObject (one))
      {
        each (p, r, v, one, name, in);
        continue;
      }
    dp_view_part_t  part  = { .text = name, .value = 1 };
    dp_view_line_t  line  = { .part = &part, .n = 1 };
    dp_view_shown_t label = { .text = "" };
    (void)show (p, r, v, &line);
    dp__view_add (&label, name);
    inner (in, label.text, p->shown.text, strlen (p->shown.text),
           p->shown.color);
  }
}

/* A long text over as many rows of `wide` columns as it needs, `most`
   characters of it. With `most` it always has the rows of the longest, so
   that nothing moves when the next one is shorter. */
static void
wrapped (pen_t *p, size_t wide, size_t most, inside_t *in)
{
  const char *at   = p->shown.text;
  size_t      left = dp__view_columns (at);
  size_t      rows = most ? (most + wide - 1u) / wide : 1u;
  const int   cut  = most && left > most;
  if (cut)
    left = most;
  while (left || rows)
    {
      const size_t n    = left < wide ? left : wide;
      size_t       size = 0;
      for (size_t k = 0; k < n; k++)
        size += bytes_of (at + size);
      inner (in, NULL, at, size, p->shown.color);
      at += size;
      left -= n;
      rows -= rows > 0;
      if (cut && !left && n)
        {
          /* The last character says that there is more. */
          char  *text = in->row[in->n - 1].text;
          size_t end  = strlen (text);
          while (end && ((unsigned char)text[end - 1] & 0xc0) == 0x80)
            end--;
          char *more = (char *)dp_xmalloc (end + 3u);
          memcpy (more, text, end - 1u);
          memcpy (more + end - 1u, "\xe2\x80\xa6", 4);
          free (text);
          in->row[in->n - 1].text = more;
        }
    }
}

static void
fill (pen_t *p, const row_t *r, const dp_view_t *v, const dp_view_panel_t *q,
      size_t wide, inside_t *in)
{
  for (size_t k = 0; k < q->n; k++)
    {
      const dp_view_line_t *l = &q->line[k];
      if (l->all)
        {
          const char  *group = l->part[0].text;
          const cJSON *at = cJSON_GetObjectItemCaseSensitive (r->item, group);
          if (!at)
            at = cJSON_GetObjectItemCaseSensitive (r->from->message, group);
          /* A group that is null or empty has nothing to show now. One that
             isn't there, or is a value, is a mistake in the file. */
          if (!cJSON_IsObject (at) && !cJSON_IsNull (at))
            {
              if (r->from->message && !l->mark && !p->say[0])
                dp__view_missing (v, l, group, r->from->message, r->item,
                                  p->say);
              continue;
            }
          /* By their own names, which the panel's heading explains. */
          const size_t first = in->n;
          each (p, r, v, at, group, in);
          for (size_t m = first; m < in->n; m++)
            {
              char        *name = in->row[m].label;
              const size_t cut  = strlen (group) + 1u;
              memmove (name, name + cut, strlen (name + cut) + 1u);
            }
          continue;
        }
      if (!show (p, r, v, l))
        continue;
      if (l->label)
        inner (in, l->label, p->shown.text, strlen (p->shown.text),
               p->shown.color);
      else
        wrapped (p, wide - 4u, q->most, in);
    }
}

/* A box of `tall` rows with its border, and what is in it. */
static void
box (pen_t *p, size_t top, size_t left, size_t wide, size_t tall,
     const char *name, const inside_t *in)
{
  dp_view_grid_t *g = p->g;
  for (size_t x = 1; x + 1u < wide; x++)
    {
      put (g, top, left + x, 1, "\xe2\x94\x80", DP_VIEW_PLAIN, DP_VIEW_DIM);
      put (g, top + tall - 1u, left + x, 1, "\xe2\x94\x80", DP_VIEW_PLAIN,
           DP_VIEW_DIM);
    }
  static const char *const CORNER[2][2]
      = { { "\xe2\x94\x8c", "\xe2\x94\x90" },
          { "\xe2\x94\x94", "\xe2\x94\x98" } };
  for (int y = 0; y < 2; y++)
    for (int x = 0; x < 2; x++)
      put (g, y ? top + tall - 1u : top, x ? left + wide - 1u : left, 1,
           CORNER[y][x], DP_VIEW_PLAIN, DP_VIEW_DIM);
  const size_t n
      = put (g, top, left + 2u, wide - 4u, name, DP_VIEW_PLAIN, DP_VIEW_BOLD);
  put (g, top, left + 1u, 1, " ", DP_VIEW_PLAIN, 0);
  put (g, top, left + 2u + n, 1, " ", DP_VIEW_PLAIN, 0);
  for (size_t k = 0; k + 2u < tall; k++)
    {
      const size_t y = top + 1u + k;
      put (g, y, left, 1, "\xe2\x94\x82", DP_VIEW_PLAIN, DP_VIEW_DIM);
      put (g, y, left + wide - 1u, 1, "\xe2\x94\x82", DP_VIEW_PLAIN,
           DP_VIEW_DIM);
      if (k >= in->n)
        continue;
      const inner_t *i    = &in->row[k];
      size_t         from = left + 2u;
      if (!i->label)
        {
          put (g, y, from, wide - 4u, i->text, i->color, 0);
          continue;
        }
      from += put (g, y, from, wide - 4u, i->label, DP_VIEW_PLAIN, 0) + 1u;
      put_right (g, y, from, left + wide - 2u, i->text, i->color, 0);
    }
}

/* One box over the whole width, with as much of it as has room. */
static void
one_box (pen_t *p, size_t top, size_t end, const char *name, inside_t *in)
{
  const size_t room = end > top ? end - top : 0;
  size_t       tall = in->n + 2u;
  if (tall > room)
    {
      tall       = room;
      p->cut     = 1;
      p->g->more = 1;
    }
  if (tall >= 3)
    box (p, top, 0, p->wide, tall, name, in);
  free_inside (in);
}

/* A line of a list's row, whole: a long value without spaces as it stands,
   since a line in hand has less room than a frame may need. */
static const char *
whole (pen_t *p, const row_t *r, const dp_view_t *v, const dp_view_line_t *l)
{
  if (!show (p, r, v, l))
    return "";
  const cJSON *one
      = l->n == 1 && l->part[0].value && !l->part[0].form
            ? dp__view_value (r->from->message, r->item, l->part[0].text)
            : NULL;
  if (!cJSON_IsString (one))
    return p->shown.text;
  for (const char *c = one->valuestring; *c; c++)
    if (*c <= ' ' || *c >= 0x7f)
      return p->shown.text;
  return one->valuestring;
}

/* `text` from its character `n` on. */
static const char *
from_character (const char *text, size_t n)
{
  while (n-- && *text)
    text += bytes_of (text);
  return text;
}

/* A panel with a row for each of a list's, newest first, over the window's
   whole width. Its last column has what the others leave, and moves with
   `hand->right`. As many rows as there is room for, and one at least.
   Returns its height, or 0 with none. */
static size_t
rows_of (pen_t *p, const row_t *r, const dp_view_t *v,
         const dp_view_panel_t *q, dp_view_hand_t *hand, size_t top,
         size_t end)
{
  const cJSON *list = dp__view_list (r->from->message, r->item, q->each);
  if (!list && r->from->message && !p->say[0])
    dp__view_missing (v, &(dp_view_line_t){ .line = q->line_of }, q->each,
                      r->from->message, r->item, p->say);
  if (r->from->message && !cJSON_IsObject (list))
    return 0; /* such as the frames of a receiver without one */
  const cJSON *rows = cJSON_GetObjectItemCaseSensitive (list, "rows");
  const size_t n    = (size_t)cJSON_GetArraySize (rows);
  if (end < top + 4u)
    {
      p->cut     = 1;
      p->g->more = 1;
      return 0;
    }
  const size_t room  = end - top - 3u;
  const size_t shown = n < room ? n : room;
  if (shown < n)
    p->g->more = 1;

  /* Every row counts, so that no column moves when another one comes. */
  const size_t wide = p->g->cols;
  const size_t last = q->n - 1u;
  size_t      *col  = (size_t *)dp_xcalloc (q->n, sizeof *col);
  size_t       most = 0;
  const cJSON *one;
  for (size_t c = 0; c < q->n; c++)
    {
      const dp_view_line_t *l = &q->line[c];
      col[c]                  = dp__view_columns (l->label);
      cJSON_ArrayForEach (one, rows)
      {
        const row_t  at = { r->from, one };
        const size_t m  = dp__view_columns (whole (p, &at, v, l));
        if (c == last)
          most = m > most ? m : most;
        else
          col[c] = m > col[c] ? m : col[c];
      }
    }
  size_t taken = 2;
  for (size_t c = 0; c < last; c++)
    taken += col[c] + 2u;
  const size_t left = taken + 2u < wide ? wide - 2u - taken : 0;
  const size_t step = left > 1 ? left / 2u : 1u;
  const size_t over = most > left ? most - left : 0;
  p->moves          = over > 0;
  if (hand->right > (over + step - 1u) / step)
    hand->right = (over + step - 1u) / step;
  const size_t skip = hand->right * step < over ? hand->right * step : over;

  /* The list says itself what it leaves out. */
  const cJSON *total = cJSON_GetObjectItemCaseSensitive (list, "total");
  char         name[256];
  if (cJSON_IsNumber (total) && total->valuedouble > (double)shown)
    snprintf (name, sizeof name, "%.180s \xc2\xb7 the newest %zu of %.0f",
              q->name, shown, total->valuedouble);
  else
    snprintf (name, sizeof name, "%.180s", q->name);
  const inside_t none = { NULL, 0 };
  box (p, top, 0, wide, (shown ? shown : 1u) + 3u, name, &none);

  one = rows ? rows->child : NULL;
  for (size_t k = 0; k <= (shown ? shown : 1u); k++)
    {
      const size_t y  = top + 1u + k;
      const row_t  at = { r->from, k ? one : NULL };
      size_t       x  = 2;
      for (size_t c = 0; c < q->n && x + 2u < wide; x += col[c++] + 2u)
        {
          const dp_view_line_t *l     = &q->line[c];
          const char           *text  = k ? DP_VIEW_NONE : l->label;
          dp_view_color_t       color = DP_VIEW_PLAIN;
          const int             look  = k ? 0 : DP_VIEW_DIM;
          if (k && at.item)
            {
              text  = whole (p, &at, v, l);
              color = p->shown.color;
            }
          const size_t has = wide - 2u - x;
          if (c < last)
            {
              const size_t w = col[c] < has ? col[c] : has;
              if (of_numbers (l))
                put_right (p->g, y, x, x + w, text, color, look);
              else
                put (p->g, y, x, w, text, color, look);
              continue;
            }
          const int moved = k && at.item && skip && left;
          put (p->g, y, x, has, moved ? from_character (text, skip) : text,
               color, look);
          if (moved)
            put (p->g, y, x, 1, "\xe2\x80\xa6", color, look);
        }
      if (k && one)
        one = one->next;
    }
  free (col);
  return (shown ? shown : 1u) + 3u;
}

/* All panels of one row of the list, from `top` to before `end`. */
static void
panels (pen_t *p, const row_t *r, dp_view_hand_t *hand, size_t top, size_t end)
{
  if (r->from->tail)
    {
      inside_t in = { NULL, 0 };
      for (const char *at = r->from->tail; *at;)
        {
          const size_t n   = strcspn (at, "\n");
          char        *one = copy (at, n);
          p->shown         = (dp_view_shown_t){ .text = "" };
          dp__view_add (&p->shown, one);
          free (one);
          wrapped (p, p->wide - 4u, 0, &in);
          at += n + (at[n] == '\n');
        }
      one_box (p, top, end, r->from->log, &in);
      return;
    }
  const dp_view_t *v    = r->from->view;
  const int        two  = p->wide >= TWO;
  const size_t     half = two ? p->wide / 2u : p->wide;
  if (!v->n_panel)
    {
      /* No screen file: every value, by its name. */
      inside_t in = { NULL, 0 };
      each (p, r, v, r->item, "", &in);
      each (p, r, v, r->from->message, "", &in);
      one_box (p, top, end, "Values", &in);
      return;
    }
  for (size_t k = 0; k < v->n_panel;)
    {
      const dp_view_panel_t *q[2]  = { &v->panel[k++], NULL };
      inside_t               in[2] = { { NULL, 0 }, { NULL, 0 } };
      if (q[0]->each)
        {
          top += rows_of (p, r, v, q[0], hand, top, end);
          if (p->cut)
            end = top;
          continue;
        }
      fill (p, r, v, q[0], q[0]->full ? p->wide : half, &in[0]);
      if (!in[0].n)
        continue; /* such as the frame of a receiver without one */
      while (two && !q[0]->full && k < v->n_panel && !v->panel[k].full
             && !in[1].n)
        {
          q[1] = &v->panel[k++];
          fill (p, r, v, q[1], half, &in[1]);
        }
      const size_t n    = in[0].n > in[1].n ? in[0].n : in[1].n;
      const size_t tall = n + 2u;
      if (top + tall <= end)
        {
          box (p, top, 0, q[0]->full ? p->wide : half, tall, q[0]->name,
               &in[0]);
          if (in[1].n)
            box (p, top, half, half, tall, q[1]->name, &in[1]);
          top += tall;
        }
      else
        {
          p->cut     = 1;
          p->g->more = 1;
          end        = top; /* and what comes after it has no room either */
        }
      free_inside (&in[0]);
      free_inside (&in[1]);
    }
}

/* ── the last line ────────────────────────────────────────────────────── */

/* How far: the first value of the line over its second. */
static double
part_done (const row_t *r, const dp_view_line_t *l)
{
  double x[2];
  size_t n = 0;
  for (size_t k = 0; k < l->n && n < 2; k++)
    if (l->part[k].value)
      {
        const cJSON *v
            = dp__view_value (r->from->message, r->item, l->part[k].text);
        if (!cJSON_IsNumber (v))
          return NAN;
        x[n++] = v->valuedouble;
      }
  return n == 2 && x[1] > 0.0 ? fmin (fmax (x[0] / x[1], 0.0), 1.0) : NAN;
}

static void
last_line (pen_t *p, const row_t *r, const dp_view_hand_t *hand)
{
  /* The bar gives way to the word that something is not shown. */
  size_t           bar = p->cut ? 12u : 24u;
  const dp_view_t *v   = r->from->view;
  const size_t     y   = p->g->rows - 1u;
  size_t           x = 1, end = p->wide;
  if (hand->say || p->say[0])
    {
      put (p->g, y, x, p->g->cols - 1u, hand->say ? hand->say : p->say,
           DP_VIEW_YELLOW, 0);
      return;
    }
  if (hand->keys)
    end -= put_right (p->g, y, x, end, hand->keys, DP_VIEW_PLAIN, DP_VIEW_DIM);
  if (hand->keys && p->moves && end > 12)
    end -= put_right (p->g, y, x, end, "\xe2\x86\x90\xe2\x86\x92 move  ",
                      DP_VIEW_PLAIN, DP_VIEW_DIM);
  for (size_t k = 0; k < v->bottom.n; k++)
    {
      const dp_view_line_t *l = &v->bottom.line[k];
      if (!show (p, r, v, l))
        continue;
      const double done = part_done (r, l);
      if (x + bar + dp__view_columns (p->shown.text) + 3u > end)
        bar = 12;
      if (isfinite (done) && x + bar + 1u < end)
        {
          const size_t full = (size_t)lround (done * (double)bar);
          for (size_t b = 0; b < bar; b++)
            put (p->g, y, x + b, 1, b < full ? "\xe2\x94\x81" : "\xe2\x94\x80",
                 b < full ? DP_VIEW_GREEN : DP_VIEW_PLAIN,
                 b < full ? 0 : DP_VIEW_DIM);
          x += bar + 1u;
        }
      if (x + 1u < end)
        x += put (p->g, y, x, end - x - 1u, p->shown.text, p->shown.color, 0)
             + 2u;
      break; /* one of them: a live input has no length */
    }
  static const char *const MORE[] = { "more in a larger window", "more" };
  for (size_t k = 0; p->cut && k < 2; k++)
    if (x + strlen (MORE[k]) + 1u < end)
      {
        put (p->g, y, x, end - x, MORE[k], DP_VIEW_YELLOW, 0);
        break;
      }
}

/* ── all of it ────────────────────────────────────────────────────────── */

void
dp__view_draw (const dp_view_t *v, const dp_view_source_t *from, size_t n,
               dp_view_hand_t *hand, size_t rows, size_t cols,
               dp_view_grid_t *out)
{
  if (rows != out->rows || cols != out->cols || !out->cell)
    {
      free (out->cell);
      out->cell = (dp_view_cell_t *)dp_xcalloc (dp_size_mul_sat (rows, cols),
                                                sizeof *out->cell);
      out->rows = rows;
      out->cols = cols;
    }
  out->more = 0;
  for (size_t k = 0; k < rows * cols; k++)
    out->cell[k] = (dp_view_cell_t){ .c = " " };

  pen_t *p = (pen_t *)dp_xcalloc (1, sizeof *p);
  p->g     = out;
  p->wide  = cols < WIDE ? cols : WIDE;
  size_t n_rows;
  row_t *row = all_rows (from, n, &n_rows);
  if (hand->chosen >= n_rows)
    hand->chosen = n_rows - 1u;
  const row_t *r    = &row[hand->chosen];
  const int    many = n_rows > 1 && !hand->alone;
  size_t       top  = 1;
  title (p, r, n_rows > 1 && hand->alone);
  if (many && rows > 3)
    {
      /* The title, the list's header and the last line are always there. */
      const size_t room = rows - 2u;
      const size_t tall = n_rows + 1u < room ? n_rows + 1u : room;
      list (p, v, row, n_rows, n > 1, hand, top, tall);
      top += tall;
    }
  if (rows > 2 && p->wide >= NARROW)
    panels (p, r, hand, top, rows - 1u);
  if (rows > 1)
    last_line (p, r, hand);
  free (row);
  free (p);
}
