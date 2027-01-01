/**
 * @file dp_live_place.c
 * @brief The file of a live view: where it is, that it is ours, and who
 *        writes to it.
 *
 * The mapping is the ring buffer's (dp__buf_alloc_file()), which has worked on
 * all three systems for long. It cuts a file of another size to nothing, so
 * two things are settled before it is called: a file that is not a live view's
 * is refused, and a new one appears complete, in one step. Without the second,
 * a viewer that starts in the same moment could cut the file under a program
 * that has it mapped, and the program would crash. It would crash too where
 * the disk has no space for a page that it writes, so the writer has all of it
 * reserved before.
 */
#include "dp_live_private.h"

#include "doppler/buffer/buffer.h"
#include "doppler/clib_common.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/file.h> /* flock */
#endif

#define PATH_MAX_LIVE 1024

/* ── what differs between the systems ─────────────────────────────────── */

#ifdef _WIN32

typedef HANDLE file_t;
#define NO_FILE INVALID_HANDLE_VALUE

static file_t
file_open (const char *path, int create)
{
  return CreateFileA (
      path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
      NULL, create ? CREATE_NEW : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
}

static void
file_close (file_t f)
{
  CloseHandle (f);
}

static int
file_absent (void)
{
  return GetLastError () == ERROR_FILE_NOT_FOUND;
}

static int
file_size (file_t f, uint64_t *bytes)
{
  LARGE_INTEGER n;
  if (GetFileType (f) != FILE_TYPE_DISK || !GetFileSizeEx (f, &n))
    return -1;
  *bytes = (uint64_t)n.QuadPart;
  return 0;
}

/* One way of both, at a place in the file: `n` bytes, or -1. */
static int
file_read (file_t f, uint64_t from, void *out, size_t n)
{
  OVERLAPPED at;
  DWORD      got = 0;
  memset (&at, 0, sizeof at);
  at.Offset = (DWORD)from;
  return ReadFile (f, out, (DWORD)n, &got, &at) && got == n ? 0 : -1;
}

static int
file_write (file_t f, uint64_t from, const void *in, size_t n)
{
  OVERLAPPED at;
  DWORD      put = 0;
  memset (&at, 0, sizeof at);
  at.Offset = (DWORD)from;
  return WriteFile (f, in, (DWORD)n, &put, &at) && put == n ? 0 : -1;
}

static int
no_room (void)
{
  const DWORD e = GetLastError ();
  return e == ERROR_DISK_FULL || e == ERROR_HANDLE_DISK_FULL
         || e == ERROR_DISK_QUOTA_EXCEEDED;
}

/* A file that grows gets its clusters here. One that is there may be sparse,
   and nothing says it in one call. */
static int
file_reserve (file_t f, int fresh)
{
  LARGE_INTEGER n;
  n.QuadPart = (LONGLONG)DP_LIVE_BLOCK_BYTES;
  if (!fresh)
    return 0;
  return SetFilePointerEx (f, n, NULL, FILE_BEGIN) && SetEndOfFile (f) ? 1
                                                                       : -1;
}

/* A lock of one byte far past the end: on Windows a locked byte can't be read
   by others, and nobody reads that one. */
static int
file_lock (file_t f, int *taken)
{
  OVERLAPPED at;
  memset (&at, 0, sizeof at);
  at.OffsetHigh = 0x100;
  if (LockFileEx (f, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1,
                  0, &at))
    return 0;
  const DWORD e = GetLastError ();
  *taken        = e == ERROR_LOCK_VIOLATION || e == ERROR_IO_PENDING;
  return -1;
}

/* Fails when `to` is there: no flag asks for a replacement. */
static int
file_name_once (const char *from, const char *to)
{
  const int ok    = MoveFileExA (from, to, 0) != 0;
  const int there = !ok
                    && (GetLastError () == ERROR_ALREADY_EXISTS
                        || GetLastError () == ERROR_FILE_EXISTS);
  if (!ok)
    DeleteFileA (from);
  return ok || there ? 0 : -1;
}

static unsigned long
process_id (void)
{
  return (unsigned long)GetCurrentProcessId ();
}

static int
make_dir (const char *path)
{
  return CreateDirectoryA (path, NULL)
                 || GetLastError () == ERROR_ALREADY_EXISTS
             ? 0
             : -1;
}

/* Inside the user's own profile, which others can't read. */
static int
own_dir (char *out, size_t n)
{
  char        base[PATH_MAX_LIVE];
  const DWORD got
      = GetEnvironmentVariableA ("LOCALAPPDATA", base, sizeof base);
  if (got == 0 || got >= sizeof base)
    return -1;
  int k = snprintf (out, n, "%s\\Temp", base);
  if (k < 0 || (size_t)k >= n || make_dir (out) != 0)
    return -1;
  k = snprintf (out, n, "%s\\Temp\\doppler", base);
  return k < 0 || (size_t)k >= n ? -1 : make_dir (out);
}

#define SEPARATOR "\\"

#else /* POSIX */

typedef int file_t;
#define NO_FILE (-1)

static file_t
file_open (const char *path, int create)
{
  /* Not blocking: to open a FIFO for both ways is undefined, and a device may
     wait. file_size() then refuses whatever is no regular file. */
  return open (
      path, O_RDWR | O_CLOEXEC | O_NONBLOCK | (create ? O_CREAT | O_EXCL : 0),
      0600);
}

static void
file_close (file_t f)
{
  close (f);
}

static int
file_absent (void)
{
  return errno == ENOENT;
}

static int
file_size (file_t f, uint64_t *bytes)
{
  struct stat st;
  if (fstat (f, &st) != 0 || !S_ISREG (st.st_mode))
    return -1;
  *bytes = (uint64_t)st.st_size;
  return 0;
}

static int
file_read (file_t f, uint64_t from, void *out, size_t n)
{
  return pread (f, out, n, (off_t)from) == (ssize_t)n ? 0 : -1;
}

static int
file_write (file_t f, uint64_t from, const void *in, size_t n)
{
  /* A file system that fills up takes a part first, and says why next. */
  for (size_t done = 0; done < n;)
    {
      const ssize_t put = pwrite (f, (const char *)in + done, n - done,
                                  (off_t)(from + done));
      if (put <= 0)
        return -1;
      done += (size_t)put;
    }
  return 0;
}

static int
no_room (void)
{
  return errno == ENOSPC || errno == EDQUOT || errno == EFBIG;
}

/* 1: every byte has its space. -1: there is none. 0: this file system, or
   this system for a file that is there, can't say. */
static int
file_reserve (file_t f, int fresh)
{
#ifdef __APPLE__
  fstore_t want = { .fst_flags   = F_ALLOCATEALL,
                    .fst_posmode = F_PEOFPOSMODE,
                    .fst_offset  = 0,
                    .fst_length  = (off_t)DP_LIVE_BLOCK_BYTES };
  if (!fresh)
    return 0;
  const int had = fcntl (f, F_PREALLOCATE, &want) == 0;
  if (!had && no_room ())
    return -1;
  return ftruncate (f, (off_t)DP_LIVE_BLOCK_BYTES) != 0 ? -1 : had;
#else
  (void)fresh;
  const int e = posix_fallocate (f, 0, (off_t)DP_LIVE_BLOCK_BYTES);
  errno       = e;
  return e == 0 ? 1 : no_room () ? -1 : 0;
#endif
}

static int
file_lock (file_t f, int *taken)
{
  if (flock (f, LOCK_EX | LOCK_NB) == 0)
    return 0;
  *taken = errno == EWOULDBLOCK;
  return -1;
}

/* A link and not a rename, which would put the new file in the place of one
   that another program has just mapped. */
static int
file_name_once (const char *from, const char *to)
{
  const int ok    = link (from, to) == 0;
  const int there = !ok && errno == EEXIST;
  unlink (from);
  return ok || there ? 0 : -1;
}

static unsigned long
process_id (void)
{
  return (unsigned long)getpid ();
}

/* A directory of this user's that nobody else can write to. In /tmp another
   user could have made one of the name first. */
static int
make_dir (const char *path)
{
  struct stat st;
  if (mkdir (path, 0700) != 0 && errno != EEXIST)
    return -1;
  return lstat (path, &st) == 0 && S_ISDIR (st.st_mode)
                 && st.st_uid == geteuid () && !(st.st_mode & 022)
             ? 0
             : -1;
}

static int
own_dir (char *out, size_t n)
{
#ifdef __APPLE__
  const char *base = getenv ("TMPDIR");
#else
  const char *base = getenv ("XDG_RUNTIME_DIR");
#endif
  const int k = base && *base ? snprintf (out, n, "%s/doppler", base)
                              : snprintf (out, n, "/tmp/doppler-%lu",
                                          (unsigned long)geteuid ());
  return k < 0 || (size_t)k >= n ? -1 : make_dir (out);
}

#define SEPARATOR "/"

#endif /* POSIX */

/* ── the place ────────────────────────────────────────────────────────── */

static int
is_path (const char *where)
{
#ifdef _WIN32
  if (strchr (where, '\\'))
    return 1;
#endif
  return strchr (where, '/') != NULL;
}

static int
is_name (const char *where)
{
  for (const char *c = where; *c; c++)
    if (!isalnum ((unsigned char)*c) && !strchr (".-_", *c))
      return 0;
  return 1;
}

/* What is at `path` now: 1 a live view's file, 0 none, -1 something else (and
   `say` has the sentence). */
static int
look (const char *path, int writer, char *say, size_t n_say)
{
  const file_t f = file_open (path, 0);
  if (f == NO_FILE)
    {
      if (file_absent ())
        return 0;
      snprintf (say, n_say, "live view: %s can't be opened.", path);
      return -1;
    }
  uint64_t  bytes = 0, head[2] = { 0, 0 };
  const int ours = file_size (f, &bytes) == 0 && bytes == DP_LIVE_BLOCK_BYTES
                   && file_read (f, 0, head, sizeof head) == 0
                   && head[0] == DP_LIVE_MARK;
  file_close (f);
  if (!ours)
    snprintf (say, n_say,
              "live view: %s is not a live view's file. Give another path.",
              path);
  /* A writer makes the file its own, so only a viewer minds. */
  else if (!writer && head[1] != DP_LIVE_LAYOUT)
    snprintf (say, n_say,
              "live view: %s was written by another release of doppler, and "
              "this one can't read it. Install the same version of both.",
              path);
  else
    return 1;
  return -1;
}

/* Give every byte of the file its space on the disk, now. A file can be long
   and have none, and a write through the mapping that finds none ends the
   program. What can't be reserved is written, with what it holds already.
   0, 1 when there is no room, or -1. */
static int
make_room (file_t f, int fresh)
{
  enum
  {
    PIECE = 65536
  };
  const int got = file_reserve (f, fresh);
  if (got)
    return got > 0 ? 0 : no_room () ? 1 : -1;
  char *piece = (char *)dp_xmalloc (PIECE);
  int   rc    = 0;
  for (uint64_t at = 0; !rc && at < DP_LIVE_BLOCK_BYTES; at += PIECE)
    {
      if (file_read (f, at, piece, PIECE) != 0)
        memset (piece, 0, PIECE); /* past the end of a new one */
      if (file_write (f, at, piece, PIECE) != 0)
        rc = no_room () ? 1 : -1;
    }
  free (piece);
  return rc;
}

/* The file, complete: marked as ours, without a message, and with all of its
   space. It is made beside its place and then named, so that what has the name
   and no mark is somebody else's. 0 also when another program was first;
   otherwise as make_room(). */
static int
make_file (const char *path)
{
  static uint32_t made; /* two threads may make one at once */
  const uint64_t  head[2] = { DP_LIVE_MARK, DP_LIVE_LAYOUT };
  char            tmp[PATH_MAX_LIVE + 64];
  snprintf (tmp, sizeof tmp, "%s.%lu.%u", path, process_id (),
            (unsigned)__atomic_add_fetch (&made, 1u, __ATOMIC_RELAXED));
  const file_t f = file_open (tmp, 1);
  if (f == NO_FILE)
    return no_room () ? 1 : -1;
  int rc = make_room (f, 1);
  if (!rc)
    rc = file_write (f, 0, head, sizeof head);
  file_close (f);
  if (rc)
    {
      remove (tmp);
      return rc;
    }
  return file_name_once (tmp, path);
}

/* What make_room() or make_file() gave, as a sentence. */
static void
say_no_file (char *say, size_t n_say, const char *path, int rc)
{
  if (rc > 0)
    snprintf (say, n_say,
              "live view: there is no room for %s, which takes 1 MiB. Make "
              "some, or give another path.",
              path);
  else
    snprintf (say, n_say, "live view: %s can't be made.", path);
}

int
dp__live_place_open (dp_live_place_t *p, const char *where, int writer,
                     char *say, size_t n_say, int *bad)
{
  char path[PATH_MAX_LIVE];
  int  k;
  memset (p, 0, sizeof *p);
  *bad = 1;
  if (!where || !*where)
    where = "default";
  if (!strncmp (where, "nats://", 7))
    {
      snprintf (say, n_say,
                "live view: this version of doppler has no NATS "
                "server way yet. Give a name or a path.");
      return -1;
    }
  if (is_path (where))
    k = snprintf (path, sizeof path, "%s", where);
  else if (!is_name (where))
    {
      snprintf (say, n_say,
                "live view: a name has letters, digits, '.', '-' "
                "and '_' only. A path has a slash in it.");
      return -1;
    }
  else
    {
      char dir[PATH_MAX_LIVE];
      *bad = 0;
      if (own_dir (dir, sizeof dir) != 0)
        {
          snprintf (say, n_say,
                    "live view: no directory of this user's own can be made "
                    "for its file. Give a path.");
          return -1;
        }
      k = snprintf (path, sizeof path, "%s" SEPARATOR "%s.live", dir, where);
    }
  if (k < 0 || (size_t)k >= sizeof path)
    {
      snprintf (say, n_say, "live view: the path is too long.");
      return -1;
    }
  *bad = 0;

  int there = look (path, writer, say, n_say);
  if (there == 0)
    {
      const int rc = make_file (path);
      if (rc != 0)
        {
          say_no_file (say, n_say, path, rc);
          return -1;
        }
      there = look (path, writer, say, n_say);
    }
  if (there <= 0)
    {
      if (there == 0)
        snprintf (say, n_say, "live view: %s was removed again.", path);
      return -1;
    }

  /* The lock ends with the program, however it ends. Where the file system
     has none, two writers can't be told apart, and that is all. */
  if (writer)
    {
      int          taken = 0;
      const file_t f     = file_open (path, 0);
      if (f != NO_FILE && file_lock (f, &taken) == 0)
        {
          p->lock   = f;
          p->locked = 1;
        }
      /* Only now, when nobody else writes to it. */
      const int rc = f != NO_FILE && !taken ? make_room (f, 0) : 0;
      if (rc != 0)
        {
          say_no_file (say, n_say, path, rc);
          if (!p->locked)
            file_close (f);
          dp__live_place_close (p);
          return -1;
        }
      if (f != NO_FILE && !p->locked)
        file_close (f);
      if (taken)
        {
          snprintf (say, n_say,
                    "live view: another program writes to %s. Give this one "
                    "its own: --live=<name>",
                    path);
          return -1;
        }
    }

  p->word = (uint64_t *)dp__buf_alloc_file (DP_LIVE_BLOCK_BYTES, &p->handle,
                                            path, NULL);
  if (!p->word)
    {
      dp__live_place_close (p);
      snprintf (say, n_say, "live view: %s can't be mapped into memory.",
                path);
      return -1;
    }
  p->mapped      = 1;
  const size_t n = strlen (path) + 1u;
  p->path        = (char *)dp_xmalloc (n);
  memcpy (p->path, path, n);
  return 0;
}

void
dp__live_place_close (dp_live_place_t *p)
{
  if (p->mapped)
    dp__buf_free (p->word, DP_LIVE_BLOCK_BYTES, p->handle);
  else
    free (p->word);
  if (p->locked)
    file_close ((file_t)p->lock);
  free (p->path);
  memset (p, 0, sizeof *p);
}
