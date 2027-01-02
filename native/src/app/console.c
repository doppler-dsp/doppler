/**
 * @file console.c
 * @brief doppler-console: starts and stops receiver programs, and shows the
 *        values of every receiver in them (docs/design/live-view.md).
 *
 * One thread, because Linux asks a program to end when the THREAD that
 * started it has gone. It knows no receiver: what it shows is in the screen
 * file and the messages.
 */
#include "console.h"
#include "console_child.h"
#include "console_private.h"

#include "doppler/clib_common.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_thread.h"
#include "doppler/timing/timing_core.h"
#include "doppler/version.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define TERMINAL_CLOSED SIGBREAK
#define whole_path(path) _fullpath (NULL, path, 0)
#else
#define TERMINAL_CLOSED SIGHUP
#define whole_path(path) realpath (path, NULL)
#endif

/** How soon a key does something, and a terminal is sent the rest. */
#define TICK_US 20000u
/** And how soon what is shown is new. */
#define DRAW_NS 200000000u

static const char USAGE[]
    = "usage: doppler-console [FILE] [--live PLACE] [--once]\n"
      "       doppler-console --preset NAME [--live PLACE] [--once]\n"
      "       doppler-console --presets\n"
      "       doppler-console --print-preset NAME\n"
      "\n"
      "Shows the live values of receiver programs in the terminal, and "
      "starts\n"
      "and stops those that FILE names.\n"
      "\n"
      "  FILE                 what to run, and how the screen looks; without\n"
      "                       one, every value is shown by its name\n"
      "  --preset NAME        a ready-made screen, for a program that runs\n"
      "  --live PLACE         where that program's values are: its own "
      "--live\n"
      "  --once               print the screen one time, and start nothing\n"
      "  --presets            list the ready-made screens\n"
      "  --print-preset NAME  print one, to change it\n"
      "  --version, --help\n"
      "\n"
      "Keys: s stops or starts the chosen program, x stops all, a starts "
      "all,\n"
      "the arrows choose, Enter shows one alone, q stops all and ends. While\n"
      "one doesn't end, k ends it hard.\n"
      "\n"
      "https://doppler-dsp.github.io/doppler/guide/console/\n";

/* ── one program ──────────────────────────────────────────────────────── */

typedef struct
{
  const char      *name; /* NULL for the one that no file names */
  const char      *run;  /* NULL: only watched */
  const dp_view_t *view;
  dp_view_t       *own;   /* its own screen, or NULL */
  char            *path;  /* of its program */
  char            *log;   /* the file with what it prints */
  const char      *place; /* where its values are */
  dp_live_t       *live;
  dp_view_news_t   news;
  dp_view_news_t   old; /* the one that was there before this run; no text */
  dp_child_t      *child;
  int              ran;      /* has been started at least once */
  double           asked_s;  /* when it was asked to end; 0: it wasn't */
  double           ended_s;  /* when it ended */
  int              hard;     /* was ended hard */
  int              never;    /* could not even be started */
  char             how[100]; /* how it failed, or "" */
  char             state[160];
  char            *tail;
} program_t;

typedef struct
{
  dp_view_t        *view;
  char             *folder; /* the file's */
  program_t        *program;
  size_t            n;
  dp_view_source_t *from;
  dp_view_hand_t    hand;
  dp_view_grid_t    grid;
  char              keys[300];
  char              say[DP_VIEW_SAY]; /* for the last line */
  char             *text;             /* room for a message */
  int               ending;
} screen_t;

static double
now_s (void)
{
  return (double)dp_mono_ns () * 1e-9;
}

/* The first `n` bytes of `a`, and then `b` and `c`. */
static char *
text_of (const char *a, size_t n, const char *b, const char *c)
{
  char *out = (char *)dp_xmalloc (n + strlen (b) + strlen (c) + 1u);
  memcpy (out, a, n);
  strcpy (out + n, b);
  strcat (out, c);
  return out;
}

/* The end of its log, as a text of a few lines, or "". */
static char *
last_lines (const char *log, int lines)
{
  char   text[2048];
  size_t n = 0;
  FILE  *f = fopen (log, "rb");
  if (f)
    {
      /* A file shorter than that is read from its start. */
      if (fseek (f, -(long)(sizeof text - 1u), SEEK_END))
        rewind (f);
      n = fread (text, 1, sizeof text - 1u, f);
      fclose (f);
    }
  while (n && (text[n - 1] == '\n' || text[n - 1] == '\r'))
    n--;
  text[n]   = 0;
  size_t at = n;
  while (at && (text[at - 1] != '\n' || --lines > 0))
    at--;
  char *out = (char *)dp_xmalloc (n - at + 1u);
  memcpy (out, text + at, n - at + 1u);
  return out;
}

