/**
 * @file console_child.c
 * @brief Programs that doppler-console starts.
 */
#include "console_child.h"

#include "doppler/clib_common.h"
#include "doppler/dp_interrupt.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif

/* ── the command ──────────────────────────────────────────────────────── */

/* The next word of `*at`, without its quotes, or NULL at the end. */
static char *
word (const char **at)
{
  const char *in = *at;
  while (*in == ' ' || *in == '\t')
    in++;
  if (!*in)
    return NULL;
  char  *out    = (char *)dp_xmalloc (strlen (in) + 1u);
  size_t n      = 0;
  int    quoted = 0;
  for (; *in && (quoted || (*in != ' ' && *in != '\t')); in++)
    if (*in == '"')
      quoted = !quoted;
    else
      out[n++] = *in;
  out[n] = 0;
  *at    = in;
  return out;
}

/* `a` and `b` with a slash between them. */
static char *
joined (const char *a, size_t n, const char *b)
{
  char *out = (char *)dp_xmalloc (n + strlen (b) + 2u);
  memcpy (out, a, n);
  out[n] = '/';
  strcpy (out + n + 1u, b);
  return out;
}

static int
can_run (const char *path)
{
#ifdef _WIN32
  const DWORD a = GetFileAttributesA (path);
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat s;
  return !stat (path, &s) && S_ISREG (s.st_mode) && !access (path, X_OK);
#endif
}

/* As `path`, or on Windows with the .exe that nobody writes. */
static char *
found (char *path)
{
#ifdef _WIN32
  const size_t n    = strlen (path);
  const int    full = n > 4 && !_stricmp (path + n - 4, ".exe");
  if (!full)
    {
      char *more = (char *)dp_xmalloc (n + 5u);
      memcpy (more, path, n);
      strcpy (more + n, ".exe");
      free (path);
      path = more;
    }
#endif
  if (can_run (path))
    return path;
  free (path);
  return NULL;
}

char *
dp__child_find (const char *command, const char *folder, char *say)
{
  const char *at   = command;
  char       *name = word (&at);
  char       *path = NULL;
  if (!name || !*name)
    {
      snprintf (say, DP_CHILD_SAY, "there is no program in \"%.200s\".",
                command);
      free (name);
      return NULL;
    }
#ifdef _WIN32
  const char *const SLASH = "/\\:";
  const char        NEXT  = ';';
  const int         whole
      = name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':');
#else
  const char *const SLASH = "/";
  const char        NEXT  = ':';
  const int         whole = name[0] == '/';
#endif
  if (strpbrk (name, SLASH))
    {
      char *full = whole ? (char *)dp_xmalloc (strlen (name) + 1u)
                         : joined (folder, strlen (folder), name);
      if (whole)
        strcpy (full, name);
      path = found (full);
      if (!path)
        snprintf (say, DP_CHILD_SAY,
                  "there is no %.150s in %.200s. Build it, or correct the "
                  "path.",
                  name, folder);
    }
  else
    {
      for (const char *dir = getenv ("PATH"); dir && !path;)
        {
          const char  *end = strchr (dir, NEXT);
          const size_t n   = end ? (size_t)(end - dir) : strlen (dir);
          path             = n ? found (joined (dir, n, name)) : NULL;
          dir              = end ? end + 1 : NULL;
        }
      if (!path)
        snprintf (say, DP_CHILD_SAY,
                  "there is no program %.150s in PATH. Install it, or write "
                  "where it is, such as ./%.150s.",
                  name, name);
    }
  free (name);
  return path;
}

/* ── one program ──────────────────────────────────────────────────────── */

struct dp_child
{
#ifdef _WIN32
  HANDLE process;
  HANDLE job; /* it, and what it has started */
  DWORD  id;
#else
  pid_t id;
#endif
  int asked;
};

#ifdef _WIN32

