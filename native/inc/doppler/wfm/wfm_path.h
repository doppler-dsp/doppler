/**
 * @file wfm_path.h
 * @brief Splitting a path, and the sibling names built from one.
 *
 * Several file types come in pairs — a BLUE detached capture is
 * `<base>.hdr` + `<base>.det`, a SigMF one is `<base>.sigmf-data` +
 * `<base>.sigmf-meta` — so both halves of the library have to derive one
 * member's name from the other's. Reader and writer MUST agree on that
 * derivation, or the writer emits a sidecar at a name the reader will not
 * look for; one definition here is what makes that impossible.
 *
 * What separates a directory from a name differs by platform, so that rule is
 * here once too: Windows takes `\\` as well as `/`, and has drives.
 */
#ifndef DP_WFM_PATH_H
#define DP_WFM_PATH_H

#include <stdio.h>
#include <string.h>

/**
 * @def DP_WFM_PATH_WINDOWS
 * @brief 1 when built for Windows, else 0: the rule this platform's paths
 *        follow, passed as the `windows` argument of dp_wfm_dir_len() and
 *        dp_wfm_path_is_rooted().
 */
#ifdef _WIN32
#define DP_WFM_PATH_WINDOWS 1
#else
#define DP_WFM_PATH_WINDOWS 0
#endif

/**
 * @brief Length of the directory part of @p path, by one platform's rule.
 *
 * The separator after it is not counted, except where it is the root itself:
 * `"a/b"` is 1, `"/b"` is 1, `"b"` is 0 (no directory was named). By the
 * Windows rule `"C:\\a\\b"` is 4 and `"C:\\b"` is 3, since `"C:"` alone
 * names the drive's current directory and not its root.
 *
 * @param path    the path.
 * @param windows nonzero for the Windows rule. An argument, so that every
 *                platform's tests hold both; callers pass DP_WFM_PATH_WINDOWS.
 * @return bytes of @p path that name its directory, 0 when none does.
 */
static inline size_t
dp_wfm_dir_len (const char *path, int windows)
{
  const char *slash = strrchr (path, '/');
  const char *back  = windows ? strrchr (path, '\\') : NULL;
  if (back && (!slash || back > slash))
    slash = back;
  if (!slash)
    return 0;
  const size_t n = (size_t)(slash - path);
  return n + (size_t)(n == 0 || (windows && n == 2 && path[1] == ':'));
}

/**
 * @brief Whether @p path is never resolved against another directory, by
 *        one platform's rule.
 *
 * POSIX: it starts with `/`. Windows: it starts with either slash, or its
 * second character is `:`. That is what is decided, and on Windows it is
 * wider than "names its own starting point": `\x` is the CURRENT drive's
 * root, and `C:x` (drive-relative) is resolved against drive C's current
 * directory, not against a record's directory. Neither is joined to one;
 * a `C:x` that then names the wrong file is refused by the data's hash
 * check (#3823). A UNC path (`\\srv\share\x`) starts with a
 * slash, so it is rooted too.
 *
 * @param path    the path.
 * @param windows nonzero for the Windows rule; callers pass
 *   DP_WFM_PATH_WINDOWS.
 * @return 1 when it does, 0 when it is relative.
 */
static inline int
dp_wfm_path_is_rooted (const char *path, int windows)
{
  return path[0] == '/'
         || (windows && (path[0] == '\\' || (path[0] && path[1] == ':')));
}

/**
 * @brief Swap @p path's final extension for @p ext.
 *
 * `"foo/cap.prm"` + `".det"` → `"foo/cap.det"`. A path whose basename carries
 * no dot simply gains the extension, so `"cap"` → `"cap.det"`.
 *
 * The dot must be in the BASENAME: a dotted directory (`"../cap"`,
 * `"v1.2/cap"`) is not an extension, and treating it as one would write the
 * sibling into the wrong place entirely.
 *
 * @param path source path.
 * @param ext  replacement extension, leading dot included.
 * @param out  destination buffer; always NUL-terminated, truncated if @p cap
 *             is too small.
 * @param cap  bytes available at @p out.
 */
static inline void
dp_wfm_swap_ext (const char *path, const char *ext, char *out, size_t cap)
{
  const char *dot  = strrchr (path, '.');
  const char *name = path + dp_wfm_dir_len (path, DP_WFM_PATH_WINDOWS);
  size_t      base = (dot && dot >= name) ? (size_t)(dot - path)
                                          : strlen (path);
  snprintf (out, cap, "%.*s%s", (int)base, path, ext);
}

/**
 * @brief Name the `.sigmf-meta` sidecar belonging to the capture at @p path.
 *
 * Two derivations, because two different things are being named:
 *
 * - `"cap.sigmf-data"` → `"cap.sigmf-meta"` (SWAP). Not a choice: SigMF
 *   defines a capture as the `<base>.sigmf-data` + `<base>.sigmf-meta` pair,
 *   and conformant tools find the second half by exactly that name.
 * - `"cap.raw"` → `"cap.raw.sigmf-meta"` (APPEND). Anything else is not a
 *   SigMF capture, so no external tool looks for its metadata under any name,
 *   which leaves the derivation free — and a free choice should be the one
 *   that cannot collide. Swapping would give `cap.raw` and a genuine
 *   `cap.sigmf-data` in one directory the SAME sidecar name, so writing one
 *   capture would silently overwrite the other's metadata. Appending keeps
 *   the sidecar 1:1 with the file it describes, which is also what makes it
 *   safe to read back by exact name: dp_wfm_reader_create deliberately does NOT
 *   sniff for `<base>.sigmf-meta` beside an arbitrary file, because a shared
 *   base name hijacked two unrelated files the first time that was tried.
 *
 * @param path capture (data) path.
 * @param out  destination buffer; always NUL-terminated, truncated if @p cap
 *             is too small.
 * @param cap  bytes available at @p out.
 */
static inline void
dp_wfm_meta_path (const char *path, char *out, size_t cap)
{
  size_t n = strlen (path);
  if (n >= 11 && strcmp (path + n - 11, ".sigmf-data") == 0)
    dp_wfm_swap_ext (path, ".sigmf-meta", out, cap);
  else
    snprintf (out, cap, "%s.sigmf-meta", path);
}

#endif /* DP_WFM_PATH_H */