static void
failed (program_t *p, const char *how)
{
  char  first[120];
  char *lines = last_lines (p->log, 3);
  snprintf (p->how, sizeof p->how, "%s", how);
  snprintf (first, sizeof first, "It %s.%s", p->how, *lines ? "\n \n" : "");
  p->tail = text_of ("", 0, first, lines);
  free (lines);
}

static void
start (const screen_t *s, program_t *p)
{
  char say[DP_CHILD_SAY];
  if (!p->run || p->child || dp_interrupted ())
    return;
  /* A new run shows nothing old: not the message that is there now. */
  (void)dp__view_news (p->live, s->text, &p->news);
  p->old         = p->news;
  p->old.message = NULL;
  cJSON_Delete (p->news.message);
  memset (&p->news, 0, sizeof p->news);
  free (p->tail);
  p->tail    = NULL;
  p->how[0]  = 0;
  p->asked_s = 0.0;
  p->hard    = 0;
  p->never   = 0;
  p->ran     = 1;
  p->child   = dp__child_start (p->path, p->run, s->folder, p->log, say);
  if (!p->child)
    {
      p->ended_s = now_s ();
      p->never   = 1;
      p->tail    = text_of ("", 0, say, "");
      snprintf (p->how, sizeof p->how, "could not be started");
    }
}

static void
ask (program_t *p)
{
  if (!p->child || p->asked_s > 0.0)
    return;
  dp__child_ask (p->child);
  p->asked_s = now_s ();
}

static void
look (const screen_t *s, program_t *p)
{
  char how[100];
  /* First whether it has ended: then its last message is there too. */
  const int over = p->child && dp__child_over (p->child, how);
  if (dp__view_news (p->live, s->text, &p->news)
      && p->news.sequence == p->old.sequence
      && p->news.made_s == p->old.made_s)
    {
      cJSON_Delete (p->news.message);
      memset (&p->news, 0, sizeof p->news);
    }
  if (!over)
    return;
  dp__child_free (p->child);
  p->child   = NULL;
  p->ended_s = now_s ();
  if (p->hard)
    snprintf (p->how, sizeof p->how, "was ended by k, without its report");
  else if (how[0])
    failed (p, how);
}

/* ── the screen ───────────────────────────────────────────────────────── */

/* The one that has been asked for the longest and runs on, or NULL. */
static program_t *
awaited (const screen_t *s)
{
  program_t *p = NULL;
  for (size_t k = 0; k < s->n; k++)
    if (s->program[k].child && s->program[k].asked_s > 0.0
        && (!p || s->program[k].asked_s < p->asked_s))
      p = &s->program[k];
  return p;
}

/* 1 and a sentence for a message in a form of a later release. */
static int
too_new (const cJSON *message, char *say)
{
  const cJSON *form = cJSON_GetObjectItemCaseSensitive (message, "form");
  const cJSON *by   = cJSON_GetObjectItemCaseSensitive (message, "version");
  if (!cJSON_IsNumber (form) || form->valuedouble <= DP_LIVE_FORM)
    return 0;
  snprintf (say, DP_VIEW_SAY,
            "this receiver is from doppler %.40s, and doppler-console %s "
            "can't read its values. Install the same version of both.",
            cJSON_IsString (by) ? by->valuestring : "?", DP_DOPPLER_VERSION);
  return 1;
}

/* What each program is, for dp__view_draw(). */
static void
sources (screen_t *s)
{
  s->hand.say = NULL;
  for (size_t k = 0; k < s->n; k++)
    {
      program_t *p = &s->program[k];
      s->from[k]   = (dp_view_source_t){ .name    = s->n > 1 ? p->name : NULL,
                                         .view    = p->view,
                                         .message = p->news.message,
                                         .age_s   = (double)dp_real_ns () * 1e-9
                                                    - p->news.made_s,
                                         .place   = p->place,
                                         .log     = p->log,
                                         .tail    = p->tail };
      if (p->child && p->asked_s > 0.0)
        snprintf (p->state, sizeof p->state, "Stopping");
      else if (p->run && p->ran && !p->child)
        {
          char ago[64];
          dp__view_ago (now_s () - p->ended_s, ago, sizeof ago);
          snprintf (p->state, sizeof p->state, "%s %s",
                    p->hard     ? "Ended hard"
                    : p->how[0] ? "Failed"
                                : "Ended",
                    ago);
        }
      else
        p->state[0] = 0;
      if (p->state[0])
        s->from[k].state = p->state;
      if (too_new (p->news.message, s->say))
        {
          s->hand.say        = s->say;
          s->from[k].message = NULL;
        }
    }
}

