/**
 * @file console_core.c
 * @brief A screen inside a program: its thread, the stop it asks for, and
 *        the program's own output, kept until the terminal is given back.
 */
#include "doppler/console/console_core.h"
#include "console_private.h"

#include "doppler/clib_common.h"
#include "doppler/dp_interrupt.h"
#include "doppler/dp_thread.h"
#include "doppler/stream/stream.h"
#include "doppler/timing/timing_core.h"
#include <fcntl.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define close _close
#define read _read
#define write _write
#define getpid _getpid
#define OPEN_NEW(path)                                                        \
  _open (path, _O_RDWR | _O_CREAT | _O_EXCL | _O_APPEND | _O_TEXT,            \
         _S_IREAD | _S_IWRITE)
#define EXTRA_SIGNAL SIGBREAK
/* Its runtime takes "by line" for "when full". */
#define BY_LINE _IONBF
#else
#define OPEN_NEW(path)                                                        \
  open (path, O_RDWR | O_CREAT | O_EXCL | O_APPEND | O_CLOEXEC, 0600)
#define EXTRA_SIGNAL SIGHUP
#define BY_LINE _IOLBF
#endif

/** How soon a key does something, and a terminal is sent the rest. */
#define TICK_US 20000u
/** And how soon what is shown is new. */
#define DRAW_NS 200000000u
/** dp_console_stop()'s limit. */
#define STOP_NS 1000000000u

/* ── what the program prints meanwhile ────────────────────────────────── */

typedef struct
{
  int   file;   /* -1 when nothing is kept */
  int   was[2]; /* stdout and stderr as they were, or -1 */
  char *path;   /* NULL for a file without a name */
} kept_t;

static int
to_terminal (int fd)
{
#ifdef _WIN32
  /* _isatty() says yes to NUL as well. */
  DWORD mode;
  return GetConsoleMode ((HANDLE)_get_osfhandle (fd), &mode) != 0;
#else
  return isatty (fd);
#endif
}

/* Returns 0, or -1 when no file could be made. */
static int
keep (kept_t *k, const char *name)
{
  *k = (kept_t){ .file = -1, .was = { -1, -1 } };
  if (!to_terminal (1) && !to_terminal (2))
    return 0;
  char path[200];
  snprintf (path, sizeof path, "%.150s-%ld.log", name, (long)getpid ());
  k->file = OPEN_NEW (path);
  if (k->file >= 0)
    {
      k->path = (char *)dp_xmalloc (strlen (path) + 1u);
      strcpy (k->path, path);
    }
  else
    {
      FILE *f = tmpfile ();
      k->file = f ? dup (fileno (f)) : -1;
      if (f)
        fclose (f);
    }
  if (k->file < 0)
    return -1;
  for (int s = 0; s < 2; s++)
    if (to_terminal (s + 1))
      {
        k->was[s] = dup (s + 1);
        if (k->was[s] >= 0)
          dup2 (k->file, s + 1);
      }
  /* A stream that first meets a file would hold everything back, and a crash
     would lose it. As on a terminal, a line goes out when it ends. */
  if (k->was[0] >= 0)
    setvbuf (stdout, NULL, BY_LINE, 0);
  return 0;
}

static int
kept_some (const kept_t *k)
{
  struct stat s;
  return k->file >= 0 && !fstat (k->file, &s) && s.st_size > 0;
}

/* Everything goes to the terminal again; what was kept too, with `print`. */
static void
give_back (kept_t *k, int print)
{
  if (k->file < 0)
    return;
  fflush (stdout);
  fflush (stderr);
  for (int s = 0; s < 2; s++)
    if (k->was[s] >= 0)
      {
        dup2 (k->was[s], s + 1);
        close (k->was[s]);
      }
  int whole = 1;
  if (print && kept_some (k))
    {
      char      text[4096];
      const int to = k->was[0] >= 0 ? 1 : 2;
      int       n;
      whole = lseek (k->file, 0, SEEK_SET) == 0;
      while (whole && (n = (int)read (k->file, text, sizeof text)) != 0)
        for (int at = 0; whole && at < n;)
          {
            const int some = (int)write (to, text + at, (unsigned)(n - at));
            if (some > 0)
              at += some;
            else
              whole = some < 0 && errno == EINTR;
          }
      whole = whole && n == 0;
    }
  const int keep_it = !whole || (!print && kept_some (k));
  close (k->file);
  if (k->path && !keep_it)
    remove (k->path);
  free (k->path);
}