static HANDLE
open_for_it (const char *path, DWORD access, DWORD how)
{
  SECURITY_ATTRIBUTES its = { sizeof its, NULL, TRUE };
  return CreateFileA (path, access,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                      &its, how, FILE_ATTRIBUTE_NORMAL, NULL);
}

static int
error (char *say, const char *what, const char *path)
{
  snprintf (say, DP_CHILD_SAY, "%s %.300s: Windows error %lu.", what, path,
            (unsigned long)GetLastError ());
  return -1;
}

dp_child_t *
dp__child_start (const char *path, const char *command, const char *folder,
                 const char *log, char *say)
{
  const char *rest = command;
  free (word (&rest));
  char *line = (char *)dp_xmalloc (strlen (path) + strlen (rest) + 3u);
  sprintf (line, "\"%s\"%s", path, rest);
  dp_child_t *c  = (dp_child_t *)dp_xcalloc (1, sizeof *c);
  HANDLE      in = open_for_it ("NUL", GENERIC_READ, OPEN_EXISTING);
  HANDLE      out
      = open_for_it (log, FILE_APPEND_DATA | SYNCHRONIZE, CREATE_ALWAYS);
  STARTUPINFOA        how = { .cb         = sizeof how,
                              .dwFlags    = STARTF_USESTDHANDLES,
                              .hStdInput  = in,
                              .hStdOutput = out,
                              .hStdError  = out };
  PROCESS_INFORMATION it  = { 0 };
  int                 bad = 0;
  /* A crash is for the log, and not for a window that waits for a click. */
  SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  c->job                                     = CreateJobObjectA (NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = { 0 };
  limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (out == INVALID_HANDLE_VALUE)
    bad = error (say, "can't write", log);
  else if (!c->job
           || !SetInformationJobObject (
               c->job, JobObjectExtendedLimitInformation, &limit, sizeof limit)
           || !CreateProcessA (path, line, NULL, NULL, TRUE,
                               CREATE_NEW_PROCESS_GROUP | CREATE_SUSPENDED,
                               NULL, folder, &how, &it))
    bad = error (say, "can't start", path);
  else if (!AssignProcessToJobObject (c->job, it.hProcess))
    {
      bad = error (say, "can't keep hold of", path);
      TerminateProcess (it.hProcess, 1);
    }
  if (it.hThread)
    {
      ResumeThread (it.hThread);
      CloseHandle (it.hThread);
    }
  CloseHandle (in);
  if (out != INVALID_HANDLE_VALUE)
    CloseHandle (out);
  free (line);
  c->process = it.hProcess;
  c->id      = it.dwProcessId;
  if (bad)
    {
      dp__child_free (c);
      return NULL;
    }
  return c;
}

void
dp__child_ask (dp_child_t *c)
{
  c->asked = 1;
  GenerateConsoleCtrlEvent (CTRL_BREAK_EVENT, c->id);
}

void
dp__child_kill (dp_child_t *c)
{
  TerminateJobObject (c->job, 1);
}

int
dp__child_over (dp_child_t *c, char *how)
{
  DWORD status;
  if (WaitForSingleObject (c->process, 0) != WAIT_OBJECT_0
      || !GetExitCodeProcess (c->process, &status))
    return 0;
  how[0] = 0;
  if (status && !(c->asked && status == (DWORD)STATUS_CONTROL_C_EXIT))
    snprintf (how, 100,
              status < 0x10000u ? "exited with %lu" : "ended by 0x%lX",
              (unsigned long)status);
  return 1;
}

void
dp__child_free (dp_child_t *c)
{
  if (!c)
    return;
  if (c->process)
    CloseHandle (c->process);
  if (c->job)
    CloseHandle (c->job);
  free (c);
}

#else

/* In the child: nothing but calls that a signal handler may make. */
static void
become (const char *path, char *const *argv, const char *folder, int in,
        int out, int tell, pid_t parent)
{
  setpgid (0, 0);
  /* Before the mask goes: a stop that comes now has to end this process, not
     to be counted by the handler it has from the console. */
  for (int s = 1; s < NSIG; s++)
    (void)dp_restore_signal (s);
#ifdef __linux__
  prctl (PR_SET_PDEATHSIG, SIGINT);
  if (getppid () != parent)
    _exit (1);
#else
  (void)parent;
#endif
  sigset_t none;
  sigemptyset (&none);
  sigprocmask (SIG_SETMASK, &none, NULL);
  if (dup2 (in, 0) >= 0 && dup2 (out, 1) >= 0 && dup2 (out, 2) >= 0
      && !chdir (folder))
    execv (path, argv);
  const int why = errno;
  (void)!write (tell, &why, sizeof why);
  _exit (127);
}

dp_child_t *
dp__child_start (const char *path, const char *command, const char *folder,
                 const char *log, char *say)
{
  int tell[2] = { -1, -1 };
  int in      = open ("/dev/null", O_RDONLY | O_CLOEXEC);
  int out
      = open (log, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
  if (in < 0 || out < 0 || pipe (tell))
    {
      snprintf (say, DP_CHILD_SAY, "can't write %.300s: %s.", log,
                strerror (errno));
      if (in >= 0)
        close (in);
      if (out >= 0)
        close (out);
      return NULL;
    }
  fcntl (tell[0], F_SETFD, FD_CLOEXEC);
  fcntl (tell[1], F_SETFD, FD_CLOEXEC);
  /* The path once more, as it is from the folder it will be in. */
  char       *real = realpath (path, NULL);
  char      **argv = NULL;
  size_t      n    = 0;
  const char *at   = command;
  do
    {
      argv    = (char **)dp_xreallocn (argv, n + 1u, sizeof *argv);
      argv[n] = word (&at);
    }
  while (argv[n++]);
  sigset_t all, was;
  sigfillset (&all);
  sigprocmask (SIG_SETMASK, &all, &was);
  const pid_t me = getpid ();
  const pid_t id = real ? fork () : -1;
  if (!id)
    become (real, argv, folder, in, out, tell[1], me);
  int why = errno;
  sigprocmask (SIG_SETMASK, &was, NULL);
  close (tell[1]);
  close (in);
  close (out);
  if (id > 0)
    {
      /* Both do it: whoever comes first, the group is there from now on. */
      setpgid (id, id);
      ssize_t got;
      do
        got = read (tell[0], &why, sizeof why);
      while (got < 0 && errno == EINTR);
      if (got <= 0)
        why = 0;
      else
        waitpid (id, NULL, 0);
    }
  close (tell[0]);
  for (size_t k = 0; k < n; k++)
    free (argv[k]);
  free (argv);
  free (real);
  if (why)
    {
      snprintf (say, DP_CHILD_SAY, "can't start %.300s: %s.", path,
                strerror (why));
      return NULL;
    }
  dp_child_t *c = (dp_child_t *)dp_xcalloc (1, sizeof *c);
  c->id         = id;
  return c;
}

void
dp__child_ask (dp_child_t *c)
{
  c->asked = 1;
  /* The whole group: a shell waits for the program that it runs, and tells it
     nothing. */
  kill (-c->id, SIGINT);
}

void
dp__child_kill (dp_child_t *c)
{
  kill (-c->id, SIGKILL);
}

int
dp__child_over (dp_child_t *c, char *how)
{
  int status;
  if (waitpid (c->id, &status, WNOHANG) != c->id)
    return 0;
  how[0] = 0;
  if (WIFEXITED (status) && WEXITSTATUS (status))
    snprintf (how, 100, "exited with %d", WEXITSTATUS (status));
  else if (WIFSIGNALED (status) && !(c->asked && WTERMSIG (status) == SIGINT))
    snprintf (how, 100, "ended by signal %d (%.60s)", WTERMSIG (status),
              strsignal (WTERMSIG (status)));
  return 1;
}

void
dp__child_free (dp_child_t *c)
{
  free (c);
}

#endif
