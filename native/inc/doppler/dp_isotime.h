/**
 * @file dp_isotime.h
 * @brief ISO 8601 UTC timestamps in both spellings — filename-safe **basic**
 * for names doppler writes, **extended** for the wire formats that mandate
 * it.
 *
 * Extended ISO 8601 (`2026-08-05T04:15:30Z`) is what a human reads, what
 * doppler's CLI logs print, and what SigMF's `core:datetime` requires. It is
 * also illegal in a filename on Windows and FAT, because of the colons, and
 * awkward to quote in a shell. The basic form drops the separators:
 *
 *     YYYYMMDDThhmmss[.fff[fff[fff]]]Z
 *
 * Both come out of ::dp_isotime_format_as, one calendar computation and one
 * truncation rule rendered two ways, because the only thing that differs is
 * whether `strftime` writes the separators. A second formatter would be a
 * second place for the truncation rule below to be got wrong.
 *
 * **The basic format is not defined here.** It is `just-runit`'s
 * `iso-8601-basic` (`src/just_runit/datetime.sh`), whose stated contract is
 * "path and file-name-friendly characters only". doppler formats it in C
 * rather than shelling out — a library shipped as a wheel cannot put its
 * file naming behind a runtime `bash` + `date`/`gdate` lookup on `PATH`, and
 * `clock_gettime` hands back the nanoseconds the sub-second field needs
 * anyway. Code cannot be shared between a bash library and a C one, so the
 * agreement is held by the golden vectors in `native/tests/test_dp_isotime.c`
 * rather than asserted.
 *
 * **The fraction truncates; it never rounds.** `.999888777` at millisecond
 * precision is `.999`, matching the shell helper. Rounding would carry
 * `.9996` to `1.000` and step the seconds field, emitting a timestamp one
 * second in the future that disagrees with every name written beside it. The
 * integer division below is what makes that structural rather than a
 * convention someone has to remember.
 *
 * Header-only, like `dp_crc16.h`, so no component grows a link-line
 * dependency for a formatter.
 *
 * @note `CLOCK_REALTIME` steps under NTP. These names are unique and
 * human-readable, **not** a chronological sort key.
 */
#ifndef DP_ISOTIME_H
#define DP_ISOTIME_H

/* clock_gettime is POSIX, and the feature-test macro that
   exposes it is on the COMPILE LINE -- see the top-level CMakeLists.txt,
   which puts it on the exported target too, so a downstream inherits it.
   This header used to raise _POSIX_C_SOURCE itself, which is a no-op for any
   translation unit that reached libc first (doppler#986); the comment on it
   also claimed doppler "builds as strict c99", and it does not --
   CMAKE_C_EXTENSIONS defaults ON, so the dialect is gnu99. */

#include <stdint.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <time.h>

/* Windows has no `clock_gettime`, and its replacement lives in <time.h> --
   so this header does NOT pull in <windows.h>. That matters for a public
   header: windows.h is enormous and drags macros (min/max, near/far) into
   every downstream translation unit that includes doppler.
 *
 * C11's `timespec_get(&ts, TIME_UTC)` is the standard spelling of "wall
 * clock with nanoseconds" and the UCRT provides it. POSIX keeps
 * clock_gettime, which is the one with a documented clock ID rather than an
 * implementation-defined base. (Breaking the instant into fields needs no
 * platform call at all: see dp_isotime_utc_tm_.) */
#ifdef _WIN32
/** Read the UTC wall clock into @p ts; 0 on success, -1 on failure. */
static inline int
dp_isotime_wall (struct timespec *ts)
{
  return timespec_get (ts, TIME_UTC) == TIME_UTC ? 0 : -1;
}
#else
/** Read `CLOCK_REALTIME` into @p ts; 0 on success, -1 on failure. */
static inline int
dp_isotime_wall (struct timespec *ts)
{
  return clock_gettime (CLOCK_REALTIME, ts);
}
#endif