/* ── the thread ───────────────────────────────────────────────────────── */

struct dp_console
{
  const dp_live_t *live; /* read with `lock` held, and not after `left` */
  dp_view_t       *view;
  dp_term_t       *term;
  kept_t           kept;
  char             file[200]; /* its name, for the thread */
  dp_thread_t      thread;
  dp_mutex_t       lock;
  dp_cond_t        wake;
  int              stop;  /* asked to end */
  int              done;  /* has ended */
  int              left;  /* nobody waits for it: it frees everything */
  unsigned         asked; /* SIGTERMs that came before the screen */
  long             process;
};

/* The one that is shown, for exit(). */
static _Atomic (dp_console_t *) shown_now;

static void
free_console (dp_console_t *c)
{
  dp__view_free (c->view);
  dp_cond_destroy (&c->wake);
  dp_mutex_destroy (&c->lock);
  free (c);
}

/** What the drawing thread has to itself. */
typedef struct
{
  dp_view_news_t news;
  dp_view_hand_t hand;
  char           keys[200];
  char          *text; /* room for a message */
  dp_view_grid_t grid;
} drawn_t;

int
dp__view_news (const dp_live_t *live, char *text, dp_view_news_t *news)
{
  dp_header_t  h;
  const size_t n = dp_live_read (live, text, DP_LIVE_MAX_BYTES);
  if (n <= sizeof h)
    return 0;
  memcpy (&h, text, sizeof h);
  const double made_s = (double)h.timestamp_ns * 1e-9;
  if (news->message && h.sequence == news->sequence && made_s == news->made_s)
    return 0;
  cJSON *m = cJSON_ParseWithLength (text + sizeof h, n - sizeof h);
  if (!m)
    return 0;
  cJSON_Delete (news->message);
  *news = (dp_view_news_t){ m, made_s, h.sequence };
  return 1;
}

int
dp__view_key (dp_view_hand_t *hand, int key)
{
  if (key == DP_TERM_UP && hand->chosen)
    hand->chosen--;
  else if (key == DP_TERM_DOWN)
    hand->chosen++;
  else if (key == DP_TERM_ENTER)
    hand->alone = !hand->alone;
  else if (key == DP_TERM_LEFT && hand->right)
    hand->right--;
  else if (key == DP_TERM_RIGHT)
    hand->right++;
  return key >= DP_TERM_UP && key <= DP_TERM_RIGHT;
}

/* 1 when a key changed something. */
static int
keys (dp_term_t *t, drawn_t *d)
{
  int k, any = 0;
  while ((k = dp__term_key (t)))
    {
      any = 1;
      if (k == 'q' || k == 'Q')
        dp_interrupt ();
      if (dp__view_key (&d->hand, k))
        break;
    }
  return any;
}

static void
draw (const dp_console_t *c, drawn_t *d, size_t rows, size_t cols)
{
  const dp_view_source_t from
      = { .view    = c->view,
          .message = d->news.message,
          .age_s   = (double)dp_real_ns () * 1e-9 - d->news.made_s };
  const int many = dp__view_rows (&from, 1, 0, NULL) > 1;
  const int some = kept_some (&c->kept);
  snprintf (d->keys, sizeof d->keys, "%s%.150s%s%s%s", some ? "printed: " : "",
            some ? c->file : "", some ? "  " : "",
            !many           ? ""
            : d->hand.alone ? "\xe2\x8f\x8e list  "
                            : "\xe2\x86\x91\xe2\x86\x93 select  "
                              "\xe2\x8f\x8e alone  ",
            dp_interrupted () ? "stopping" : "q quit");
  d->hand.keys = d->keys;
  dp__view_draw (c->view, &from, 1, &d->hand, rows, cols, &d->grid);
}