static void
draw (screen_t *s, size_t rows, size_t cols)
{
  size_t    whose;
  const int stops = dp_interrupted () != 0;
  sources (s);
  const size_t     all = dp__view_rows (s->from, s->n, s->hand.chosen, &whose);
  const program_t *p   = &s->program[whose];
  char             key[80];
  key[0] = 0;
  if (p->run && !stops && !(p->child && p->asked_s > 0.0))
    snprintf (key, sizeof key, "s %s%s%.20s  ", p->child ? "stop" : "start",
              all > 1 ? " " : "", all > 1 ? p->name : "");
  snprintf (s->keys, sizeof s->keys, "%s%s%s",
            all < 2         ? ""
            : s->hand.alone ? "\xe2\x8f\x8e list  "
                            : "\xe2\x86\x91\xe2\x86\x93 select  "
                              "\xe2\x8f\x8e alone  ",
            key, stops ? "stopping" : "q quit");
  s->hand.keys           = s->keys;
  const program_t *slow  = awaited (s);
  const double     since = slow ? now_s () - slow->asked_s : 0.0;
  if (since >= 1.0)
    {
      snprintf (s->say, sizeof s->say,
                "Waiting for %.60s to end, %.0f s. k ends it without its "
                "report.",
                slow->name, since);
      s->hand.say = s->say;
    }
  dp__view_draw (s->view, s->from, s->n, &s->hand, rows, cols, &s->grid);
}

/* 1 when a key changed something. */
static int
keys (screen_t *s, dp_term_t *t)
{
  int k, any = 0;
  while ((k = dp__term_key (t)))
    {
      size_t     whose;
      program_t *slow = awaited (s);
      any             = 1;
      if (dp__view_key (&s->hand, k))
        break; /* drawing keeps the choice in the list, and has to be next */
      if (k >= 'A' && k <= 'Z')
        k += 'a' - 'A';
      /* Anew: a message that came since, or a key before this one, has freed
         what they point to. */
      sources (s);
      (void)dp__view_rows (s->from, s->n, s->hand.chosen, &whose);
      program_t *p = &s->program[whose];
      if (k == 'q')
        dp_interrupt ();
      else if (k == 's' && p->child)
        ask (p);
      else if (k == 's')
        start (s, p);
      else if (k == 'k' && slow)
        {
          slow->hard = 1;
          dp__child_kill (slow->child);
        }
      else if (k == 'x' || k == 'a')
        for (size_t i = 0; i < s->n; i++)
          {
            if (k == 'x')
              ask (&s->program[i]);
            else
              start (s, &s->program[i]);
          }
    }
  return any;
}

static int
running (const screen_t *s)
{
  for (size_t k = 0; k < s->n; k++)
    if (s->program[k].child)
      return 1;
  return 0;
}

/* Until q, Ctrl+C, SIGTERM or a closed terminal, and until all that it has
   started have ended. */
static void
show (screen_t *s, dp_term_t *t)
{
  uint64_t next = 0;
  for (size_t k = 0; k < s->n; k++)
    start (s, &s->program[k]);
  while (!s->ending || running (s))
    {
      size_t    rows, cols;
      const int due = dp_mono_ns () >= next;
      for (size_t k = 0; due && k < s->n; k++)
        look (s, &s->program[k]);
      dp__term_size (t, &rows, &cols);
      if (keys (s, t) || due || rows != s->grid.rows || cols != s->grid.cols)
        {
          draw (s, rows, cols);
          next = due ? dp_mono_ns () + DRAW_NS : next;
        }
      (void)dp__term_show (t, &s->grid);
      if (dp_interrupted () && !s->ending)
        {
          s->ending = 1;
          next      = 0;
          for (size_t k = 0; k < s->n; k++)
            ask (&s->program[k]);
        }
      /* Nobody may be there any more who could press k. */
      if (dp_interrupt_signals (SIGTERM) > 1)
        for (size_t k = 0; k < s->n; k++)
          if (s->program[k].child && !s->program[k].hard)
            {
              s->program[k].hard = 1;
              dp__child_kill (s->program[k].child);
            }
      dp_thread_sleep_us (TICK_US);
    }
}

