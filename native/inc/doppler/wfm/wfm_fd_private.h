/**
 * @file wfm_fd_private.h
 * @brief Reading a file descriptor that may be a pipe, once per platform.
 *
 * What a frame's data source (wfm_data.c) needs of its input: open it, learn
 * whether it is a file, wait for something to read, read it, and tell the end
 * from "nothing yet" and from a stop. The functions are defined here so that
 * another reader of a pipe uses the same ones. Not installed: an internal of
 * the library.
 */
#ifndef DP_WFM_FD_PRIVATE_H
#define DP_WFM_FD_PRIVATE_H

#include "doppler/dp_interrupt.h" /* the slice a wait is cut into */

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

/* The fd layer, once per platform: open, read, close, is-it-a-file, and
   "is there anything to read within the timeout". Windows has no poll(2)
   for a pipe, so availability comes from PeekNamedPipe, which works on
   anonymous pipes (stdin from a shell pipe is one); a file is always ready,
   as poll(2) says of a regular file. A console is ready at the first
   character, while its read lasts until Enter: Ctrl+C cuts that short
   (fd_read). */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
/* windows.h otherwise defines macros named min and max, and a C++ caller's
   std::min and std::max no longer compile. */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#define DP__STDIN_FD 0
static inline int
dp__fd_open (const char *path)
{
  return _open (path, _O_RDONLY | _O_BINARY);
}
static inline long long
dp__fd_read (int fd, void *b, size_t n)
{
  return _read (fd, b, (unsigned)n);
}
/* Whether a stop is why a read ended with nothing. A console's does at
   Ctrl+C, as it does at the end of the data (Ctrl+Z), and the stop is
   recorded on a thread of its own a moment later. A caller that took it for
   the end and finished first would be ended by the system. */
static inline int
dp__fd_stopped (int fd, long long got, int (*stop) (void))
{
  DWORD mode;
  if (got > 0 || !stop || !GetConsoleMode ((HANDLE)_get_osfhandle (fd), &mode))
    return 0;
  for (int i = 0; i < 100 && !stop (); i++)
    Sleep (10);
  return stop ();
}
static inline void
dp__fd_close (int fd)
{
  (void)_close (fd);
}
static inline int
dp__fd_stat (int fd, int *regular, unsigned long long *bytes)
{
  struct _stat64 sb;
  if (_fstat64 (fd, &sb) != 0)
    return -1;
  *regular = (sb.st_mode & _S_IFMT) == _S_IFREG;
  *bytes   = (unsigned long long)sb.st_size;
  (void)_setmode (fd, _O_BINARY); /* bytes, not text: no CRLF, no ^Z as end
                                     of file, and stdin may be a file */
  return 0;
}
/* Move a regular file's read position to @p off octets from its start, 0
   or -1, and say where it is now. Only a regular file is ever moved: a
   restore re-reads its prefix (dp_wfm_data_set_state). */
static inline int
dp__fd_seek (int fd, long long off)
{
  return _lseeki64 (fd, off, SEEK_SET) < 0 ? -1 : 0;
}
static inline long long
dp__fd_tell (int fd)
{
  return _lseeki64 (fd, 0, SEEK_CUR);
}
/* End a regular file, open for writing, at @p bytes: 0 or -1. */
static inline int
dp__fd_cut (int fd, long long bytes)
{
  return _chsize_s (fd, bytes) == 0 ? 0 : -1;
}
/* dp__fd_wait() for a console: whether a character has been typed. Shift, Ctrl,
   a key let go and the mouse are input too, and a read they started would
   last until Enter, so they are taken out. */
static inline int
dp__fd_console_wait (HANDLE h, int timeout_ms)
{
  const ULONGLONG end = GetTickCount64 () + (ULONGLONG)timeout_ms;
  for (;;)
    {
      const ULONGLONG now  = GetTickCount64 ();
      const DWORD     left = now < end ? (DWORD)(end - now) : 0u;
      INPUT_RECORD    in;
      DWORD           n;
      if (WaitForSingleObject (h, left) != WAIT_OBJECT_0)
        return 0;
      if (!PeekConsoleInputW (h, &in, 1, &n))
        return 1; /* the read reports the error */
      const KEY_EVENT_RECORD *k = &in.Event.KeyEvent;
      if (n && in.EventType == KEY_EVENT && k->uChar.UnicodeChar
          && (k->bKeyDown || k->wVirtualKeyCode == VK_MENU))
        return 1;
      if (n)
        (void)ReadConsoleInputW (h, &in, 1, &n);
    }
}
/* Whether more of a typed line is waiting after @p last, which nothing but
   a read can see. */