#ifndef _WIN32
/* A program that doesn't look at the stop flag has to end all the same: the
   second SIGTERM does what the first would have done without a console. SIGHUP
   has no such rule, because one closed terminal may send it twice: a shell
   passes its own on, and another comes when the shell ends. With `lock` held.
   Windows needs none of it: it ends such a program by itself. */
static int
not_listening (dp_console_t *c)
{
  const unsigned now = dp_interrupt_signals (SIGTERM);
  if (now < c->asked || now - c->asked < 2u)
    return 0;
  const int back = dp__term_close (c->term, 0.5);
  c->term        = NULL;
  give_back (&c->kept, back == 0);
  c->kept.file = -1;
  dp_restore_signal (SIGTERM);
  kill (getpid (), SIGTERM);
  return 1;
}
#else
#define not_listening(c) 0
#endif

DP_THREAD_FN (show, arg)
{
  dp_console_t *c    = (dp_console_t *)arg;
  drawn_t       d    = { .text = (char *)dp_xmalloc (DP_LIVE_MAX_BYTES) };
  uint64_t      next = 0;
  dp_mutex_lock (&c->lock);
  while (!c->stop)
    {
      const int due = dp_mono_ns () >= next;
      if (due)
        /* With `lock` held: dp_console_stop() may have to leave this thread
           behind, and `live` ends soon after. */
        (void)dp__view_news (c->live, d.text, &d.news);
      dp_mutex_unlock (&c->lock);
      size_t rows, cols;
      dp__term_size (c->term, &rows, &cols);
      if (keys (c->term, &d) || due || rows != d.grid.rows
          || cols != d.grid.cols)
        {
          draw (c, &d, rows, cols);
          next = due ? dp_mono_ns () + DRAW_NS : next;
        }
      dp__term_show (c->term, &d.grid);
      dp_mutex_lock (&c->lock);
      if (!c->stop && not_listening (c))
        break;
      if (!c->stop)
        (void)dp_cond_wait_for (&c->wake, &c->lock, TICK_US);
    }
  cJSON_Delete (d.news.message);
  free (d.text);
  free (d.grid.cell);
  c->done        = 1;
  const int left = c->left;
  dp_cond_signal (&c->wake);
  dp_mutex_unlock (&c->lock);
  if (left)
    {
      (void)dp__term_close (c->term, 0.0);
      free_console (c);
    }
  DP_THREAD_RETURN;
}

/* ── the calls ────────────────────────────────────────────────────────── */

static void
at_exit (void)
{
  dp_console_t *c = atomic_load (&shown_now);
  /* Not in a child process that fork() made: the screen is its parent's. */
  if (c && c->process == (long)getpid ())
    dp_console_stop (c);
}

/* "ccsds415" of "preset:ccsds415" and of "screens/ccsds415.view". */
static void
name_of (const char *screen, char *out, size_t n)
{
  const char *from = screen ? screen : "console";
  for (const char *c = from; *c; c++)
    if (*c == '/' || *c == '\\' || *c == ':')
      from = c + 1;
  const char  *dot = strrchr (from, '.');
  const size_t len = dot && dot > from ? (size_t)(dot - from) : strlen (from);
  snprintf (out, n, "%.*s", (int)(len < n ? len : n - 1u), from);
}

static int
start_thread (dp_console_t *c)
{
#ifdef _WIN32
  return dp_thread_create (&c->thread, show, c);
#else
  /* Signals are for the program's own threads, which may wait in a call that
     one has to end. */
  sigset_t all, was;
  sigfillset (&all);
  pthread_sigmask (SIG_SETMASK, &all, &was);
  const int bad = dp_thread_create (&c->thread, show, c);
  pthread_sigmask (SIG_SETMASK, &was, NULL);
  return bad;
#endif
}