/* ── around it ────────────────────────────────────────────────────────── */

static int
wrong (const char *say)
{
  fprintf (stderr, "error: %s\n", say);
  return 1;
}

/* Everything that can be wrong is found here, before anything starts. */
static int
set_up (screen_t *s, const char *file, const char *place, int once, char *say)
{
  const dp_view_t *v = s->view;
  const char      *why;
  size_t           dir = 0; /* the folder of the file, with its slash */
  for (size_t k = 0; file && file[k]; k++)
    if (file[k] == '/'
#ifdef _WIN32
        || file[k] == '\\' || file[k] == ':'
#endif
    )
      dir = k + 1;
  /* Whole, because a sentence may name it. */
  char *at_file = text_of (file ? file : "", dir, dir ? "" : ".", "");
  s->folder     = whole_path (at_file);
  free (at_file);
  s->n       = v->n_program ? v->n_program : 1u;
  s->program = (program_t *)dp_xcalloc (s->n, sizeof *s->program);
  s->from    = (dp_view_source_t *)dp_xcalloc (s->n, sizeof *s->from);
  s->text    = (char *)dp_xmalloc (DP_LIVE_MAX_BYTES);
  for (size_t k = 0; k < s->n; k++)
    {
      program_t               *p  = &s->program[k];
      const dp_view_program_t *q  = v->n_program ? &v->program[k] : NULL;
      const char              *at = place;
      p->view                     = v;
      if (q)
        {
          p->name = q->name;
          p->run  = q->run && *q->run ? q->run : NULL;
          p->log  = text_of (file, dir, q->name, ".log");
          at      = q->source ? q->source : q->name;
          if (q->layout)
            {
              p->own = dp__view_load (q->layout, say);
              if (!p->own)
                return -1;
              p->view = p->own;
            }
        }
      if (p->run && !once)
        {
          char no[DP_CHILD_SAY];
          p->path = dp__child_find (p->run, s->folder, no);
          if (!p->path)
            {
              snprintf (say, DP_VIEW_SAY, "%.100s, line %d: %.380s", file,
                        q->line, no);
              return -1;
            }
        }
      p->live = dp_live_open (at, &why);
      if (!p->live)
        {
          snprintf (say, DP_VIEW_SAY, "%.500s", why);
          return -1;
        }
      p->place = dp_live_path (p->live);
      look (s, p);
      if ((!p->run || once) && too_new (p->news.message, say))
        return -1;
    }
  return 0;
}

static void
tear_down (screen_t *s)
{
  for (size_t k = 0; s->program && k < s->n; k++)
    {
      program_t *p = &s->program[k];
      dp__view_free (p->own);
      free (p->path);
      free (p->log);
      free (p->tail);
      dp_live_destroy (p->live);
      cJSON_Delete (p->news.message);
    }
  free (s->program);
  free (s->from);
  free (s->grid.cell);
  free (s->text);
  free (s->folder);
  dp__view_free (s->view);
}

/* What became of each, on the normal screen. 1 when one failed. */
static int
report (const screen_t *s)
{
  int    bad = 0;
  size_t ran = 0;
  for (size_t k = 0; k < s->n; k++)
    {
      const program_t *p = &s->program[k];
      if (!p->ran)
        continue;
      ran++;
      bad |= p->how[0] != 0;
      if (p->never)
        printf ("%s could not be started: %s\n", p->name, p->tail);
      else
        printf ("%s %s. What it printed is in %s.\n", p->name,
                p->how[0] ? p->how : "has ended", p->log);
    }
  for (size_t k = 0; ran == 1 && k < s->n; k++)
    {
      const program_t *p = &s->program[k];
      FILE            *f = p->ran && !p->never ? fopen (p->log, "r") : NULL;
      char             text[4096];
      for (size_t n; f && (n = fread (text, 1, sizeof text, f));)
        fwrite (text, 1, n, stdout);
      if (f)
        fclose (f);
    }
  return bad;
}

