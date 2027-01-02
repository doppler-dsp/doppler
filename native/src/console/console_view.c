/**
 * @file console_view.c
 * @brief Reading a screen file. It is read once, before anything is drawn, so
 *        a mistake in it is a sentence on the normal screen.
 */
#include "console_private.h"

#include "doppler/clib_common.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** A preset as the build made it from its file (console_presets.c). */
typedef struct
{
  const char *name;
  const char *text;
} preset_t;

extern const preset_t dp__view_presets[];

/* ── small things ─────────────────────────────────────────────────────── */

static char *
copy (const char *from, size_t n)
{
  char *s = (char *)dp_xmalloc (n + 1u);
  memcpy (s, from, n);
  s[n] = 0;
  return s;
}

/* Without the spaces at both ends. */
static char *
trimmed (const char *from, size_t n)
{
  while (n && (*from == ' ' || *from == '\t'))
    {
      from++;
      n--;
    }
  while (n && (from[n - 1] == ' ' || from[n - 1] == '\t'))
    n--;
  return copy (from, n);
}

/* One more of `size` bytes, all zero, at the end of an array of `*n`. */
static void *
one_more (void *array, size_t *n, size_t size)
{
  char *a = (char *)dp_xreallocn (array, *n + 1u, size);
  memset (a + *n * size, 0, size);
  ++*n;
  return a;
}

static int
wrong (char *say, const char *name, int line, const char *form, ...)
{
  va_list ap;
  int     k = snprintf (say, DP_VIEW_SAY, "%s, line %d: ", name, line);
  if (k < 0 || k >= DP_VIEW_SAY)
    return -1;
  va_start (ap, form);
  vsnprintf (say + k, (size_t)(DP_VIEW_SAY - k), form, ap);
  va_end (ap);
  return -1;
}

/* ── a line ───────────────────────────────────────────────────────────── */

static void
free_line (dp_view_line_t *l)
{
  for (size_t k = 0; k < l->n; k++)
    free (l->part[k].text);
  free (l->part);
  free (l->label);
}

/* What stands between the braces, `n` bytes: a name, and after a colon one of
   the forms. */
static int
value_part (dp_view_part_t *p, const char *in, size_t n)
{
  const char *colon = (const char *)memchr (in, ':', n);
  const char *end   = in + n;
  p->value          = 1;
  p->text           = trimmed (in, colon ? (size_t)(colon - in) : n);
  if (!p->text[0] || strpbrk (p->text, " \t{"))
    return -1;
  if (!colon)
    return 0;
  const char *f = colon + 1;
  if (end - f == 1 && *f == ',')
    p->form = ',';
  else if (end - f == 1 && *f == 'x')
    p->form = 'x';
  else if (end - f == 3 && f[0] == '0' && f[1] >= '1' && f[1] <= '9'
           && f[2] == 'x')
    {
      p->form   = 'x';
      p->digits = f[1] - '0';
    }
  else
    {
      p->plus = f < end && *f == '+';
      f += p->plus;
      if (end - f != 3 || f[0] != '.' || f[1] < '0' || f[1] > '9'
          || f[2] != 'f')
        return -1;
      p->form   = 'f';
      p->digits = f[1] - '0';
    }
  return 0;
}