dp_console_t *
dp_console_start (const dp_live_t *live, const char *screen, const char **why)
{
  static char       say[DP_VIEW_SAY];
  static atomic_int at_exit_is_set;
  char              name[100];
  if (atomic_load (&shown_now))
    {
      snprintf (say, sizeof say, "this program shows a screen already.");
      if (why)
        *why = say;
      return NULL;
    }
  dp_console_t *c = (dp_console_t *)dp_xcalloc (1, sizeof *c);
  dp_mutex_init (&c->lock);
  dp_cond_init (&c->wake);
  c->live    = live;
  c->process = (long)getpid ();
  c->view    = dp__view_load (screen, say);
  /* What it has printed so far belongs on its own screen. */
  fflush (stdout);
  fflush (stderr);
  c->term = c->view ? dp__term_open (NULL, say) : NULL;
  if (!c->term)
    goto fail;
  name_of (screen, name, sizeof name);
  if (keep (&c->kept, name))
    {
      snprintf (say, sizeof say,
                "there is no place for what this program prints: %s.",
                strerror (errno));
      goto fail;
    }
  snprintf (c->file, sizeof c->file, "%s",
            c->kept.path ? c->kept.path : "a file");
  static const int ON[] = { SIGINT, SIGTERM, EXTRA_SIGNAL };
  for (size_t k = 0; k < sizeof ON / sizeof *ON; k++)
    if (dp_interrupt_on_signal (ON[k]) != DP_OK)
      {
        snprintf (say, sizeof say,
                  "Ctrl+C can't be made to stop this program: it has used "
                  "all places for its signals.");
        goto fail;
      }
  c->asked = dp_interrupt_signals (SIGTERM);
  if (!atomic_exchange (&at_exit_is_set, 1))
    atexit (at_exit);
  if (start_thread (c))
    {
      snprintf (say, sizeof say, "no thread can be started for the screen.");
      goto fail;
    }
  atomic_store (&shown_now, c);
  return c;
fail:
  if (why)
    *why = say;
  if (c->term)
    {
      (void)dp__term_close (c->term, 1.0);
      give_back (&c->kept, 1);
    }
  free_console (c);
  return NULL;
}

void
dp_console_wait (const dp_console_t *con)
{
  while (con && !dp_interrupt_poll (0))
    dp_thread_sleep_us (TICK_US);
}

int
dp_console_stop (dp_console_t *c)
{
  if (!c)
    return DP_OK;
  const uint64_t end = dp_mono_ns () + STOP_NS;
  atomic_store (&shown_now, NULL);
#ifdef _WIN32
  /* exit() in a program that has this as a DLL: the system is ending the
     thread, wherever it is, and ends the whole process if this waits for a
     lock that the thread has. So it only tries, until the thread is gone. */
  while (!TryAcquireSRWLockExclusive (&c->lock))
    if (WaitForSingleObject (c->thread, 1) == WAIT_OBJECT_0)
      {
        dp_mutex_init (&c->lock);
        dp_cond_init (&c->wake);
      }
#else
  dp_mutex_lock (&c->lock);
#endif
  c->stop = 1;
  dp_cond_signal (&c->wake);
  for (uint64_t now; !c->done && (now = dp_mono_ns ()) < end;)
    {
#ifdef _WIN32
      if (WaitForSingleObject (c->thread, 0) == WAIT_OBJECT_0)
        break;
#endif
      const uint64_t rest = (end - now) / 1000u + 1u;
      (void)dp_cond_wait_for (&c->wake, &c->lock,
                              rest < TICK_US ? (unsigned)rest : TICK_US);
    }
#ifdef _WIN32
  const int over = c->done || WaitForSingleObject (c->thread, 0) == 0;
#else
  const int over = c->done;
#endif
  kept_t kept              = c->kept;
  c->left                  = !over;
  const dp_thread_t thread = c->thread;
  dp_mutex_unlock (&c->lock);
  if (!over)
    {
      /* It hangs in a write, and owns what it uses. */
      (void)dp_thread_detach (thread);
      give_back (&kept, 0);
      return DP_ERR_TIMEOUT;
    }
  (void)dp_thread_join (thread);
  const uint64_t now  = dp_mono_ns ();
  const double   rest = now < end ? (double)(end - now) * 1e-9 : 0.0;
  const int      back = c->term ? dp__term_close (c->term, rest) : 0;
  free_console (c);
  give_back (&kept, back == 0);
  return back == 0 ? DP_OK : DP_ERR_TIMEOUT;
}