/* The screen as text, without its empty rows. */
static void
print (screen_t *s)
{
  for (size_t k = 0; k < s->n; k++)
    look (s, &s->program[k]);
  sources (s);
  /* As high as it has to be, for any number of values and receivers. */
  size_t rows = 50u + dp__view_rows (s->from, s->n, 0, NULL);
  do
    {
      rows *= 2u;
      dp__view_draw (s->view, s->from, s->n, &s->hand, rows, 80, &s->grid);
    }
  while (s->grid.more);
  char *line = (char *)dp_xmallocn (s->grid.cols + 1u, 4u);
#ifdef _WIN32
  const UINT was = GetConsoleOutputCP ();
  SetConsoleOutputCP (CP_UTF8);
#endif
  for (size_t k = 0; k < rows; k++)
    {
      dp__view_row (&s->grid, k, line);
      if (*line)
        printf ("%s\n", line);
    }
  fflush (stdout);
#ifdef _WIN32
  SetConsoleOutputCP (was);
#endif
  free (line);
}

static int
presets (void)
{
  char        say[DP_VIEW_SAY];
  const char *name;
  for (size_t k = 0; (name = dp__view_preset_name (k)); k++)
    {
      dp_view_t *v = dp__view_parse (dp__view_preset (name), name, say);
      printf ("%-10s %s\n", name, v && v->about ? v->about : "");
      dp__view_free (v);
    }
  return 0;
}

/* `--name VALUE` or `--name=VALUE`: 1 and the value, 0 for another word, -1
   when it is missing. */
static int
option (int argc, char *const *argv, int *k, const char *name,
        const char **value)
{
  const char  *word = argv[*k];
  const size_t n    = strlen (name);
  if (strncmp (word, name, n) || (word[n] && word[n] != '='))
    return 0;
  *value = word[n] ? word + n + 1 : *k + 1 < argc ? argv[++*k] : NULL;
  return *value && **value ? 1 : -1;
}

int
dp__console_main (int argc, char *const *argv)
{
  const char *file = NULL, *preset = NULL, *place = NULL, *one = NULL;
  int         once = 0;
  char        say[DP_VIEW_SAY];
  for (int k = 1; k < argc; k++)
    {
      const char *w = argv[k];
      int         is;
      if (!strcmp (w, "-h") || !strcmp (w, "--help"))
        {
          fputs (USAGE, stdout);
          return 0;
        }
      if (!strcmp (w, "--version"))
        {
          printf ("doppler-console %s\n", DP_DOPPLER_VERSION);
          return 0;
        }
      if (!strcmp (w, "--presets"))
        return presets ();
      if (!strcmp (w, "--once"))
        once = 1;
      else if ((is = option (argc, argv, &k, "--preset", &preset))
               || (is = option (argc, argv, &k, "--live", &place))
               || (is = option (argc, argv, &k, "--print-preset", &one)))
        {
          if (is < 0)
            {
              fprintf (stderr, "error: %s needs a value.\n", w);
              return 2;
            }
        }
      else if (w[0] == '-' || file)
        {
          fprintf (stderr,
                   "error: \"%s\" is not understood. See "
                   "doppler-console --help.\n",
                   w);
          return 2;
        }
      else
        file = w;
    }
  if (file && preset)
    {
      fprintf (stderr,
               "error: give a file or a preset, not both. A file "
               "names one as its layout: layout = preset:%s\n",
               preset);
      return 2;
    }
  char *where = text_of ("preset:", 7, one ? one : preset ? preset : "", "");
  if (one)
    {
      dp_view_t *v = dp__view_load (where, say);
      if (v)
        fputs (dp__view_preset (one), stdout);
      dp__view_free (v);
      free (where);
      return v ? 0 : wrong (say);
    }
  screen_t s = { 0 };
  s.view     = dp__view_load (preset ? where : file, say);
  free (where);
  if (!s.view)
    return wrong (say);
  if (place && s.view->n_program)
    {
      fprintf (stderr,
               "error: --live is for a screen without programs. In "
               "%s, give a program its \"source\".\n",
               file);
      tear_down (&s);
      return 2;
    }
  int rc = set_up (&s, file, place, once, say) ? wrong (say) : 0;
  if (!rc && once)
    print (&s);
  else if (!rc)
    {
      static const int ON[] = { SIGINT, SIGTERM, TERMINAL_CLOSED };
      for (size_t k = 0; k < sizeof ON / sizeof *ON; k++)
        (void)dp_interrupt_on_signal (ON[k]);
      dp_term_t *t = dp__term_open (NULL, say);
      if (t)
        {
          show (&s, t);
          (void)dp__term_close (t, 1.0);
          rc = report (&s);
        }
      else if (!strncmp (say, "this is not", 11))
        rc = wrong ("this is not a terminal. Use --once to print the screen "
                    "one time.");
      else
        rc = wrong (say);
    }
  tear_down (&s);
  return rc;
}