static inline int
dp__fd_has_rest (int fd, uint8_t last)
{
  DWORD mode;
  return last != '\n' && GetConsoleMode ((HANDLE)_get_osfhandle (fd), &mode)
         && (mode & ENABLE_LINE_INPUT);
}
/* PeekNamedPipe() sees the end: dp__fd_wait(). */
static inline int
dp__fd_ask_end (int fd, void *b, size_t n, long long *got)
{
  (void)fd;
  (void)b;
  (void)n;
  (void)got;
  return 0;
}
static inline int
dp__fd_wait (int fd, int timeout_ms)
{
  HANDLE h = (HANDLE)_get_osfhandle (fd);
  DWORD  mode;
  if (GetConsoleMode (h, &mode))
    return dp__fd_console_wait (h, timeout_ms);
  if (GetFileType (h) != FILE_TYPE_PIPE)
    return 1;
  for (int waited = 0;; waited++)
    {
      DWORD avail = 0;
      if (!PeekNamedPipe (h, NULL, 0, NULL, &avail, NULL))
        return 1; /* broken: the read reports the end */
      if (avail)
        return 1;
      if (waited >= timeout_ms)
        return 0;
      Sleep (1);
    }
}
#else
#include <poll.h>
#include <unistd.h>
/** The descriptor of standard input. */
#define DP__STDIN_FD STDIN_FILENO
static inline int
dp__fd_open (const char *path)
{
  /* Without O_NONBLOCK a FIFO's open waits, unstoppably, for its writer.
     The reads wait instead: poll() says nothing until a writer has come. */
  const int fd = open (path, O_RDONLY | O_NONBLOCK);
  if (fd >= 0)
    (void)fcntl (fd, F_SETFL, fcntl (fd, F_GETFL) & ~O_NONBLOCK);
  return fd;
}
static inline long long
dp__fd_read (int fd, void *b, size_t n)
{
  return (long long)read (fd, b, n);
}
static inline int
dp__fd_stopped (int fd, long long got, int (*stop) (void))
{
  (void)fd;
  return got < 0 && errno == EINTR && stop && stop ();
}
static inline void
dp__fd_close (int fd)
{
  (void)close (fd);
}
static inline int
dp__fd_stat (int fd, int *regular, unsigned long long *bytes)
{
  struct stat sb;
  if (fstat (fd, &sb) != 0)
    return -1;
  if (S_ISDIR (sb.st_mode))
    {
      errno = EISDIR; /* it opens, and every read of it fails */
      return -1;
    }
  *regular = S_ISREG (sb.st_mode);
  *bytes   = (unsigned long long)sb.st_size;
  return 0;
}
static inline int
dp__fd_seek (int fd, long long off)
{
  return lseek (fd, (off_t)off, SEEK_SET) < 0 ? -1 : 0;
}
static inline long long
dp__fd_tell (int fd)
{
  return (long long)lseek (fd, 0, SEEK_CUR);
}
static inline int
dp__fd_cut (int fd, long long bytes)
{
  return ftruncate (fd, (off_t)bytes) == 0 ? 0 : -1;
}
static inline int
dp__fd_wait (int fd, int timeout_ms)
{
  for (;;)
    {
      struct pollfd p = { .fd = fd, .events = POLLIN };
      const int     r = poll (&p, 1, timeout_ms);
      if (r < 0 && errno == EINTR)
        continue;
      return r < 0 ? -1 : r > 0;
    }
}
static inline int
dp__fd_has_rest (int fd, uint8_t last)
{
  (void)fd;
  (void)last;
  return 0; /* poll() sees it */
}
/* macOS: poll() never says that a FIFO's last writer has gone, and only a
   read() does. So where a wait brought nothing, read without waiting: 1 when
   that has an answer, which is @p got. It is the end of a FIFO that data has
   come from, and before that only "no writer yet", so the caller asks once
   data has come. */