/* `text` in its pieces. */
static int
pieces (dp_view_line_t *l, const char *text, const char *name, char *say)
{
  while (*text)
    {
      const size_t plain = strcspn (text, "{");
      if (plain)
        {
          l->part
              = (dp_view_part_t *)one_more (l->part, &l->n, sizeof *l->part);
          l->part[l->n - 1].text = copy (text, plain);
          text += plain;
          continue;
        }
      const char *close = strchr (text, '}');
      if (!close)
        return wrong (say, name, l->line, "a \"{\" without its \"}\".");
      const size_t n = (size_t)(close - text) - 1u;
      l->part = (dp_view_part_t *)one_more (l->part, &l->n, sizeof *l->part);
      dp_view_part_t *p = &l->part[l->n - 1];
      if (value_part (p, text + 1, n) != 0)
        return wrong (say, name, l->line,
                      "\"{%.*s}\": use .1f, +.1f, a comma, x or 04x.",
                      n > 60 ? 60 : (int)n, text + 1);
      const size_t m = strlen (p->text);
      if (m > 2 && !strcmp (p->text + m - 2, ".*") && !p->form)
        {
          p->text[m - 2] = 0;
          l->all         = 1;
        }
      if (strchr (p->text, '*'))
        return wrong (say, name, l->line,
                      "\"{%.*s}\": a star stands for a whole group, as in "
                      "{frame.*}.",
                      n > 60 ? 60 : (int)n, text + 1);
      text = close + 1;
    }
  if (l->all && (l->n != 1 || l->label))
    return wrong (say, name, l->line,
                  "\"{%s.*}\" gives lines of its own, so it stands alone.",
                  l->part[0].value ? l->part[0].text : "group");
  return 0;
}

static dp_view_line_t *
new_line (dp_view_panel_t *p, int line)
{
  p->line = (dp_view_line_t *)one_more (p->line, &p->n, sizeof *p->line);
  p->line[p->n - 1].line = line;
  return &p->line[p->n - 1];
}

static void
free_panel (dp_view_panel_t *p)
{
  for (size_t k = 0; k < p->n; k++)
    free_line (&p->line[k]);
  free (p->line);
  free (p->name);
  free (p->each);
}

/* ── the sections ─────────────────────────────────────────────────────── */

typedef struct
{
  dp_view_t  *v;
  const char *name; /* the file's, for the sentences */
  char       *say;
  int         line;
  int         section; /* one of these */
  size_t      program; /* in PROGRAM: which */
} reader_t;

enum
{
  NOWHERE,
  PRESET,
  PROGRAMS,
  PROGRAM, /* one program's own, for the console that starts them */
  LIST,
  SCREEN,
  COLORS,
  PANEL
};

static const char NAME_CHARS[] = "abcdefghijklmnopqrstuvwxyz"
                                 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_";

static const char EXPECTED[]
    = "expected \"label = text {value}\", a \"[panel]\" or a comment that "
      "starts with #.";

/* The program of that name, made if it is new. -1 for a name that can't be
   a file's. */
static int
program_of (reader_t *r, const char *name)
{
  dp_view_t *v = r->v;
  for (const char *c = name; *c || c == name; c++)
    if (!*c || !strchr (NAME_CHARS, *c))
      return wrong (r->say, r->name, r->line,
                    "\"%.60s\" is no program's name: use letters, digits, "
                    "\".\", \"-\" and \"_\".",
                    name);
  for (r->program = 0; r->program < v->n_program; r->program++)
    if (!strcmp (v->program[r->program].name, name))
      return 0;
  v->program = (dp_view_program_t *)one_more (v->program, &v->n_program,
                                              sizeof *v->program);
  v->program[r->program].name = copy (name, strlen (name));
  v->program[r->program].line = r->line;
  return 0;
}

/* `[name]`, `[name; full width, 512 characters]` or
   `[name; full width, list of frames]`. */