#ifdef __cplusplus
extern "C"
{
#endif

/** Bytes needed for the longest form (nanoseconds) plus the NUL. */
#define DP_ISOTIME_MAX 32

/** Fractional digits `iso-8601-basic` offers: none, `-m`, `-u`, `-n`.
 *  This one is none: whole seconds, no fraction field. */
#define DP_ISOTIME_SEC 0u
/** Three fractional digits: milliseconds (`-m`), truncated. */
#define DP_ISOTIME_MSEC 3u
/** Six fractional digits: microseconds (`-u`), truncated. */
#define DP_ISOTIME_USEC 6u
/** Nine fractional digits: nanoseconds (`-n`), the full resolution. */
#define DP_ISOTIME_NSEC 9u

/** Separator style: `20260805T041530Z`, safe in a filename. */
#define DP_ISOTIME_BASIC 0
/** Separator style: `2026-08-05T04:15:30Z`, what SigMF and humans want. */
#define DP_ISOTIME_EXTENDED 1

  /**
   * @brief Whether @p y is a leap year in the proleptic Gregorian calendar.
   *
   * Divisible by 4, except centuries, except centuries divisible by 400.
   * A remainder of zero is sign-agnostic in C, so this is the Gregorian
   * rule for zero and negative years too.
   *
   * @param y  Year (may be zero or negative).
   * @return 1 for a leap year, else 0.
   */
  static inline int
  dp_isotime_is_leap_ (int64_t y)
  {
    return (y % 4 == 0) && (y % 100 != 0 || y % 400 == 0);
  }

  /**
   * @brief Number of days in month @p m of year @p y (28..31).
   *
   * @param y  Year (proleptic Gregorian), for February's leap day.
   * @param m  Month, 1..12.
   * @return Days in that month.
   */
  static inline int
  dp_isotime_days_in_month_ (int64_t y, int m)
  {
    static const int days[12]
        = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return days[m - 1] + (m == 2 && dp_isotime_is_leap_ (y));
  }

  /**
   * @brief Break a UTC instant into a fully-populated `struct tm`, by
   *        arithmetic rather than by gmtime.
   *
   * Every platform, not a Windows branch: the MSVC CRT's `gmtime_s` REFUSES
   * any instant before 1970 (EINVAL), where glibc's `gmtime_r` accepts it, so
   * "1950-01-01" formatted on Linux and failed on Windows. One integer
   * implementation removes the platform from the answer, and means the Linux
   * suite tests the exact code Windows runs.
   *
   * Howard Hinnant's `civil_from_days` -- the inverse of the
   * `dp_isotime_days_from_civil_` below -- exact over the whole proleptic
   * Gregorian range. EVERY field is filled, because MSVC's `strftime`
   * validates all of them (tm_wday, tm_yday included) and aborts through the
   * invalid-parameter handler on one out of range.
   *
   * @param sec  Seconds since the UNIX epoch (UTC); may be negative.
   * @param out  Receives the broken-down UTC time (`tm_isdst` = 0).
   * @return 0, or -1 when the year does not fit `tm_year`.
   */
  static inline int
  dp_isotime_utc_tm_ (int64_t sec, struct tm *out)
  {
    /* floor division: 86400 * days + rem with rem in [0, 86399], also for
       sec < 0, which C's truncating `/` would get wrong by one day. */
    int64_t days = sec / 86400;
    int64_t rem  = sec % 86400;
    if (rem < 0)
      {
        rem += 86400;
        days -= 1;
      }

    int64_t        z   = days + 719468;
    const int64_t  era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned) (z - era * 146097);
    const unsigned yoe
        = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp  = (5 * doy + 2) / 153;
    const unsigned d   = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m   = mp < 10 ? mp + 3 : mp - 9;
    const int64_t  y   = (int64_t) yoe + era * 400 + (m <= 2);

    if (y - 1900 > INT_MAX || y - 1900 < INT_MIN)
      return -1;

    static const int cum[12]
        = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    const int leap = dp_isotime_is_leap_ (y);

    memset (out, 0, sizeof *out);
    out->tm_year  = (int) (y - 1900);
    out->tm_mon   = (int) m - 1;
    out->tm_mday  = (int) d;
    out->tm_hour  = (int) (rem / 3600);
    out->tm_min   = (int) (rem % 3600 / 60);
    out->tm_sec   = (int) (rem % 60);
    out->tm_yday  = cum[m - 1] + (int) d - 1 + (m > 2 && leap);
    out->tm_wday  = (int) (((days % 7) + 7 + 4) % 7); /* 1970-01-01: Thu */
    out->tm_isdst = 0;
    return 0;
  }

  /**
   * Format one instant as a UTC timestamp in either separator style.
   *
   * @param buf   Destination; receives a NUL-terminated string.
   * @param cap   Size of @p buf; ::DP_ISOTIME_MAX is always enough.
   * @param sec   Seconds since the UNIX epoch (UTC).
   * @param nsec  Nanoseconds within that second, `[0, 999999999]`.
   * @param frac  Fractional digits: 0, 3, 6 or 9 (the ::DP_ISOTIME_MSEC
   *              family). Any other value is rejected.
   * @param style ::DP_ISOTIME_BASIC or ::DP_ISOTIME_EXTENDED.
   * @return Characters written (excluding the NUL), or -1 if @p buf is
   * NULL, @p frac is not one of the four, @p style is neither, @p nsec is
   * out of range, @p buf is too small, or the instant is not representable
   * as a UTC calendar time.
   */
  static inline int
  dp_isotime_format_as (char *buf, size_t cap, int64_t sec, uint32_t nsec,
                        unsigned frac, int style)
  {
    if (!buf || nsec > 999999999u)
      return -1;
    if (frac != DP_ISOTIME_SEC && frac != DP_ISOTIME_MSEC
        && frac != DP_ISOTIME_USEC && frac != DP_ISOTIME_NSEC)
      return -1;
    if (style != DP_ISOTIME_BASIC && style != DP_ISOTIME_EXTENDED)
      return -1;

    struct tm tm_utc;
    if (dp_isotime_utc_tm_ (sec, &tm_utc) != 0)
      return -1;

    /* Basic "YYYYMMDDThhmmss" is 15 chars and carries no colons; extended
       "YYYY-MM-DDThh:mm:ss" is 19 and does. Only the separators differ, so
       the calendar break-down above is done once for both. */
    char date[24];
    if (strftime (date, sizeof date,
                  style == DP_ISOTIME_EXTENDED ? "%Y-%m-%dT%H:%M:%S"
                                               : "%Y%m%dT%H%M%S",
                  &tm_utc)
        == 0)
      return -1;

    if (frac == DP_ISOTIME_SEC)
      {
        int n = snprintf (buf, cap, "%sZ", date);
        return (n < 0 || (size_t) n >= cap) ? -1 : n;
      }

    /* TRUNCATE. `nsec / 10^(9-frac)` is integer division, so .999888777
       becomes .999 at millisecond precision rather than carrying to 1.000
       and stepping the seconds field. Never use a rounding conversion. */
    uint32_t scale = 1u;
    for (unsigned i = frac; i < DP_ISOTIME_NSEC; i++)
      scale *= 10u;

    int n = snprintf (buf, cap, "%s.%0*luZ", date, (int) frac,
                      (unsigned long) (nsec / scale));
    return (n < 0 || (size_t) n >= cap) ? -1 : n;
  }

  /**
   * Format one instant as a filename-safe basic-format UTC timestamp.
   *
   * The default spelling: this is the one that goes in a name doppler
   * writes. ::dp_isotime_format_as with ::DP_ISOTIME_EXTENDED is for the
   * wire formats that mandate separators.
   *
   * @param buf   Destination; receives a NUL-terminated string.
   * @param cap   Size of @p buf; ::DP_ISOTIME_MAX is always enough.
   * @param sec   Seconds since the UNIX epoch (UTC).
   * @param nsec  Nanoseconds within that second, `[0, 999999999]`.
   * @param frac  Fractional digits, as ::dp_isotime_format_as.
   * @return As ::dp_isotime_format_as.
   */
  static inline int
  dp_isotime_format (char *buf, size_t cap, int64_t sec, uint32_t nsec,
                     unsigned frac)
  {
    return dp_isotime_format_as (buf, cap, sec, nsec, frac,
                                 DP_ISOTIME_BASIC);
  }

  /**
   * Format the current wall clock, the way a capture filename wants it.
   *
   * Reads `CLOCK_REALTIME` directly (`timespec_get(TIME_UTC)` on Windows):
   * no `PATH` lookup, no subprocess, and the nanoseconds arrive already
   * split from the seconds.
   *
   * @param buf  Destination; receives a NUL-terminated string.
   * @param cap  Size of @p buf; ::DP_ISOTIME_MAX is always enough.
   * @param frac Fractional digits, as ::dp_isotime_format. **Prefer
   *             ::DP_ISOTIME_MSEC or finer when the stamp is being used to
   *             keep filenames apart** — two captures written in the same
   *             second collide at seconds resolution.
   * @return As ::dp_isotime_format, or -1 if the clock read fails.
   */
  static inline int
  dp_isotime_now (char *buf, size_t cap, unsigned frac)
  {
    struct timespec ts;
    if (dp_isotime_wall (&ts) != 0)
      return -1;
    return dp_isotime_format (buf, cap, (int64_t) ts.tv_sec,
                              (uint32_t) ts.tv_nsec, frac);
  }


  /* ── parsing ───────────────────────────────────────────────────────────
   *
   * The inverse of the formatter above, in this file for the reason the two
   * spellings share one formatter: a parser elsewhere is a second opinion
   * about what this library's own timestamps mean.
   */

  /**
   * @brief Reads @p n decimal digits, advancing @p p.
   *
   * @param p    In/out cursor; advanced past the digits only on success.
   * @param n    Number of digits to read (no sign, no whitespace).
   * @param out  Receives the decimal value on success.
   * @return 0 on success, -1 if any of the @p n characters is not a digit.
   */
  static inline int
  dp_isotime_digits_ (const char **p, int n, int *out)
  {
    int v = 0;
    for (int i = 0; i < n; i++)
      {
        char c = (*p)[i];
        if (c < '0' || c > '9')
          return -1;
        v = v * 10 + (c - '0');
      }
    *p += n;
    *out = v;
    return 0;
  }

  /**
   * @brief Days since 1970-01-01 for a proleptic-Gregorian civil date.
   *
   * Howard Hinnant's `days_from_civil`, which is exact for every date and
   * needs no timezone database.  Written out rather than reached through
   * `timegm`: that function is neither C nor POSIX, and the one thing this
   * parser must never do is consult the ambient `TZ`.
   *
   * @param y  Year (proleptic Gregorian; may be zero or negative).
   * @param m  Month, 1..12.
   * @param d  Day of month, 1..31 (not checked here against the month's
   *           length; dp_isotime_parse() checks it before calling).
   * @return Days since 1970-01-01 (negative before it).
   */
  static inline int64_t
  dp_isotime_days_from_civil_ (int64_t y, unsigned m, unsigned d)
  {
    y -= (m <= 2);
    const int64_t  era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy
        = (153u * (m + (m > 2u ? (unsigned)-3 : 9u)) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int64_t)doe - 719468;
  }

  /**
   * @brief Parses an ISO 8601 UTC timestamp into UNIX seconds + nanoseconds.
   *
   * Accepts both spellings this file writes — extended
   * (`2026-08-05T04:15:30.123456Z`) and basic (`20260805T041530Z`) — with an
   * optional fraction (`.` or `,`, one or more digits; digits past the
   * ninth are truncated), and either `Z` or an explicit `+hh:mm` / `-hhmm`
   * / `+hh` offset, which is applied.  The day is checked against its
   * month's length, leap years included, so `2026-02-31`, `04-31` and
   * `2025-02-29` are refused rather than rolled into the next month.
   *
   * **A timestamp with NO zone is REFUSED.**  It is the one input where
   * guessing costs hours rather than nothing: read as UTC, a local-time
   * stamp dates a capture wrong and looks authoritative doing it.  A caller
   * that cannot parse a start time has ways to say so (the reader reports
   * ::DP_WFM_T0_NONE); a caller holding a wrong one does not.
   *
   * @param s    The timestamp.
   * @param sec  Receives UNIX seconds (may be negative, before 1970).
   * @param nsec Receives the nanoseconds part, 0 when no fraction is given.
   * @return 0 on success, -1 on a NULL argument or any malformed field.
   *
   * @code
   *   int64_t  sec;
   *   uint32_t nsec;
   *   dp_isotime_parse ("1970-01-01T00:00:01Z", &sec, &nsec);  // sec == 1
   * @endcode
   */
  static inline int
  dp_isotime_parse (const char *s, int64_t *sec, uint32_t *nsec)
  {
    if (!s || !sec || !nsec)
      return -1;
    const char *p = s;
    int         Y, Mo, D, h, mi, se;
    /* The shortest legal input is the basic form with no fraction,
       `YYYYMMDDThhmmssZ` -- 16 characters. Checked BEFORE s[4] is read,
       because a shorter string makes that read run off the end of the
       caller's buffer rather than merely reaching a NUL: measured by ASan on
       `dp_isotime_parse ("")`, which is one of this parser's own reject
       cases. */
    for (int i = 0; i < 16; i++)
      if (s[i] == '\0')
        return -1;
    /* One format, read two ways: the separators are present or they are not,
       and s[4] is where they first differ. Mixed spellings are rejected by
       the very checks that skip the separators. */
    const int ext = (s[4] == '-');
    if (dp_isotime_digits_ (&p, 4, &Y) != 0)
      return -1;
    if (ext && *p++ != '-')
      return -1;
    if (dp_isotime_digits_ (&p, 2, &Mo) != 0)
      return -1;
    if (ext && *p++ != '-')
      return -1;
    if (dp_isotime_digits_ (&p, 2, &D) != 0)
      return -1;
    if (*p != 'T' && *p != 't' && *p != ' ')
      return -1;
    p++;
    if (dp_isotime_digits_ (&p, 2, &h) != 0)
      return -1;
    if (ext && *p++ != ':')
      return -1;
    if (dp_isotime_digits_ (&p, 2, &mi) != 0)
      return -1;
    if (ext && *p++ != ':')
      return -1;
    if (dp_isotime_digits_ (&p, 2, &se) != 0)
      return -1;
    /* A leap second is spelled :60 and is a real instant on the wire; every
       other field is range-checked so a transposed one cannot slide through
       as a plausible date. */
    if (Mo < 1 || Mo > 12 || D < 1 || D > dp_isotime_days_in_month_ (Y, Mo)
        || h > 23 || mi > 59 || se > 60)
      return -1;

    uint32_t frac = 0;
    if (*p == '.' || *p == ',')
      {
        p++;
        int digits = 0;
        if (*p < '0' || *p > '9')
          return -1;
        /* Scaled to nanoseconds as it is read, so `.5` is 500000000 and not
           5: the field is a FRACTION, not an integer count of anything. */
        for (; *p >= '0' && *p <= '9'; p++, digits++)
          if (digits < 9)
            frac = frac * 10u + (uint32_t)(*p - '0');
        for (int i = digits; i < 9; i++)
          frac *= 10u;
      }

    int64_t offset = 0;
    if (*p == 'Z' || *p == 'z')
      p++;
    else if (*p == '+' || *p == '-')
      {
        const int neg = (*p == '-');
        p++;
        int oh, om = 0;
        if (dp_isotime_digits_ (&p, 2, &oh) != 0)
          return -1;
        if (*p == ':')
          p++;
        if (*p >= '0' && *p <= '9' && dp_isotime_digits_ (&p, 2, &om) != 0)
          return -1;
        if (oh > 23 || om > 59)
          return -1;
        offset = (int64_t)oh * 3600 + (int64_t)om * 60;
        if (neg)
          offset = -offset;
      }
    else
      return -1; /* no zone: see the note above -- refused, never assumed */
    if (*p != '\0')
      return -1;

    const int64_t days
        = dp_isotime_days_from_civil_ ((int64_t)Y, (unsigned)Mo, (unsigned)D);
    *sec  = days * 86400 + (int64_t)h * 3600 + (int64_t)mi * 60 + se - offset;
    *nsec = frac;
    return 0;
  }

#ifdef __cplusplus
}
#endif

#endif /* DP_ISOTIME_H */