static inline int
dp__fd_ask_end (int fd, void *b, size_t n, long long *got)
{
  struct stat sb;
  if (fstat (fd, &sb) != 0 || !S_ISFIFO (sb.st_mode))
    return 0;
  const int flags = fcntl (fd, F_GETFL);
  (void)fcntl (fd, F_SETFL, flags | O_NONBLOCK);
  *got          = dp__fd_read (fd, b, n);
  const int why = errno;
  const int none
      = *got < 0 && (why == EAGAIN || why == EWOULDBLOCK || why == EINTR);
  (void)fcntl (fd, F_SETFL, flags);
  errno = why;
  return !none;
}
#endif

/* Drop what @p fp still holds after a write of it failed. macOS keeps it and
   tries again at every seek, flush and close: on a full disk they all fail
   then, and with room again the data lands behind what has been counted. glibc
   and musl have dropped it already, and Windows all but one byte. */
static inline void
dp__fd_forget (FILE *fp)
{
#ifdef __APPLE__
  (void)fpurge (fp);
#else
  (void)fp;
#endif
}

/** An input being read, file or pipe. All zero but for `fd` and `stream`. */
typedef struct
{
  int fd;             /**< its descriptor */
  int stream;         /**< not a regular file: it may have nothing yet */
  int came;           /**< a read has brought data */
  int rest;           /**< dp__fd_has_rest() of the last read */
  int eof;            /**< the end has been read */
  int stopped;        /**< a stop is why the last read has no answer */
  int (*stop) (void); /**< asked before every read of a stream and between two
                           slices of a wait; may be NULL */
} dp__fd_in_t;

/* Read at most @p n octets into @p b, once there is something to read:
   within @p timeout_ms, or for as long as it takes when that is negative,
   and never past a stop. That is asked first, not only when nothing has come:
   a caller reads again and again until it has enough, and with a sender that
   keeps sending nothing is ever missing. What the pipe holds then stays there.
   1 when it read, with dp__fd_read()'s answer in @p got, 0 when there was
   nothing, -1 on an error. */
static inline int
dp__fd_wait_read (dp__fd_in_t *s, void *b, size_t n, int timeout_ms,
                  long long *got)
{
  for (;;)
    {
      if (s->stop && s->stop ())
        {
          s->stopped = 1;
          return 0;
        }
      int slice = DP_INTERRUPT_LATENCY_DEFAULT_MS;
      if (timeout_ms >= 0 && timeout_ms < slice)
        slice = timeout_ms;
      const int r = dp__fd_wait (s->fd, slice);
      if (r > 0)
        *got = dp__fd_read (s->fd, b, n);
      if (r != 0)
        return r;
      if (s->came && dp__fd_ask_end (s->fd, b, n, got))
        return 1;
      if (timeout_ms == slice)
        return 0;
      if (timeout_ms > 0)
        timeout_ms -= slice;
    }
}

/* One read of @p s: at most @p n octets into @p b, as soon as any are there.
   1 when it has an answer, with the octets in @p got, 0 of them at the end
   (`eof`); 0 when nothing came before the timeout or a stop; -1 on an
   error. */
static inline int
dp__fd_in_read (dp__fd_in_t *s, void *b, size_t n, int timeout_ms, size_t *got)
{
  long long k;
  *got       = 0;
  s->stopped = 0;
  do
    {
      if (!s->stream || s->rest) /* a regular file is always ready */
        k = dp__fd_read (s->fd, b, n);
      else
        {
          const int r = dp__fd_wait_read (s, b, n, timeout_ms, &k);
          if (r <= 0)
            return r;
        }
      s->rest = k > 0 && dp__fd_has_rest (s->fd, ((uint8_t *)b)[k - 1]);
      if (dp__fd_stopped (s->fd, k, s->stop))
        {
          s->stopped = 1;
          return 0;
        }
    }
  while (k < 0 && errno == EINTR);
  if (k < 0)
    return -1;
  if (k == 0)
    s->eof = 1;
  else
    s->came = 1;
  *got = (size_t)k;
  return 1;
}

#endif /* DP_WFM_FD_PRIVATE_H */