static int
section (reader_t *r, const char *in, size_t n)
{
  static const struct
  {
    const char *name;
    int         is;
  } KNOWN[]        = { { "preset", PRESET },
                       { "programs", PROGRAMS },
                       { "list", LIST },
                       { "screen", SCREEN },
                       { "colors", COLORS } };
  const char *semi = (const char *)memchr (in, ';', n);
  char       *name = trimmed (in, semi ? (size_t)(semi - in) : n);
  for (size_t k = 0; !semi && k < sizeof KNOWN / sizeof *KNOWN; k++)
    if (!strcmp (name, KNOWN[k].name))
      {
        r->section = KNOWN[k].is;
        free (name);
        return 0;
      }
  if (!semi && !strncmp (name, "program ", 8))
    {
      r->section   = PROGRAM;
      char     *is = trimmed (name + 8, strlen (name + 8));
      const int rc = program_of (r, is);
      free (is);
      free (name);
      return rc;
    }
  if (!name[0])
    {
      free (name);
      return wrong (r->say, r->name, r->line, "%s", EXPECTED);
    }
  dp_view_t *v = r->v;
  v->panel
      = (dp_view_panel_t *)one_more (v->panel, &v->n_panel, sizeof *v->panel);
  dp_view_panel_t *p = &v->panel[v->n_panel - 1];
  p->name            = name;
  p->line_of         = r->line;
  r->section         = PANEL;
  for (const char *at = semi; at;)
    {
      const char  *from  = at + 1;
      const size_t left  = (size_t)(in + n - from);
      const char  *comma = (const char *)memchr (from, ',', left);
      char *word = trimmed (from, comma ? (size_t)(comma - from) : left);
      char  rest[16];
      int   ok = 1;
      if (!strcmp (word, "full width"))
        p->full = 1;
      else if (!strncmp (word, "list of ", 8) && !p->each
               && !strpbrk (word + 8, " \t{}"))
        {
          p->each = copy (word + 8, strlen (word + 8));
          p->full = 1;
        }
      else
        {
          unsigned long most = 0;
          ok      = sscanf (word, "%7lu %15s", &most, rest) == 2 && most
                    && !strcmp (rest, "characters");
          p->most = (size_t)most;
        }
      if (!ok)
        (void)wrong (r->say, r->name, r->line,
                     "\"%.60s\": after the panel's name come \"full width\", "
                     "\"512 characters\" and \"list of frames\".",
                     word);
      free (word);
      if (!ok)
        return -1;
      at = comma;
    }
  return 0;
}

static int
color_of (const char *word, size_t n, dp_view_color_t *out)
{
  static const char *const NAMES[]
      = { [DP_VIEW_PLAIN] = "plain",    [DP_VIEW_GREEN] = "green",
          [DP_VIEW_YELLOW] = "yellow",  [DP_VIEW_RED] = "red",
          [DP_VIEW_BLUE] = "blue",      [DP_VIEW_CYAN] = "cyan",
          [DP_VIEW_MAGENTA] = "magenta" };
  for (size_t k = 0; k < sizeof NAMES / sizeof *NAMES; k++)
    if (strlen (NAMES[k]) == n && !memcmp (NAMES[k], word, n))
      {
        *out = (dp_view_color_t)k;
        return 0;
      }
  return -1;
}

/* `yes green, lost red, other yellow`. */
static int
colors (reader_t *r, const char *name, const char *text)
{
  for (const char *at = text; at;)
    {
      const char *comma = strchr (at, ',');
      char *one = trimmed (at, comma ? (size_t)(comma - at) : strlen (at));
      char *gap = strrchr (one, ' ');
      dp_view_color_t color;
      if (!gap || color_of (gap + 1, strlen (gap + 1), &color) != 0)
        {
          (void)wrong (r->say, r->name, r->line,
                       "\"%.60s\": expected a value and a color: plain, "
                       "green, yellow, red, blue, cyan or magenta.",
                       one);
          free (one);
          return -1;
        }
      char      *is = trimmed (one, (size_t)(gap - one));
      dp_view_t *v  = r->v;
      free (one);
      v->rule
          = (dp_view_rule_t *)one_more (v->rule, &v->n_rule, sizeof *v->rule);
      dp_view_rule_t *rule = &v->rule[v->n_rule - 1];
      rule->name           = copy (name, strlen (name));
      rule->color          = color;
      if (strcmp (is, "other"))
        rule->is = is;
      else
        free (is);
      at = comma ? comma + 1 : NULL;
    }
  return 0;
}

static void
put (char **where, const char *text)
{
  free (*where);
  *where = copy (text, strlen (text));
}

/* A program's command, which has to close its quotes. */
static int
command (reader_t *r, const char *text)
{
  int open = 0;
  for (const char *c = text; *c; c++)
    open ^= *c == '"';
  if (open)
    return wrong (r->say, r->name, r->line,
                  "a \" without the one that closes it.");
  put (&r->v->program[r->program].run, text);
  r->v->program[r->program].line = r->line;
  return 0;
}

/* `label = text` in the section the reader is in. */
static int
entry (reader_t *r, char mark, const char *label, const char *text)
{
  dp_view_t      *v = r->v;
  dp_view_line_t *l = NULL;
  switch (r->section)
    {
    case PRESET:
      if (!label || (strcmp (label, "about") && strcmp (label, "for")))
        return wrong (r->say, r->name, r->line,
                      "[preset] has \"about\" and \"for\".");
      put (strcmp (label, "for") ? &v->about : &v->serves, text);
      return 0;
    case PROGRAMS:
      if (!label || !label[0])
        return wrong (r->say, r->name, r->line,
                      "expected \"name = command\".");
      if (program_of (r, label))
        return -1;
      dp_view_program_t *p = &v->program[r->program];
      if (p->listed)
        return wrong (r->say, r->name, r->line,
                      "there are two programs of the name \"%.60s\".", label);
      p->listed = 1;
      p->line   = r->line;
      if (!strncmp (text, "nats://", 7))
        put (&p->source, text);
      else if (text[0])
        return command (r, text);
      return 0;
    case PROGRAM:
      if (label && !strcmp (label, "run"))
        return command (r, text);
      else if (label && !strcmp (label, "source"))
        put (&v->program[r->program].source, text);
      else if (label && !strcmp (label, "layout"))
        put (&v->program[r->program].layout, text);
      else
        return wrong (r->say, r->name, r->line,
                      "[program <name>] has \"run\", \"source\" and "
                      "\"layout\".");
      return 0;
    case COLORS:
      if (!label || !label[0])
        return wrong (r->say, r->name, r->line,
                      "expected \"name = value color, other color\".");
      return colors (r, label, text);
    case LIST:
      if (!label)
        return wrong (r->say, r->name, r->line,
                      "a column has a heading: \"Doppler Hz = {doppler}\".");
      l = new_line (&v->list, r->line);
      break;
    case PANEL:
      if (v->panel[v->n_panel - 1].each && (!label || mark))
        return wrong (r->say, r->name, r->line,
                      "in a \"list of %.60s\" every line is a column: "
                      "\"Heading = {value}\".",
                      v->panel[v->n_panel - 1].each);
      l = new_line (&v->panel[v->n_panel - 1], r->line);
      break;
    case SCREEN:
      if (label && !mark && !strcmp (label, "layout"))
        {
          put (&v->layout, text);
          return 0;
        }
      if (mark == '!')
        l = new_line (&v->warning, r->line);
      else if (label && !strcmp (label, "title"))
        {
          free_line (&v->title);
          memset (&v->title, 0, sizeof v->title);
          l       = &v->title;
          l->line = r->line;
        }
      else if (label
               && (!strcmp (label, "progress") || !strcmp (label, "behind")))
        l = new_line (&v->bottom, r->line);
      else
        return wrong (r->say, r->name, r->line,
                      "[screen] has \"title\", \"progress\", \"behind\", "
                      "\"layout\" and warnings, which start with a !.");
      break;
    default:
      return wrong (r->say, r->name, r->line,
                    "this stands before the first \"[panel]\".");
    }
  l->mark = mark;
  if (label)
    l->label = copy (label, strlen (label));
  return pieces (l, text, r->name, r->say);
}

/* One line of the file, `n` bytes. */
static int
one_line (reader_t *r, const char *in, size_t n)
{
  while (n && (in[n - 1] == '\r' || in[n - 1] == ' ' || in[n - 1] == '\t'))
    n--;
  while (n && (*in == ' ' || *in == '\t'))
    {
      in++;
      n--;
    }
  if (!n || *in == '#')
    return 0;
  if (*in == '[')
    return in[n - 1] == ']' ? section (r, in + 1, n - 2)
                            : wrong (r->say, r->name, r->line, "%s", EXPECTED);
  char mark = 0;
  if (n > 1 && (*in == '?' || *in == '!') && (in[1] == ' ' || in[1] == '\t'))
    {
      mark = *in;
      in += 2;
      n -= 2;
    }
  /* The first = that is not behind a brace ends the label. */
  const char *is    = (const char *)memchr (in, '=', n);
  const char *brace = (const char *)memchr (in, '{', n);
  if (is && brace && brace < is)
    is = NULL;
  if (!is && !brace)
    return wrong (r->say, r->name, r->line, "%s", EXPECTED);
  char *label = is ? trimmed (in, (size_t)(is - in)) : NULL;
  char *text
      = is ? trimmed (is + 1, (size_t)(in + n - is) - 1u) : trimmed (in, n);
  const int rc = entry (r, mark, label, text);
  free (label);
  free (text);
  return rc;
}

/* ── the file ─────────────────────────────────────────────────────────── */

void
dp__view_free (dp_view_t *v)
{
  if (!v)
    return;
  free (v->name);
  free (v->about);
  free (v->serves);
  free (v->layout);
  free_line (&v->title);
  free_panel (&v->bottom);
  free_panel (&v->warning);
  free_panel (&v->list);
  for (size_t k = 0; k < v->n_panel; k++)
    free_panel (&v->panel[k]);
  free (v->panel);
  for (size_t k = 0; k < v->n_rule; k++)
    {
      free (v->rule[k].name);
      free (v->rule[k].is);
    }
  free (v->rule);
  for (size_t k = 0; k < v->n_program; k++)
    {
      free (v->program[k].name);
      free (v->program[k].run);
      free (v->program[k].source);
      free (v->program[k].layout);
    }
  free (v->program);
  free (v);
}

dp_view_t *
dp__view_parse (const char *text, const char *name, char *say)
{
  dp_view_t *v = (dp_view_t *)dp_xcalloc (1, sizeof *v);
  reader_t   r = { .v = v, .name = name, .say = say, .section = NOWHERE };
  int        layout_line = 0;
  v->name                = copy (name, strlen (name));
  if (!strncmp (text, "\xef\xbb\xbf", 3))
    text += 3; /* an editor on Windows may put that first */
  while (*text)
    {
      const size_t n = strcspn (text, "\n");
      r.line++;
      if (one_line (&r, text, n) != 0)
        {
          dp__view_free (v);
          return NULL;
        }
      if (v->layout && !layout_line)
        layout_line = r.line;
      text += n + (text[n] == '\n');
    }
  if (v->layout
      && (v->n_panel || v->list.n || v->title.n || v->bottom.n
          || v->warning.n))
    {
      (void)wrong (say, name, layout_line,
                   "a file with \"layout\" has no panels of its own. Print "
                   "the preset and change it.");
      dp__view_free (v);
      return NULL;
    }
  for (size_t k = 0; k < v->n_panel; k++)
    if (v->panel[k].each && !v->panel[k].n)
      {
        (void)wrong (say, name, v->panel[k].line_of,
                     "a \"list of %.60s\" needs its columns: "
                     "\"Heading = {value}\".",
                     v->panel[k].each);
        dp__view_free (v);
        return NULL;
      }
  for (size_t k = 0; k < v->n_program; k++)
    {
      const dp_view_program_t *p = &v->program[k];
      if (p->listed || p->run || p->source)
        continue;
      (void)wrong (say, name, p->line,
                   "there is no program \"%.60s\" in [programs]. Correct the "
                   "name, or give it a \"run\" or a \"source\" here.",
                   p->name);
      dp__view_free (v);
      return NULL;
    }
  return v;
}

const char *
dp__view_preset_name (size_t k)
{
  size_t n = 0;
  while (dp__view_presets[n].name)
    n++;
  return k < n ? dp__view_presets[k].name : NULL;
}

const char *
dp__view_preset (const char *name)
{
  for (const preset_t *p = dp__view_presets; p->name; p++)
    if (!strcmp (p->name, name))
      return p->text;
  return NULL;
}

/* A file whole, or NULL. */
static char *
file_text (const char *path)
{
  FILE *f = fopen (path, "rb");
  if (!f)
    return NULL;
  char  *text = NULL;
  size_t n    = 0, got;
  do
    {
      text = (char *)dp_xrealloc (text, n + 4097u);
      got  = fread (text + n, 1, 4096, f);
      n += got;
    }
  while (got);
  text[n]      = 0;
  const int ok = !ferror (f);
  fclose (f);
  if (!ok)
    {
      free (text);
      return NULL;
    }
  return text;
}

static dp_view_t *
load_one (const char *where, char *say)
{
  if (!strncmp (where, "preset:", 7))
    {
      const char *text = dp__view_preset (where + 7);
      if (text)
        return dp__view_parse (text, where, say);
      int k = snprintf (say, DP_VIEW_SAY,
                        "there is no preset \"%.60s\". There are:", where + 7);
      for (const preset_t *p = dp__view_presets;
           p->name && k > 0 && k < DP_VIEW_SAY; p++)
        k += snprintf (say + k, (size_t)(DP_VIEW_SAY - k), " %s%s", p->name,
                       p[1].name ? "," : ".");
      return NULL;
    }
  char *text = file_text (where);
  if (!text)
    {
      snprintf (say, DP_VIEW_SAY,
                "there is no %.300s. Give a screen file, or none to see "
                "every value.",
                where);
      return NULL;
    }
  dp_view_t *v = dp__view_parse (text, where, say);
  free (text);
  return v;
}

/* The path `to` as the file `from` means it: beside itself. */
static char *
beside (const char *from, const char *to)
{
  size_t dir = 0;
  for (size_t k = 0; from[k]; k++)
    if (from[k] == '/'
#ifdef _WIN32
        || from[k] == '\\' || from[k] == ':'
#endif
    )
      dir = k + 1;
  const int whole = to[0] == '/'
#ifdef _WIN32
                    || to[0] == '\\' || (to[0] && to[1] == ':')
#endif
                    || !strncmp (to, "preset:", 7);
  if (whole)
    dir = 0;
  char *path = (char *)dp_xmalloc (dir + strlen (to) + 1u);
  memcpy (path, from, dir);
  strcpy (path + dir, to);
  return path;
}

/* Whether a `source` is a path, and not a name or a server. */
static int
is_path (const char *source)
{
  return strncmp (source, "nats://", 7)
         && strpbrk (source,
#ifdef _WIN32
                     "\\:"
#endif
                     "/");
}

dp_view_t *
dp__view_load (const char *where, char *say)
{
  if (!where || !*where)
    return dp__view_parse ("", "", say);
  dp_view_t *v = load_one (where, say);
  /* A program's paths are as the file means them, too. */
  for (size_t k = 0; v && k < v->n_program; k++)
    {
      dp_view_program_t *p    = &v->program[k];
      char             **at[] = { &p->layout, &p->source };
      for (int i = 0; i < 2; i++)
        if (*at[i] && (i == 0 || is_path (*at[i])))
          {
            char *path = beside (where, *at[i]);
            free (*at[i]);
            *at[i] = path;
          }
    }
  if (!v || !v->layout)
    return v;
  char      *path  = beside (where, v->layout);
  dp_view_t *other = load_one (path, say);
  free (path);
  if (other && other->layout)
    {
      snprintf (say, DP_VIEW_SAY,
                "%.200s names %.200s as its layout, and that names another. "
                "Name that one.",
                where, v->layout);
      dp__view_free (other);
      other = NULL;
    }
  if (other)
    {
      /* The programs are the first one's. What the other has to run isn't. */
      dp_view_program_t *p = other->program;
      const size_t       n = other->n_program;
      other->program       = v->program;
      other->n_program     = v->n_program;
      v->program           = p;
      v->n_program         = n;
    }
  dp__view_free (v);
  return other;
}
