/**
 * @file buffer.h
 * @brief High-performance x86-64 Circular Buffer for RF Streaming.
 *
 * @section buf_vmem Virtual Memory Buffers
 * doppler uses virtual memory mirroring to eliminate the "wrap-around" problem
 * in circular buffers. This allows for zero-copy, branchless access to
 * contiguous blocks of data across the buffer boundary.
 *
 * @section buf_mirror Virtual Memory Mirroring
 * By mapping the same physical memory to two adjacent virtual addresses (A and
 * A + N), we exploit the CPU's MMU to handle circular indexing at the hardware
 * level.
 *
 * @section Power of Two Masking
 * We use & mask instead of % capacity. On x86-64, bitwise AND is a
 * single-cycle instruction, whereas integer modulo can take 20-80 cycles.
 *
 * @section False Sharing
 * The head and tail pointers are separated by 64 bytes to prevent the
 * "Ping-Pong" effect where two CPU cores constantly invalidate each other's
 * cache lines when updating indices.
 *
 * @section Spin-Wait Optimization
 * DP_SPIN_HINT() is used in the consumer loop to reduce power consumption
 * and prevent the CPU from mispredicting the "loop end" during high-frequency
 * polling.
 */

#ifndef DP_BUFFER_H
#define DP_BUFFER_H

/* -------------------------------------------------------------------------
 * Platform includes
 * ---------------------------------------------------------------------- */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 /* Windows 10 – required for VirtualAlloc2 */
#elif _WIN32_WINNT < 0x0A00
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else /* POSIX ------------------------------------------------------------   \
       */
/* NO feature-test macro here. _GNU_SOURCE / _DARWIN_C_SOURCE are defined on
   the compile line (see the top-level CMakeLists.txt), because glibc's
   features.h latches on its first inclusion: a #define in this header is a
   no-op for every translation unit that reached libc before including it,
   which is most of them. This file carried one and it was inert exactly that
   way -- doppler#986. A downstream compiling the installed headers needs the
   same definition on ITS compile line. */
#include <fcntl.h> /* shm_open on macOS; open() for a file-backed ring */
#include <stdio.h>    /* snprintf */
#include <sys/mman.h> /* mmap, msync */
#include <sys/stat.h> /* fstat -- is this file already a ring? */
#include <unistd.h>
#endif /* _WIN32 */

/* The ring's wait consults the same interrupt flag as every other
   blocking wait in doppler; see docs/design/io-termination.md. */
#include "doppler/dp_interrupt.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "doppler/clib_common.h" /* DP_NODISCARD */
#include "doppler/dp_state.h" /* the framer's snapshot envelope */
#include "doppler/jm_perf.h" /* JM_FORCEINLINE */
#include "doppler/util/util_core.h" /* next_pow_two */

/* macOS uses MAP_ANON, Linux uses MAP_ANONYMOUS. Normalize to MAP_ANONYMOUS.
 */
#if !defined(_WIN32) && !defined(MAP_ANONYMOUS) && defined(MAP_ANON)
#define MAP_ANONYMOUS MAP_ANON
#endif
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Architecture: spin-hint
 * ---------------------------------------------------------------------- */
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__)
#include <immintrin.h>
/** @brief CPU pause hint for a spin-wait loop (`_mm_pause` on x86). */
#define DP_SPIN_HINT() _mm_pause ()
#else
/** @brief CPU pause hint for a spin-wait loop; a no-op on this target. */
#define DP_SPIN_HINT() ((void)0)
#endif

/* -------------------------------------------------------------------------
 * Compat: alignment
 * ---------------------------------------------------------------------- */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#include <stdalign.h>
/** @brief Align the following declaration to @p n bytes (C11 `alignas`). */
#define DP_ALIGN(n) alignas (n)
#else
/** @brief Align the following declaration to @p n bytes (GNU attribute). */
#define DP_ALIGN(n) __attribute__ ((aligned (n)))
#endif

/* -------------------------------------------------------------------------
 * Compat: compile-time power-of-two assert
 * ---------------------------------------------------------------------- */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
/** @brief Compile-time check that the constant @p n is a power of two. */
#define DP_ASSERT_PWR2(n)                                                     \
  _Static_assert (((n) & ((n) - 1)) == 0, "Size must be power of 2")
#else
/** @brief Compile-time check that the constant @p n is a power of two;
 *  pre-C11 form (a negative-size array typedef named after @p n). */
#define DP_ASSERT_PWR2(n)                                                     \
  typedef char dp_assert_pwr2_##n[((n) & ((n) - 1)) == 0 ? 1 : -1]
#endif

/* -------------------------------------------------------------------------
 * Atomics (GCC / Clang __atomic built-ins)
 * ---------------------------------------------------------------------- */
#if defined(__GNUC__) || defined(__clang__)
#define DP_LOAD_ACQ(ptr)                                                      \
  __extension__ ({                                                            \
    size_t _v;                                                                \
    __atomic_load ((const size_t *)(ptr), &_v, __ATOMIC_ACQUIRE);             \
    _v;                                                                       \
  })
#define DP_LOAD_RLX(ptr)                                                      \
  __extension__ ({                                                            \
    size_t _v;                                                                \
    __atomic_load ((const size_t *)(ptr), &_v, __ATOMIC_RELAXED);             \
    _v;                                                                       \
  })
#define DP_STORE_REL(ptr, val)                                                \
  __extension__ ({                                                            \
    size_t _v = (val);                                                        \
    __atomic_store ((size_t *)(ptr), &_v, __ATOMIC_RELEASE);                  \
  })
#else
#error "doppler requires GCC or Clang for atomic built-ins."
#endif

/** @brief Standard x86-64 cache-line size (64 bytes). */
#define DP_CACHELINE 64

/* C linkage for everything below, from C++ too. The functions are `static
   inline`, so this changes no symbol; it is what lets a component header
   (f32_buffer_core.h and its siblings) redeclare them inside its own
   `extern "C"` block without a linkage conflict (doppler#3108). The system
   headers above stay outside it. */
#ifdef __cplusplus
extern "C"
{
#endif

/* =========================================================================
 * Platform-agnostic memory helpers
 * All platform-specific logic lives HERE, outside any macro, so that
 * #ifdef / #else can be used freely.
 * ====================================================================== */

/**
 * @brief Returns the granularity the double-mapped views must align to.
 *
 * This is the unit the ring-buffer mirror is rounded up to. On POSIX that is
 * the page size. On Windows it is the *allocation granularity* (64 KiB),
 * which is ≥ dwPageSize: MapViewOfFileEx requires each view's base address to
 * be a multiple of the allocation granularity, so the second (mirror) view at
 * base + bytes is only placeable when @c bytes is a whole multiple of it.
 * Using dwPageSize (4 KiB) here would let a sub-64-KiB buffer pass the size
 * check and then fail to map.
 */
static inline size_t
dp__page_size (void)
{
#ifdef _WIN32
  SYSTEM_INFO si;
  GetSystemInfo (&si);
  return (size_t)si.dwAllocationGranularity;
#else
  return (size_t)sysconf (_SC_PAGESIZE);
#endif
}

#ifdef _WIN32
/**
 * @brief Maps @p mapping twice, back to back, and returns the first view.
 *
 * The one Windows mirror primitive: dp__buf_alloc() hands it an anonymous
 * mapping and dp__buf_alloc_file() a file's, so a fix to how the pair is
 * placed lands in both at once.
 *
 * @return Base address of the double-mapped region, or NULL on failure.
 */
static inline void *
dp__win_map_twice (HANDLE mapping, size_t bytes)
{
  /*
   * Windows ring-buffer using only kernel32.dll functions (Win7+).
   *
   * Strategy: CreateFileMapping + MapViewOfFileEx at adjacent addresses.
   * Reserve 2*bytes of address space to find a hole BOTH views fit in,
   * release it, then map the two views into it. A retry loop handles the
   * one way that can still fail: another thread taking the address between
   * the release and the maps.
   *
   * The hole has to be probed at 2*bytes. This used to probe with a
   * `bytes`-long MapViewOfFile, which proves only that the FIRST view fits;
   * whether the mirror did depended on whatever sat after it, which ASLR
   * moves on every run. When it did not, every retry found the same hint,
   * all 1024 failed, and create() returned NULL -- seen in CI as acq and
   * dp_tlm constructors returning NULL, a dp_xnn abort (0xc0000409), heap
   * corruption and segfaults, on commits that passed the run before.
   */
  void *addr = NULL;
  for (int attempt = 0; attempt < 1024; ++attempt)
    {
      /* 1. Find a free region big enough for BOTH views. VirtualAlloc
         returns it aligned to the allocation granularity, which is what
         MapViewOfFileEx needs of each view's address. */
      void *hint = VirtualAlloc (NULL, 2 * bytes, MEM_RESERVE, PAGE_NOACCESS);
      if (!hint)
        break;
      VirtualFree (hint, 0, MEM_RELEASE);

      /* 2. Remap first view at the hint address. */
      void *v1
          = MapViewOfFileEx (mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes, hint);
      if (!v1)
        continue; /* someone stole the address – retry */

      /* 3. Remap second view immediately after the first. */
      void *v2 = MapViewOfFileEx (mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes,
                                  (char *)v1 + bytes);
      if (v2)
        {
          addr = v1;
          break;
        } /* success */

      UnmapViewOfFile (v1); /* second map failed – retry with new hint */
    }

  return addr;
}
#endif /* _WIN32 */

/**
 * @brief Allocates a double-mapped ring-buffer region of @p bytes.
 *
 * The returned address @c addr satisfies:
 *   - addr(0..bytes-1)           ← first  view (writable)
 *   - addr(bytes..2*bytes-1)    ← second view (same physical pages)
 *
 * On Windows, a HANDLE to the file-mapping object is written to
 * @p handle_out and must be passed to dp__buf_free().
 * On POSIX, @p handle_out is set to NULL.
 *
 * @return Base address of the double-mapped region, or NULL on failure.
 */
static inline void *
dp__buf_alloc (size_t bytes, void **handle_out)
{
  *handle_out = NULL;

#ifdef _WIN32
  DWORD size_hi = (DWORD)((DWORD64)bytes >> 32);
  DWORD size_lo = (DWORD)(bytes & 0xFFFFFFFFULL);

  HANDLE h = CreateFileMappingA (INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                                 size_hi, size_lo, NULL);
  if (!h)
    return NULL;

  void *addr = dp__win_map_twice (h, bytes);
  if (!addr)
    {
      CloseHandle (h);
      return NULL;
    }
  *handle_out = (void *)h;
  return addr;

#else /* POSIX ----------------------------------------------------------- */

  /* Obtain an anonymous fd for `bytes` of shared memory. */
  int fd;
#ifdef __linux__
  /* Use memfd_create when available; otherwise fall back to the raw
   * syscall to avoid implicit-declaration warnings on older libc. */
#if defined(__GLIBC__)
#include <features.h>
#endif
#include <sys/syscall.h>
#ifndef SYS_memfd_create
#if defined(__x86_64__)
#define SYS_memfd_create 319
#elif defined(__aarch64__)
#define SYS_memfd_create 279
#elif defined(__i386__)
#define SYS_memfd_create 356
#endif
#endif
  fd = (int)syscall (SYS_memfd_create, "dp_shm", 0);
#else
  char name[64];
  /* PID + pointer makes name unique even across concurrent tests. */
  (void)snprintf (name, sizeof (name), "/dp_%d_%p", (int)getpid (),
                  (void *)&bytes);
  fd = shm_open (name, O_RDWR | O_CREAT | O_EXCL, 0600);
  if (fd != -1)
    shm_unlink (name); /* unlink immediately; fd keeps it alive */
#endif
  if (fd == -1)
    return NULL;
  if (ftruncate (fd, (off_t)bytes) == -1)
    {
      close (fd);
      return NULL;
    }

  /* Reserve 2*bytes of virtual address space. */
  void *addr
      = mmap (NULL, 2 * bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (addr == MAP_FAILED)
    {
      close (fd);
      return NULL;
    }

  /* Map lower half. */
  if (mmap (addr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0)
      == MAP_FAILED)
    {
      munmap (addr, 2 * bytes);
      close (fd);
      return NULL;
    }
  /* Map upper half (same physical pages). */
  if (mmap ((char *)addr + bytes, bytes, PROT_READ | PROT_WRITE,
            MAP_SHARED | MAP_FIXED, fd, 0)
      == MAP_FAILED)
    {
      munmap (addr, 2 * bytes);
      close (fd);
      return NULL;
    }
  close (fd); /* fd no longer needed once both views are established */
  return addr;
#endif /* _WIN32 */
}

/**
 * @brief As dp__buf_alloc(), but the pages are backed by a FILE.
 *
 * The mirror trick is indifferent to where the fd came from, so a persistent
 * ring is the same double mapping over an `open()`ed path instead of an
 * anonymous one. Because the mapping is `MAP_SHARED`, the ring's samples ARE
 * the file's contents: there is no separate write path to disk, no copy, and
 * no way for the two to disagree. The kernel writes the pages back on its own
 * schedule; dp__buf_sync() forces the point.
 *
 * The file is created if absent and truncated to @p bytes. An EXISTING file of
 * the right size is mapped as it stands, which is what lets a ring survive the
 * process that filled it: the caller restores the head/tail positions and the
 * samples are simply there.
 *
 * @param bytes      Size of ONE mapping (the mirror unit is 2x this).
 * @param handle_out Set to NULL on POSIX (as dp__buf_alloc).
 * @param path       File to back the ring with.
 * @param existed    If non-NULL, set to 1 when the file was already the right
 *                   size (so its contents are the ring's), 0 when it was
 *                   created or resized.
 * @return Base address of the double-mapped region, or NULL on failure.
 *
 * @note On Windows the file is a CreateFileMapping over CreateFileA, mirrored
 *       by the same dp__win_map_twice() as the anonymous ring, and
 *       dp__buf_sync() flushes the view but does not wait for the disk.
 */
static inline void *
dp__buf_alloc_file (size_t bytes, void **handle_out, const char *path,
                    int *existed)
{
  *handle_out = NULL;
  if (existed)
    *existed = 0;
#ifdef _WIN32
  if (!path || !*path)
    return NULL;

  HANDLE f = CreateFileA (path, GENERIC_READ | GENERIC_WRITE,
                          FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                          OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE)
    return NULL;

  /* Same rule as POSIX: exactly this long is a ring somebody filled, and is
     mapped as it stands; anything else is cut to zero and regrown, which
     sizes it AND zeroes it -- NTFS reads an extension back as zeros. */
  LARGE_INTEGER have, zero, want;
  zero.QuadPart = 0;
  want.QuadPart = (LONGLONG)bytes;
  if (GetFileSizeEx (f, &have) && (size_t)have.QuadPart == bytes)
    {
      if (existed)
        *existed = 1;
    }
  else if (!SetFilePointerEx (f, zero, NULL, FILE_BEGIN) || !SetEndOfFile (f)
           || !SetFilePointerEx (f, want, NULL, FILE_BEGIN)
           || !SetEndOfFile (f))
    {
      CloseHandle (f);
      return NULL;
    }

  HANDLE h = CreateFileMappingA (f, NULL, PAGE_READWRITE,
                                 (DWORD)((DWORD64)bytes >> 32),
                                 (DWORD)(bytes & 0xFFFFFFFFULL), NULL);
  CloseHandle (f); /* the mapping holds the file open from here */
  if (!h)
    return NULL;

  void *addr = dp__win_map_twice (h, bytes);
  if (!addr)
    {
      CloseHandle (h);
      return NULL;
    }
  *handle_out = (void *)h;
  return addr;
#else
  if (!path || !*path)
    return NULL;

  int fd = open (path, O_RDWR | O_CREAT, 0600);
  if (fd == -1)
    return NULL;

  /* A file already exactly this long is a ring somebody filled: map it as it
     stands. Anything else -- absent, short, or a different geometry -- is
     cut to ZERO and regrown, which sizes it AND zeroes it.

     Two truncates, not one. ftruncate() to a LARGER size zeroes only the
     extension and keeps what was there; to a smaller one it keeps the
     leading bytes. Either way a ring of a new geometry came back holding
     the old one's samples while `existed` said 0 -- "created, and zeroed".
     The Windows branch above has always done it this way. */
  struct stat st;
  if (fstat (fd, &st) == 0 && (size_t)st.st_size == bytes)
    {
      if (existed)
        *existed = 1;
    }
  else if (ftruncate (fd, 0) == -1 || ftruncate (fd, (off_t)bytes) == -1)
    {
      close (fd);
      return NULL;
    }

  /* Reserve 2*bytes of address space, then place both views in it -- the
     same sequence dp__buf_alloc() uses, over a different fd. */
  void *addr
      = mmap (NULL, 2 * bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (addr == MAP_FAILED)
    {
      close (fd);
      return NULL;
    }
  if (mmap (addr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0)
          == MAP_FAILED
      || mmap ((char *)addr + bytes, bytes, PROT_READ | PROT_WRITE,
               MAP_SHARED | MAP_FIXED, fd, 0)
             == MAP_FAILED)
    {
      munmap (addr, 2 * bytes);
      close (fd);
      return NULL;
    }
  close (fd); /* both views hold the file open */
  return addr;
#endif
}

/**
 * @brief Flush a file-backed region to disk.
 *
 * A no-op for an anonymous ring, and harmless there. Call it where a
 * checkpoint is TAKEN: the samples are in the page cache until the kernel
 * decides otherwise, so a blob written without this names a history that a
 * crash can still lose.
 *
 * @param addr  Base address (the first view).
 * @param bytes Size of ONE mapping.
 */
static inline void
dp__buf_sync (void *addr, size_t bytes)
{
#ifdef _WIN32
  /* Writes the dirty pages to the file, which is what survives the PROCESS.
     msync(MS_SYNC) also waits for the disk; the Windows equivalent needs
     FlushFileBuffers on a file handle this mapping no longer keeps. */
  (void)FlushViewOfFile (addr, bytes);
#else
  (void)msync (addr, bytes, MS_SYNC);
#endif
}

/**
 * @brief Releases a double-mapped region created by dp__buf_alloc().
 *
 * @param addr   Base address returned by dp__buf_alloc().
 * @param bytes  Size of ONE mapping (same value passed to dp__buf_alloc).
 * @param handle Platform handle returned via handle_out (Win32: HANDLE, else
 * NULL).
 */
static inline void
dp__buf_free (void *addr, size_t bytes, void *handle)
{
#ifdef _WIN32
  UnmapViewOfFile (addr);
  UnmapViewOfFile ((char *)addr + bytes);
  if (handle)
    CloseHandle ((HANDLE)handle);
#else
  munmap (addr, 2 * bytes);
  (void)handle;
#endif
}

/**
 * @brief Why a ring's wait can or cannot be satisfied right now.
 *
 * dp_*_wait() and dp_*_peek() return NULL for more than one reason,
 * and the reasons call for different responses: end of stream is normal and a
 * consumer loop catches it, an interrupt means stop, too-large is a caller
 * bug, and "not yet" is no failure at all. dp_*_wait_status() owns the
 * PRECEDENCE between them, so a binding or a consumer asks one question
 * instead of re-deriving the order from three -- which is what the Python
 * binding did, in three hand-written copies.
 */
typedef enum
{
  DP_WAIT_OK          = 0, /**< @p n samples are readable now.              */
  DP_WAIT_PENDING     = 1, /**< Fewer than @p n so far; nothing is wrong.    */
  DP_WAIT_TOO_LARGE   = 2, /**< @p n exceeds capacity: never satisfiable.    */
  DP_WAIT_CLOSED      = 3, /**< Closed with fewer than @p n left: the end.   */
  DP_WAIT_INTERRUPTED = 4  /**< The process was asked to stop.               */
} dp_wait_status_t;

/* =========================================================================
 * DECLARE_DP_BUFFER(name, type)
 *
 * Generates a complete type-specific circular-buffer implementation.
 * The macro itself contains NO #ifdef, keeping it portable by delegating
 * all platform work to dp__buf_alloc / dp__buf_free above.
 * ====================================================================== */

/**
 * @def DECLARE_DP_BUFFER(name, type)
 * @brief Generates a type-specific circular buffer implementation.
 *
 * @param name  Suffix for generated names (e.g., f32, i16).
 * @param type  Underlying primitive type for complex I/Q samples.
 */
#define DECLARE_DP_BUFFER(name, type)                                         \
                                                                              \
  /** @struct dp_##name##_t */                                                \
  typedef struct                                                              \
  {                                                                           \
    type *data;      /**< Double-mapped memory address. */                    \
    size_t mask;     /**< MAPPED samples - 1: a power of two, for indexing. */\
    size_t capacity; /**< Samples the ring holds: what was asked for. */      \
    void *_handle;   /**< Platform handle (Win32: HANDLE, POSIX: NULL). */    \
    DP_ALIGN (DP_CACHELINE) volatile size_t head;    /**< Producer idx. */    \
    /* Shares the producer's line on purpose: the producer writes both, \
       and a consumer reading them together reads one line. */          \
    volatile int closed; /**< Producer said no more data is coming. */  \
    DP_ALIGN (DP_CACHELINE) volatile size_t tail;    /**< Consumer idx. */    \
    /** Samples in REFUSED writes -- not samples lost. dp_##name##_write()  \
        adds @p n on each rejection and copies nothing, so a caller that     \
        retries keeps its data and still moves this counter. */              \
    DP_ALIGN (DP_CACHELINE) volatile size_t dropped;                          \
  } dp_##name##_t;                                                            \
                                                                              \
  /**                                                                         \
   * @brief Wrap an already-mapped mirrored region in a buffer struct.        \
   *                                                                          \
   * The tail both constructors share. It exists so the struct allocation is  \
   * written ONCE: two copies of it is two places for the field                \
   * initialisation to drift, and the second one raised this file's           \
   * bare-allocation count against a ratchet that may only shrink.            \
   */                                                                         \
  static inline dp_##name##_t *dp_##name##_wrap_ (                            \
      void *addr, size_t capacity, size_t mapped, void *handle)               \
  {                                                                           \
    dp_##name##_t *ab = (dp_##name##_t *)calloc (1, sizeof (dp_##name##_t));  \
    if (!ab)                                                                  \
      {                                                                       \
        dp__buf_free (addr, mapped * sizeof (type) * 2, handle);              \
        return NULL;                                                          \
      }                                                                       \
    ab->data = (type *)addr;                                                  \
    ab->capacity = capacity;                                                  \
    ab->mask = mapped - 1;                                                    \
    ab->_handle = handle;                                                     \
    return ab;                                                                \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief How many samples to MAP for a ring that holds @p n_samples.       \
   *                                                                          \
   * Indexing is a mask, so the mapping is a power of two; and the mirror is  \
   * built from whole pages, so it spans at least one. The smallest size      \
   * that is both. The ring's CAPACITY stays exactly what was asked for --    \
   * this is only how much address space stands behind it.                    \
   *                                                                          \
   * @return Samples to map, or 0 if @p n_samples is 0 or too large to round. \
   */                                                                         \
  static inline size_t dp_##name##_mapped_for_ (size_t n_samples)             \
  {                                                                           \
    size_t mapped = n_samples ? dp_next_pow_two (n_samples) : 0;                 \
    size_t page   = dp__page_size ();                                         \
    size_t elem   = sizeof (type) * 2;                                        \
    /* elem and page are powers of two and so is `mapped`, so doubling until  \
       the unit reaches a page lands on an exact page multiple. */            \
    while (mapped && mapped * elem < page)                                    \
      mapped <<= 1;                                                           \
    return mapped;                                                            \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Creates a double-mapped circular buffer.                          \
   *                                                                          \
   * Uses virtual memory mirroring so reads/writes that cross the buffer      \
   * boundary wrap transparently — zero-copy, branchless.                     \
   *                                                                          \
   * @param n_samples Capacity in complex samples: ANY size from 1 up, and the\
   *                  ring holds exactly that many -- ->capacity is the number\
   *                  passed here, on every machine. What is rounded is the   \
   *                  MAPPING behind it: up to a power of two, because        \
   *                  indexing is a mask, and up to a whole page, because the \
   *                  mirror is built from pages (->mask + 1 samples). A      \
   *                  capacity that is not a power of two costs address       \
   *                  space, under 2x, and nothing per call.                  \
   * @return Pointer to an initialised dp_##name##_t, or NULL on failure.     \
   */                                                                         \
  static inline dp_##name##_t *dp_##name##_create (size_t n_samples)          \
  {                                                                           \
    size_t mapped = dp_##name##_mapped_for_ (n_samples);                      \
    if (!mapped)                                                              \
      return NULL;                                                            \
    void *handle = NULL;                                                      \
    void *addr = dp__buf_alloc (mapped * sizeof (type) * 2, &handle);         \
    if (!addr)                                                                \
      return NULL;                                                            \
    return dp_##name##_wrap_ (addr, n_samples, mapped, handle);               \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Creates a double-mapped circular buffer BACKED BY A FILE.         \
   *                                                                          \
   * Identical to dp_##name##_create() except for where the pages come from:  \
   * the mapping is MAP_SHARED over @p path, so the ring's samples ARE the    \
   * file's contents. There is no separate write-to-disk path and no copy.    \
   *                                                                          \
   * An existing file of exactly the right size is mapped AS IT STANDS, which \
   * is what lets a ring outlive the process that filled it -- restore the    \
   * head/tail positions and the history is already there. Anything else is   \
   * created or truncated, which sizes and zeroes it.                         \
   *                                                                          \
   * The mapping is sized exactly as dp_##name##_create() sizes it, so the    \
   * FILE is `(->mask + 1) * sizeof(type) * 2` bytes -- the MAPPED samples,   \
   * not the capacity. A file is recognised by that size alone, and it does   \
   * not record the capacity: two requests that round to one mapping          \
   * re-attach the same file, and it is the caller who knows how much of it   \
   * was in use.                                                              \
   *                                                                          \
   * @param n_samples Capacity in complex samples, any size from 1 up.        \
   * @param path      File to back the ring with.                             \
   * @param existed   If non-NULL, set to 1 when the file already held a ring \
   *                  of this exact size (its samples are now the ring's).    \
   * @return Initialised buffer, or NULL on failure.                          \
   */                                                                         \
  static inline dp_##name##_t *dp_##name##_create_backed (                    \
      size_t n_samples, const char *path, int *existed)                       \
  {                                                                           \
    size_t mapped = dp_##name##_mapped_for_ (n_samples);                      \
    if (!mapped)                                                              \
      return NULL;                                                            \
    void *handle = NULL;                                                      \
    void *addr = dp__buf_alloc_file (mapped * sizeof (type) * 2, &handle,     \
                                     path, existed);                          \
    if (!addr)                                                                \
      return NULL;                                                            \
    return dp_##name##_wrap_ (addr, n_samples, mapped, handle);               \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Flush a file-backed ring to disk; a no-op for an anonymous one.   \
   *                                                                          \
   * Call it where a CHECKPOINT is taken. Until then the samples live in the  \
   * page cache, so a snapshot written without this names a history a crash   \
   * can still lose.                                                          \
   */                                                                         \
  static inline void dp_##name##_sync (dp_##name##_t *ab)                     \
  {                                                                           \
    dp__buf_sync (ab->data, (ab->mask + 1) * sizeof (type) * 2);              \
  }                                                                           \
                                                                              \
  /** @brief Destroys the buffer and releases virtual memory. */              \
  static inline void dp_##name##_destroy (dp_##name##_t *ab)                  \
  {                                                                           \
    dp__buf_free (ab->data, (ab->mask + 1) * sizeof (type) * 2,               \
                  ab->_handle);                                               \
    free (ab);                                                                \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Non-blocking write to the buffer.                                 \
   *                                                                          \
   * @param ab  Pointer to buffer.                                            \
   * @param src Source data array (n complex samples).                        \
   * @param n   Number of complex samples to write.                           \
   * Nothing is dropped here: the write is REFUSED, whole. @p src is not\
   * read on the refusal path, so the caller still holds every sample and\
   * may retry after the consumer makes room. Samples are lost only if the\
   * caller discards them -- which is what ignoring the return value does.\
   *                                                                          \
   * @p ab->dropped is therefore a count of samples in REFUSED CALLS, not a\
   * count of samples lost: a producer that spins on this until it succeeds\
   * inflates it without losing one (measured: 5,960,438 over a 60,000\
   * sample run). Wait for room if you want it to mean what it sounds like.\
   *                                                                          \
   * @return true if the samples were written, false if the ring had no room\
   *         for all @p n of them and the call was refused.                   \
   */                                                                         \
  JM_FORCEINLINE bool dp_##name##_write (dp_##name##_t *ab,                  \
                                         const type *src, size_t n)          \
  {                                                                           \
    size_t h = DP_LOAD_RLX (&ab->head);                                       \
    size_t t = DP_LOAD_ACQ (&ab->tail);                                       \
    /* n > capacity FIRST, and not only because it can never fit: the room    \
       below is computed from two indices, and if they are ever wrong --      \
       tail past head -- it comes out LARGER than the ring. Believing it      \
       copied past the mapping. consume() now refuses the one way in, but     \
       a memcpy must not depend on that: capacity is already loaded, so       \
       this costs the hot path one compare and no atomic. */                  \
    if (n > ab->capacity || (ab->capacity - (h - t)) < n)                     \
      {                                                                       \
        __atomic_fetch_add (&ab->dropped, n, __ATOMIC_RELAXED);               \
        return false;                                                         \
      }                                                                       \
    memcpy (&ab->data[(h & ab->mask) * 2], src, n * sizeof (type) * 2);       \
    DP_STORE_REL (&ab->head, h + n);                                          \
    return true;                                                              \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Say that no more data is coming.                                  \
   *                                                                          \
   * The producer's half of end-of-stream. Until this exists, a consumer      \
   * cannot tell "the producer is slow" from "the producer has finished" --   \
   * both look like an empty ring -- so dp_##name##_wait() had nothing to do  \
   * but spin forever. Call it once, after the last write.                    \
   *                                                                          \
   * Release ordering: every sample written before this is visible to a       \
   * consumer that observes the flag.                                         \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   */                                                                         \
  static inline void dp_##name##_close (dp_##name##_t *ab)                    \
  {                                                                           \
    __atomic_store_n (&ab->closed, 1, __ATOMIC_RELEASE);                      \
  }                                                                           \
                                                                              \
  /** @brief Non-zero once the producer has called dp_##name##_close(). */    \
  static inline int dp_##name##_closed (const dp_##name##_t *ab)              \
  {                                                                           \
    return __atomic_load_n (&ab->closed, __ATOMIC_ACQUIRE);                   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Blocking wait for a contiguous batch of samples.                  \
   *                                                                          \
   * Because of double-mapping, the returned pointer is guaranteed contiguous \
   * for @p n samples, allowing direct SIMD/AVX processing without copying.   \
   *                                                                          \
   * Returns NULL rather than spinning forever when the wait cannot be     \
   * satisfied, for any of three reasons the caller tells apart with        \
   * dp_##name##_closed(), dp_interrupted(), and @p n against capacity:     \
   *                                                                          \
   * - **end of stream** -- the producer has closed the ring AND fewer than \
   *   @p n samples remain. The tail is drained: whatever is left is less   \
   *   than a batch and no more is coming.                                  \
   * - **interrupted** -- somebody asked this process to stop.              \
   * - **unsatisfiable** -- @p n exceeds the ring's capacity, so no producer\
   *   can ever make it true. This one is a caller bug rather than a state, \
   *   and it is checked FIRST: it used to fall through to the spin and hang\
   *   forever at 100% CPU with nothing to read (doppler#1335). Sizing a    \
   *   block from the producer's chunk rather than from the ->capacity field\
   *   is the way in, and capacity is ROUNDED UP from what was requested,   \
   *   so the bound is not the number the caller passed to create().        \
   *                                                                          \
   * Both checks exist because this used to be an unbounded busy-spin with  \
   * no exit at all: a producer that stopped left the consumer spinning     \
   * forever at 100% CPU, and because the loop read no flag, no signal     \
   * handler could rescue it. See docs/design/io-termination.md.            \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @param n  Minimum samples required.                                      \
   * @return   Pointer to the read-head, or NULL at end of stream or on an  \
   *           interrupt.                                                    \
   */                                                                         \
  static inline type *dp_##name##_wait (dp_##name##_t *ab, size_t n)          \
  {                                                                           \
    size_t h, t;                                                              \
    /* Unsatisfiable by construction -- the ring holds at most `capacity`,  \
       so head - tail can never reach n. Checked before the loop because    \
       the loop has no exit for it. */                                      \
    if (n > ab->capacity)                                                     \
      return NULL;                                                            \
    while (((h = DP_LOAD_ACQ (&ab->head)) - (t = DP_LOAD_RLX (&ab->tail)))    \
           < n)                                                               \
      {                                                                       \
        /* The re-load after observing `closed` is required, not tidy.    \
           close() is a RELEASE store and closed() an ACQUIRE load, so a    \
           consumer that observes the flag is guaranteed to see every write \
           that preceded it -- but only if it looks again. Using the `h`    \
           read before the acquire would discard a final batch the producer \
           had already published.                                           \
                                                                            \
           Narrow enough that no deterministic test reaches it: the branch  \
           needs the consumer to see the flag and NOT yet the data, and if  \
           the write is already visible the loop exits above without coming \
           here at all. Sabotaging it leaves the suite green, which is why  \
           the reasoning is written down rather than left to a test. */     \
        if (dp_##name##_closed (ab))                                          \
          {                                                                   \
            h = DP_LOAD_ACQ (&ab->head);                                      \
            t = DP_LOAD_RLX (&ab->tail);                                      \
            if (h - t < n)                                                    \
              return NULL;                                                    \
            break;                                                            \
          }                                                                   \
        if (dp_interrupted ())                                                \
          return NULL;                                                        \
        DP_SPIN_HINT ();                                                      \
      }                                                                       \
    (void)h;                                                                  \
    return &ab->data[(t & ab->mask) * 2];                                     \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Samples written but not yet consumed.                             \
   *                                                                          \
   * The largest @p n for which dp_##name##_wait() is guaranteed to return    \
   * without spinning. Read from the consumer side: the producer may only     \
   * grow this concurrently, so the value is a lower bound that never goes    \
   * stale in the unsafe direction.                                           \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @return   Number of samples currently readable.                          \
   */                                                                         \
  static inline size_t dp_##name##_available (const dp_##name##_t *ab)        \
  {                                                                           \
    size_t h = DP_LOAD_ACQ (&ab->head);                                       \
    size_t t = DP_LOAD_RLX (&ab->tail);                                       \
    return h - t;                                                             \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Free room, in complex samples -- the producer's view.             \
   *                                                                          \
   * The largest @p n dp_##name##_write() is guaranteed to accept. Read from  \
   * the PRODUCER side: the consumer may only grow it concurrently, so the    \
   * value is a lower bound that never goes stale in the unsafe direction.    \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @return   Samples that can be written without being refused.             \
   */                                                                         \
  static inline size_t dp_##name##_space (const dp_##name##_t *ab)            \
  {                                                                           \
    size_t h = DP_LOAD_RLX (&ab->head);                                       \
    size_t t = DP_LOAD_ACQ (&ab->tail);                                       \
    return ab->capacity - (h - t);                                            \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Write as much of @p src as fits; return how much that was.        \
   *                                                                          \
   * The streaming half of the ring. dp_##name##_write() is all-or-nothing,   \
   * which is right for a frame and wrong for a stream: a chunk larger than   \
   * the free room is refused whole, and one larger than the CAPACITY can     \
   * never be written at all. This takes what fits, so a producer feeds any   \
   * chunk -- larger than the ring included -- by looping, draining between   \
   * calls. A consumer that wants fixed, possibly overlapping frames does     \
   * not write that loop: it hands the ring to the framed face                \
   * (#DECLARE_DP_BUFFER_FRAMES), where dp_##name##_framer_feed is the        \
   * write and dp_##name##_framer_next is the drain, and the hop, the         \
   * bound on what is left over, and the order of the two are the framer's    \
   * to get right:                                                            \
   *                                                                          \
   * @code                                                                    \
   *     dp_f32_framer_t fr;                                                  \
   *     if (dp_f32_framer_init (&fr, ab, nfft, hop) != DP_OK)                \
   *       return 1;                                                          \
   *     while (off < n)                                                      \
   *       {                                                                  \
   *         off += dp_f32_framer_feed_view (&fr, src + off, n - off, 8);     \
   *         const float _Complex *frame;                                     \
   *         while ((frame = dp_f32_framer_next_view (&fr)))                  \
   *           process (frame);                                               \
   *       }                                                                  \
   * @endcode                                                                 \
   *                                                                          \
   * It never touches @c dropped: nothing is refused, so there is nothing to  \
   * count. A return of 0 means the ring is full.                             \
   *                                                                          \
   * @param ab  Pointer to buffer.                                            \
   * @param src Source data array (@p n complex samples).                     \
   * @param n   Complex samples offered.                                      \
   * @return    Complex samples actually written, 0..@p n.                    \
   */                                                                         \
  JM_FORCEINLINE size_t dp_##name##_write_some (dp_##name##_t *ab,            \
                                                const type *src, size_t n)    \
  {                                                                           \
    size_t h     = DP_LOAD_RLX (&ab->head);                                   \
    size_t t     = DP_LOAD_ACQ (&ab->tail);                                   \
    size_t space = ab->capacity - (h - t);                                    \
    if (space > ab->capacity) /* indices corrupt (see write()): stay in */    \
      space = ab->capacity;   /* the mapping whatever they claim       */     \
    if (n > space)                                                            \
      n = space;                                                              \
    if (n == 0)                                                               \
      return 0;                                                               \
    memcpy (&ab->data[(h & ab->mask) * 2], src, n * sizeof (type) * 2);       \
    DP_STORE_REL (&ab->head, h + n);                                          \
    return n;                                                                 \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief The non-blocking dp_##name##_wait(): @p n samples, or NULL.       \
   *                                                                          \
   * Returns the same contiguous, zero-copy pointer wait() does when @p n     \
   * samples are readable, and NULL at once when they are not -- it never     \
   * spins. This is what a SINGLE-THREADED user needs, where wait() would     \
   * deadlock: the same thread that would produce the samples is the one      \
   * waiting for them. Accumulate until a frame is there, then take it:       \
   *                                                                          \
   * @code                                                                    \
   *     dp_f32_write_some (ab, x, n);                                        \
   *     if ((frame = dp_f32_peek (ab, N)))                                   \
   *       { process (frame); dp_f32_consume (ab, N); }                       \
   * @endcode                                                                 \
   *                                                                          \
   * Like wait(), it does not consume: call dp_##name##_consume() with        \
   * however many samples to release, which need not be @p n -- releasing     \
   * fewer is how overlapped frames (hop < frame) are read.                   \
   *                                                                          \
   * NULL here is usually not a failure. Ask dp_##name##_wait_status() when   \
   * the difference between "not yet" and "never" matters.                    \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @param n  Samples required.                                              \
   * @return   Pointer to the read-head, or NULL if fewer than @p n are       \
   *           readable (always, when @p n exceeds capacity).                 \
   */                                                                         \
  JM_FORCEINLINE type *dp_##name##_peek (dp_##name##_t *ab, size_t n)         \
  {                                                                           \
    size_t h = DP_LOAD_ACQ (&ab->head);                                       \
    size_t t = DP_LOAD_RLX (&ab->tail);                                       \
    if (h - t < n)                                                            \
      return NULL;                                                            \
    return &ab->data[(t & ab->mask) * 2];                                     \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Why @p n samples can or cannot be had right now.                  \
   *                                                                          \
   * The one owner of the precedence dp_##name##_wait() applies. Too-large    \
   * is checked first because it is a caller bug whatever the ring holds;     \
   * readable samples win over closed, since a closed ring still drains;      \
   * and closed wins over interrupted, since "no more is coming" is the       \
   * more final of the two. After observing @c closed it looks at the count   \
   * AGAIN, for the reason wait() does: a close() is a release store, so a    \
   * consumer that sees the flag is guaranteed to see every write before      \
   * it -- but only if it looks again.                                        \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @param n  Samples wanted.                                                \
   * @return   A dp_wait_status_t.                                            \
   */                                                                         \
  static inline dp_wait_status_t dp_##name##_wait_status (                    \
      const dp_##name##_t *ab, size_t n)                                      \
  {                                                                           \
    if (n > ab->capacity)                                                     \
      return DP_WAIT_TOO_LARGE;                                               \
    if (dp_##name##_available (ab) >= n)                                      \
      return DP_WAIT_OK;                                                      \
    if (dp_##name##_closed (ab))                                              \
      return dp_##name##_available (ab) >= n ? DP_WAIT_OK : DP_WAIT_CLOSED;   \
    if (dp_interrupted ())                                                    \
      return DP_WAIT_INTERRUPTED;                                             \
    return DP_WAIT_PENDING;                                                   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Empty the ring and reopen it.                                     \
   *                                                                          \
   * Both positions return to zero and @c closed is cleared, so a ring that   \
   * reached end of stream can carry the next one. @c dropped is a lifetime   \
   * count and is kept. NOT safe against a concurrent producer or consumer:   \
   * it writes both sides' indices, so both sides must be quiescent -- it is  \
   * for the single-threaded user and for between-runs.                       \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   */                                                                         \
  static inline void dp_##name##_reset (dp_##name##_t *ab)                    \
  {                                                                           \
    DP_STORE_REL (&ab->head, 0);                                              \
    DP_STORE_REL (&ab->tail, 0);                                              \
    __atomic_store_n (&ab->closed, 0, __ATOMIC_RELEASE);                      \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Releases @p n samples after processing is complete.               \
   *                                                                          \
   * Refuses, releasing NOTHING, when @p n exceeds dp_##name##_available().   \
   * Past that the tail overtakes the head and every later count is wrong --  \
   * space() comes out larger than the ring -- so the bound is what keeps     \
   * the two indices a description of the ring at all. A caller that          \
   * releases only what wait() or peek() lent never meets it, and may         \
   * ignore the return.                                                       \
   *                                                                          \
   * The bound reads the producer's index. That costs nothing measurable,     \
   * one thread or two: the consumer's preceding wait() or peek() has just    \
   * loaded the same line (docs/design/ring-buffer-measurements.md).          \
   *                                                                          \
   * @param ab Pointer to buffer.                                             \
   * @param n  Samples to release; 0 is a no-op.                              \
   * @return DP_OK, or DP_ERR_INVALID if @p n exceeds what is readable.       \
   */                                                                         \
  static inline int dp_##name##_consume (dp_##name##_t *ab, size_t n)         \
  {                                                                           \
    size_t h = DP_LOAD_ACQ (&ab->head);                                       \
    size_t t = DP_LOAD_RLX (&ab->tail);                                       \
    if (n > h - t)                                                            \
      return DP_ERR_INVALID;                                                  \
    DP_STORE_REL (&ab->tail, t + n);                                          \
    return DP_OK;                                                             \
  }

/* -------------------------------------------------------------------------
 * The element-typed face
 * ---------------------------------------------------------------------- */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
/** @brief Compile-time check that one @p elem spans exactly two @p type
 *  scalars (a complex sample over its stored I/Q pair). @p tag names the
 *  pre-C11 typedef and is unused here. */
#define DP_ASSERT_2X(tag, elem, type)                                         \
  _Static_assert (sizeof (elem) == 2 * sizeof (type),                         \
                  "view element must span two stored scalars")
#else
/** @brief Compile-time check that one @p elem spans exactly two @p type
 *  scalars; pre-C11 form, a typedef `dp_assert_2x_<tag>` whose array size
 *  goes negative on failure. */
#define DP_ASSERT_2X(tag, elem, type)                                         \
  typedef char dp_assert_2x_##tag[sizeof (elem) == 2 * sizeof (type) ? 1 : -1]
#endif

/**
 * @def DECLARE_DP_BUFFER_VIEW(name, type, elem)
 * @brief Declares the element-typed face of the @p name ring.
 *
 * The ring stores SCALARS (`type *data`, two per complex sample); a caller
 * that thinks in samples -- the Python binding above all -- wants one
 * ELEMENT per sample. `dp_<name>_wait_view()`, `_peek_view()`,
 * `_write_view()` and `_write_some_view()` are the same four calls
 * addressed that way. Each is a cast and nothing else: every count in this
 * header is already in samples, so no length arithmetic is introduced that
 * could disagree with the scalar face, and the view stays zero-copy.
 *
 * Siblings rather than a change to the scalar face, because the scalar face
 * is what every C consumer addresses. One macro rather than three pairs,
 * because a cast written three times is three places for the element type
 * to drift -- which is what doppler#1346 was.
 *
 * It is instantiated by the header that owns the element type
 * (`f32_buffer/f32_buffer_core.h` and its two siblings), not here: the
 * complex element is spelled through the portability header those include,
 * and this file stays free of it.
 *
 * @param name  Ring instance suffix, as passed to #DECLARE_DP_BUFFER.
 * @param type  Stored scalar type (`float`, `int16_t`, ...).
 * @param elem  Element type spanning exactly two scalars.
 *
 * @code
 * dp_f32_t *ab = dp_f32_create (1024);
 * float _Complex x[4] = { 1, 2, 3, 4 };
 * dp_f32_write_some_view (ab, x, 4);              // 4 samples
 * float _Complex *v = dp_f32_peek_view (ab, 4);   // 4 samples, not 8 floats
 * dp_f32_consume (ab, 4);
 * dp_f32_destroy (ab);
 * @endcode
 */
#define DECLARE_DP_BUFFER_VIEW(name, type, elem)                              \
                                                                              \
  DP_ASSERT_2X (name, elem, type);                                            \
                                                                              \
  static inline elem *dp_##name##_wait_view (dp_##name##_t *ab, size_t n)     \
  {                                                                           \
    return (elem *)dp_##name##_wait (ab, n);                                  \
  }                                                                           \
                                                                              \
  static inline elem *dp_##name##_peek_view (dp_##name##_t *ab, size_t n)     \
  {                                                                           \
    return (elem *)dp_##name##_peek (ab, n);                                  \
  }                                                                           \
                                                                              \
  static inline bool dp_##name##_write_view (dp_##name##_t *ab,               \
                                             const elem *src, size_t n)       \
  {                                                                           \
    return dp_##name##_write (ab, (const type *)src, n);                      \
  }                                                                           \
                                                                              \
  static inline size_t dp_##name##_write_some_view (                          \
      dp_##name##_t *ab, const elem *src, size_t n)                           \
  {                                                                           \
    return dp_##name##_write_some (ab, (const type *)src, n);                 \
  }

/* -------------------------------------------------------------------------
 * The framed face
 * ---------------------------------------------------------------------- */

/** @brief FourCC of a framer snapshot (see dp_<name>_framer_state_bytes). */
#define DP_FRAMER_STATE_MAGIC DP_FOURCC ('F', 'R', 'M', 'R')
/** @brief Layout version of a framer snapshot. */
#define DP_FRAMER_STATE_VERSION 1u

/**
 * @brief Byte offset of the @c written counter in a framer snapshot.
 *
 * The layout is `[hdr][live][sizeof sample][frame_n - 1 samples]`
 * then the counters `written`, `frames`, `hop` (see
 * dp_<name>_framer_state_bytes). A test that corrupts a counter on purpose
 * names the offset here rather than restating the arithmetic, so the layout
 * has one declaration.
 *
 * @param sample_t  Scalar sample type (@c float, @c double, @c int16_t).
 * @param frame_n   Samples per frame.
 */
#define DP_FRAMER_STATE_WRITTEN_OFFSET(sample_t, frame_n)                     \
  (sizeof (dp_state_hdr_t) + 2 * sizeof (uint64_t)                            \
   + ((frame_n) - 1) * 2 * sizeof (sample_t))

/* A stamped face is DEFINED in the includer's translation unit. clang warns
 * about any unused static function defined in the MAIN file -- inline or not
 * -- so a program that stamps the framed face in a .c file and calls some of
 * it would be warned about the rest. The typed headers stamp it in a header,
 * where no compiler warns; this keeps a .c that stamps it quiet too. */
#if defined(__GNUC__) || defined(__clang__)
/** @brief Marks a stamped static function as possibly unused. */
#define DP_BUFFER_UNUSED __attribute__ ((unused))
#else
/** @brief Marks a stamped static function as possibly unused; empty on
 *  compilers without `__attribute__((unused))`. */
#define DP_BUFFER_UNUSED
#endif

/**
 * @def DECLARE_DP_BUFFER_FRAMES(name, type, elem)
 * @brief Declares the framed face of the @p name ring: any chunk in, fixed
 *        (and optionally overlapping) frames out.
 *
 * The ring is a transport; this is what a block processor wants on top of it.
 * A consumer of N-sample frames at hop H used to write the same loop -- write
 * what fits, peek N, process, consume H -- and some wrote it against the
 * ring's @c head, @c tail and @c mask. The framer is that loop, once:
 * @c framer_feed and @c framer_next are the write and
 * the drain, @c framer_flush ends a stream, and the snapshot
 * triplet makes the carry resumable. The output is a function of the INPUT
 * STREAM and not of how it was split into chunks.
 *
 * It is a sibling of DECLARE_DP_BUFFER_VIEW rather than part of
 * DECLARE_DP_BUFFER, so a ring that does not frame (telemetry's) is unchanged.
 * Single-threaded: the framer owns its ring exclusively, on both sides.
 *
 * @param name  Ring instance suffix, as passed to #DECLARE_DP_BUFFER.
 * @param type  Stored scalar type.
 * @param elem  Element type spanning exactly two scalars.
 *
 * @code
 * DECLARE_DP_BUFFER_FRAMES (f32, float, float _Complex)
 *
 * int main (void)
 * {
 *   dp_f32_t *ring = dp_f32_create (4 * 8);
 *   dp_f32_framer_t fr;
 *   if (!ring || dp_f32_framer_init (&fr, ring, 8, 4) != DP_OK)
 *     return 1;                                  // 8-sample frames, hop 4
 *   float _Complex x[12] = { 0 };
 *   size_t used = dp_f32_framer_feed_view (&fr, x, 12, 2);
 *   int rows = 0;
 *   while (dp_f32_framer_next_view (&fr))
 *     rows++;                                    // 12 samples: frames at 0, 4
 *   dp_f32_destroy (ring);
 *   return used > 0 && rows == 2 ? 0 : 1;
 * }
 * @endcode
 */
#define DECLARE_DP_BUFFER_FRAMES(name, type, elem)                            \
  DP_ASSERT_2X (name##_frames, elem, type);                                   \
                                                                              \
  /** @brief The framed face of a ring: its stream state. */                  \
  typedef struct                                                              \
  {                                                                           \
    dp_##name##_t *ring; /**< The ring, owned EXCLUSIVELY by this framer. */  \
    size_t frame_n;      /**< Samples per frame. */                           \
    size_t hop;          /**< Samples between frame starts. */                \
    size_t owed;         /**< Hop of the last frame handed out, unretired. */ \
    uint64_t written;    /**< Samples fed since the stream began. */          \
    uint64_t frames;     /**< Frames handed out since the stream began. */    \
  } dp_##name##_framer_t;                                                     \
                                                                              \
  /**                                                                         \
   * @brief Bind a framer to an EMPTY ring.                                   \
   *                                                                          \
   * The framer owns the ring from here on: nothing else may write to it, peek \
   * it or consume it. That exclusivity is what lets dp_##name##_framer_feed  \
   * be the only write path, and the bound it enforces (below) be a fact rather \
   * than a hope.                                                             \
   *                                                                          \
   * @param fr       Framer to initialise.                                    \
   * @param ring     An empty ring of capacity at least @p frame_n.           \
   * @param frame_n  Samples per frame (>= 1).                                \
   * @param hop      Samples between frame starts: 1 <= hop <= frame_n. Frame k \
   *                 covers stream samples [k*hop, k*hop + frame_n).          \
   * @return DP_OK, or DP_ERR_INVALID on a bad argument or a non-empty ring.  \
   *         On DP_ERR_INVALID @p fr is NOT written: do not use it. The result \
   *         must be checked (the compiler warns if it is dropped).          \
   */                                                                         \
  static inline DP_BUFFER_UNUSED DP_NODISCARD int                             \
  dp_##name##_framer_init (dp_##name##_framer_t *fr, dp_##name##_t *ring,     \
                           size_t frame_n, size_t hop)                        \
  {                                                                           \
    if (!fr || !ring || hop == 0 || hop > frame_n || frame_n > ring->capacity \
        || dp_##name##_available (ring) != 0)                                 \
      return DP_ERR_INVALID;                                                  \
    fr->ring = ring;                                                          \
    fr->frame_n = frame_n;                                                    \
    fr->hop = hop;                                                            \
    fr->owed = 0;                                                             \
    fr->written = 0;                                                          \
    fr->frames = 0;                                                           \
    return DP_OK;                                                             \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Frames a drain yields in all once @p n more samples are fed,      \
   *        however many feed/drain rounds that takes.                        \
   *                                                                          \
   * The stream-level count: the carry already buffered plus @p n new         \
   * samples, cut into frames of frame_n at the hop. Unlike                   \
   * dp_##name##_framer_frames_for it is NOT capped by the ring's room,       \
   * because a caller that loops -- feed what fits, drain, feed the rest      \
   * -- is not limited by one feed, and the frames are a function of the      \
   * stream, not of how it was cut. This is the bound a consumer sizes        \
   * its output by (the spectrogram's rows_for). The sample count it cuts,    \
   * the carry plus @p n, saturates at SIZE_MAX rather than wrapping, so      \
   * an @p n near SIZE_MAX counts as SIZE_MAX samples.                        \
   *                                                                          \
   * @param fr  Framer.                                                       \
   * @param n   Samples about to be offered.                                  \
   * @return Frames the stream yields once all @p n have been fed.            \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_frames_in (const dp_##name##_framer_t *fr, size_t n)     \
  {                                                                           \
    size_t held = dp_##name##_available (fr->ring) - fr->owed;                \
    size_t avail = n > SIZE_MAX - held ? SIZE_MAX : held + n;                 \
    return avail >= fr->frame_n ? (avail - fr->frame_n) / fr->hop + 1 : 0;    \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Retire the hop owed for the frame last handed out.                \
   *                                                                          \
   * dp_##name##_framer_next retires it lazily, so the pointer it returned    \
   * stays valid until the next call. Call this when the pointer is no longer \
   * needed and the ring must read as drained: dp_##name##_framer_feed and    \
   * dp_##name##_framer_flush do.                                             \
   */                                                                         \
  static inline DP_BUFFER_UNUSED void                                         \
  dp_##name##_framer_settle (dp_##name##_framer_t *fr)                        \
  {                                                                           \
    if (fr->owed)                                                             \
      {                                                                       \
        dp_##name##_consume (fr->ring, fr->owed);                             \
        fr->owed = 0;                                                         \
      }                                                                       \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief The next frame, or NULL when fewer than a frame is buffered.      \
   *                                                                          \
   * Zero-copy: a pointer into the ring, contiguous across the wrap (the double \
   * mapping), valid until the next framer call. Never blocks.                \
   */                                                                         \
  static inline DP_BUFFER_UNUSED type *                                       \
  dp_##name##_framer_next (dp_##name##_framer_t *fr)                          \
  {                                                                           \
    dp_##name##_framer_settle (fr);                                           \
    type *p = dp_##name##_peek (fr->ring, fr->frame_n);                       \
    if (p)                                                                    \
      {                                                                       \
        fr->owed = fr->hop;                                                   \
        fr->frames++;                                                         \
      }                                                                       \
    return p;                                                                 \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Write input, only as far as the frames it yields fit the caller.  \
   *                                                                          \
   * The one write path. It takes at most the samples that make the buffered  \
   * total yield no more than @p max_frames frames, so the caller can always  \
   * drain what this admits into the room it has for output -- and, because the \
   * frames it declines to admit are never parked here, **after the caller has \
   * drained, fewer than frame_n samples are left**. That bound makes the     \
   * carry fixed-size, and so serializable (see                               \
   * dp_##name##_framer_state_bytes).                                         \
   *                                                                          \
   * @param fr          Framer.                                               \
   * @param in          Samples (scalar face: two @c type per sample).        \
   * @param n           Samples offered.                                      \
   * @param max_frames  Frames the caller has room for.                       \
   * @return Samples taken, 0..n. A short return is not a loss: the caller    \
   *         keeps the rest and offers it again after draining.               \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed (dp_##name##_framer_t *fr, const type *in, size_t n, \
                           size_t max_frames)                                 \
  {                                                                           \
    dp_##name##_framer_settle (fr);                                           \
    size_t avail = dp_##name##_available (fr->ring);                          \
    size_t room = n;                                                          \
    size_t span;                                                              \
    /* max_frames hops past one frame, when that fits: both checked. */       \
    if (dp_size_mul (max_frames, fr->hop, &span)                              \
        && dp_size_add (span, fr->frame_n, &span))                            \
      {                                                                       \
        /* Largest buffered total that still yields <= max_frames frames. */  \
        size_t a_max = span - 1;                                              \
        room = a_max > avail ? a_max - avail : 0;                             \
      }                                                                       \
    if (n > room)                                                             \
      n = room;                                                               \
    n = dp_##name##_write_some (fr->ring, in, n);                             \
    fr->written += n;                                                         \
    return n;                                                                 \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Frames feed(@p n, SIZE_MAX) followed by a drain would yield.      \
   *                                                                          \
   * Exact, including the limit the ring puts on the write: feed() takes only \
   * what fits once the owed hop is retired, so an @p n larger than that room \
   * counts only the samples that would be accepted (ring capacity 8, frame 8, \
   * hop 4: frames_for(100) is 1, not 24), and an @p n near SIZE_MAX cannot   \
   * wrap. With a smaller @c max_frames, feed() yields the lesser of that and \
   * this.                                                                    \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_frames_for (const dp_##name##_framer_t *fr, size_t n)    \
  {                                                                           \
    size_t held = dp_##name##_available (fr->ring) - fr->owed;                \
    size_t room = fr->ring->capacity - held;                                  \
    return dp_##name##_framer_frames_in (fr, n < room ? n : room);            \
  }                                                                           \
                                                                              \
  /** @brief Samples fed that no handed-out frame has covered yet. */         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_pending (const dp_##name##_framer_t *fr)                 \
  {                                                                           \
    uint64_t covered                                                          \
        = fr->frames ? (fr->frames - 1) * fr->hop + fr->frame_n : 0;          \
    return (size_t)(fr->written - covered);                                   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief The samples of the frame still being gathered, in place.          \
                                                                              \
   * For a consumer that can start on a frame before it is whole. The pointer \
   * is the start of the next frame: frame sample i is at the same offset i   \
   * here and in the frame dp_##name##_framer_next will return, so work done  \
   * on a prefix is work done on the frame. Retires the hop owed for the last \
   * frame, as the next feed would; takes nothing and changes no count.       \
                                                                              \
   * @param fr  Framer.                                                       \
   * @param n   Set to the samples held, at most frame_n once drained.        \
   * @return The first held sample, contiguous across the wrap, valid until   \
   *         the next framer call.                                            \
   */                                                                         \
  static inline DP_BUFFER_UNUSED const type *                                 \
  dp_##name##_framer_held (dp_##name##_framer_t *fr, size_t *n)               \
  {                                                                           \
    dp_##name##_framer_settle (fr);                                           \
    *n = dp_##name##_available (fr->ring);                                    \
    return dp_##name##_peek (fr->ring, *n);                                   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Take whole frames only: what completes at most @p max_frames      \
   *        frames, and nothing of the frame after them.                      \
   *                                                                          \
   * feed() with the same @p max_frames bounds the FRAMES it yields, but      \
   * admits up to hop - 1 samples of the next one as carry. A caller that     \
   * may stop short of its input and must stop on a frame boundary -- a       \
   * detector or acq whose result room is spent -- feeds with this. It takes  \
   * the samples that bring the buffered total to exactly the end of frame    \
   * @p max_frames, counting the frames already buffered, and so never part   \
   * of frame @p max_frames + 1. @p max_frames 0 takes nothing; one whose     \
   * sample count would overflow is uncapped, and this is then feed().        \
   *                                                                          \
   * @code                                                                    \
   * DECLARE_DP_BUFFER_FRAMES (f32, float, float _Complex)                    \
   *                                                                          \
   * int main (void)                                                          \
   * {                                                                        \
   *   dp_f32_t *ring = dp_f32_create (32);                                   \
   *   dp_f32_framer_t fr;                                                    \
   *   if (!ring || dp_f32_framer_init (&fr, ring, 8, 8) != DP_OK)            \
   *     return 1;                                                            \
   *   float _Complex x[20] = { 0 };                                          \
   *   size_t whole = dp_f32_framer_feed_frames_view (&fr, x, 20, 2); // 16   \
   *   dp_f32_framer_reset (&fr);                                             \
   *   size_t plain = dp_f32_framer_feed_view (&fr, x, 20, 2); // 20: + 4     \
   *   dp_f32_destroy (ring);                                                 \
   *   return whole == 16 && plain == 20 ? 0 : 1;                             \
   * }                                                                        \
   * @endcode                                                                 \
   *                                                                          \
   * @return Samples taken, 0..@p n.                                          \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed_frames (dp_##name##_framer_t *fr, const type *in,   \
                                  size_t n, size_t max_frames)                \
  {                                                                           \
    if (max_frames == 0)                                                      \
      return 0;                                                               \
    dp_##name##_framer_settle (fr);                                           \
    size_t end;                                                               \
    if (dp_size_mul (max_frames - 1, fr->hop, &end)                           \
        && dp_size_add (end, fr->frame_n, &end))                              \
      {                                                                       \
        size_t held = dp_##name##_available (fr->ring);                       \
        size_t room = end > held ? end - held : 0;                            \
        if (n > room)                                                         \
          n = room;                                                           \
      }                                                                       \
    return dp_##name##_framer_feed (fr, in, n, max_frames);                   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Take all of @p n if it is carry -- if it completes no frame,      \
   *        counting the carry already held -- or none of it.                 \
   *                                                                          \
   * The rule at a stop. Once a caller can take no more frames, the rest of   \
   * its input is kept only if it cannot complete one; otherwise it is left   \
   * whole to the caller, so a push that stops short stops on a frame         \
   * boundary and never part-way into a frame it cannot report. feed() with   \
   * no room takes the PREFIX that completes no frame, which is not this.     \
   *                                                                          \
   * @code                                                                    \
   * DECLARE_DP_BUFFER_FRAMES (f32, float, float _Complex)                    \
   *                                                                          \
   * int main (void)                                                          \
   * {                                                                        \
   *   dp_f32_t *ring = dp_f32_create (32);                                   \
   *   dp_f32_framer_t fr;                                                    \
   *   if (!ring || dp_f32_framer_init (&fr, ring, 8, 8) != DP_OK)            \
   *     return 1;                                                            \
   *   float _Complex x[8] = { 0 };                                           \
   *   size_t kept = dp_f32_framer_feed_carry_view (&fr, x, 5); // 5          \
   *   size_t left = dp_f32_framer_feed_carry_view (&fr, x, 3); // 0: 5+3     \
   *   dp_f32_destroy (ring);                                                 \
   *   return kept == 5 && left == 0 ? 0 : 1;                                 \
   * }                                                                        \
   * @endcode                                                                 \
   *                                                                          \
   * @return @p n, or 0.                                                      \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed_carry (dp_##name##_framer_t *fr, const type *in,    \
                                 size_t n)                                    \
  {                                                                           \
    return dp_##name##_framer_frames_for (fr, n) == 0                         \
               ? dp_##name##_framer_feed (fr, in, n, 0)                       \
               : 0;                                                           \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Has every frame the buffered samples make been handed out?        \
   *                                                                          \
   * True when fewer than frame_n samples remain once the owed hop is retired, \
   * i.e. dp_##name##_framer_next would return NULL. This is the precondition \
   * of flush() and of the snapshot: feed() leaves the framer this way only   \
   * after the caller has drained it.                                         \
   */                                                                         \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_drained (const dp_##name##_framer_t *fr)                 \
  {                                                                           \
    return dp_##name##_available (fr->ring) - fr->owed < fr->frame_n;         \
  }                                                                           \
                                                                              \
  /** @brief Forget the stream: empty the ring and restart at sample 0. */    \
  static inline DP_BUFFER_UNUSED void                                         \
  dp_##name##_framer_reset (dp_##name##_framer_t *fr)                         \
  {                                                                           \
    dp_##name##_reset (fr->ring);                                             \
    fr->owed = 0;                                                             \
    fr->written = 0;                                                          \
    fr->frames = 0;                                                           \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief End the stream: emit the one zero-padded row it still owes, if any. \
   *                                                                          \
   * The row sits on the hop grid -- row k starts at k*hop, never at the first \
   * uncovered sample -- so the last row of a stream is the row a one-shot run \
   * over the zero-padded input would have produced. It is emitted if and only \
   * if it holds at least one sample no earlier frame covered; otherwise the  \
   * stream is already complete and this returns 0. Either way the framer then \
   * restarts at sample 0, so a second flush returns 0.                       \
   *                                                                          \
   * The framer must be DRAINED: frames still buffered are rows the caller has \
   * not taken, and flushing over them would lose them. That is refused, not  \
   * assumed -- see dp_##name##_framer_drained.                               \
   *                                                                          \
   * @param fr   Framer, drained.                                             \
   * @param row  Room for @c frame_n samples (two @c type each); the row is   \
   *             COPIED here, so it outlives the reset.                       \
   * @return 1 if @p row was written; 0 if nothing was pending (the stream is \
   *         over and the framer restarted); DP_ERR_INVALID, with nothing     \
   *         changed, if whole frames are still buffered -- call              \
   *         dp_##name##_framer_next until it returns NULL, then flush again. \
   */                                                                         \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_flush (dp_##name##_framer_t *fr, type *row)              \
  {                                                                           \
    dp_##name##_framer_settle (fr);                                           \
    if (!dp_##name##_framer_drained (fr))                                     \
      return DP_ERR_INVALID;                                                  \
    int emit = dp_##name##_framer_pending (fr) != 0;                          \
    if (emit)                                                                 \
      {                                                                       \
        size_t live = dp_##name##_available (fr->ring);                       \
        memcpy (row, dp_##name##_peek (fr->ring, live),                       \
                live * 2 * sizeof (type));                                    \
        memset (row + live * 2, 0, (fr->frame_n - live) * 2 * sizeof (type)); \
      }                                                                       \
    dp_##name##_framer_reset (fr);                                            \
    return emit;                                                              \
  }                                                                           \
                                                                              \
                                                                              \
  /**                                                                         \
   * @brief Bytes of a framer snapshot -- a function of the SHAPE alone.      \
   *                                                                          \
   * `[hdr][u64 live][u64 sizeof(type)][(frame_n - 1) samples]`               \
   * `[u64 written][u64 frames][u64 hop]`. The                                 \
   * sample region is always frame_n - 1 slots, whatever is buffered, because \
   * dp_state_validate() requires the blob's size to equal the RECEIVER's     \
   * state_bytes: a blob sized by current fill would be refused by a fresh    \
   * framer. frame_n - 1 suffices because the framer never holds a full frame \
   * once drained. No ring positions are stored, so the snapshot is independent \
   * of how the ring happens to be mapped. The hop is stored because the size \
   * does not carry it: a framer of the same frame_n and a different hop would \
   * otherwise accept a snapshot whose counters mean something else. The same \
   * goes for the sample type: the magic is shared by every instantiation, so \
   * the size alone cannot tell them apart (f64 at frame 5, f32 at frame 9    \
   * and i16 at frame 17 are all the same number of bytes), and a double blob \
   * would restore into an f32 framer as reinterpreted samples. The element   \
   * size is therefore stored and checked (frame_n needs no field: for one   \
   * type the size fixes it).                                                \
   */                                                                         \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_state_bytes (const dp_##name##_framer_t *fr)             \
  {                                                                           \
    return sizeof (dp_state_hdr_t) + 2 * sizeof (uint64_t)                    \
           + (fr->frame_n - 1) * 2 * sizeof (type) + 3 * sizeof (uint64_t);   \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Snapshot the carry. The framer must be drained (see               \
   *        dp_##name##_framer_drained); any unretired hop is excluded, so the \
   *        snapshot is the settled state.                                    \
   *                                                                          \
   * A snapshot that cannot be taken is not truncated: get_state returns      \
   * nothing, so the blob is ZEROED, which no framer accepts (its magic is    \
   * wrong, and dp_##name##_framer_set_state returns DP_ERR_INVALID). Check   \
   * dp_##name##_framer_drained first.                                        \
   */                                                                         \
  static inline DP_BUFFER_UNUSED void                                         \
  dp_##name##_framer_get_state (const dp_##name##_framer_t *fr, void *blob)   \
  {                                                                           \
    size_t total = dp_##name##_framer_state_bytes (fr);                       \
    if (!dp_##name##_framer_drained (fr))                                     \
      {                                                                       \
        memset (blob, 0, total);                                              \
        return;                                                               \
      }                                                                       \
    DP_GET_OPEN (DP_FRAMER_STATE_MAGIC, DP_FRAMER_STATE_VERSION, total);      \
    size_t t = DP_LOAD_RLX (&fr->ring->tail) + fr->owed;                      \
    size_t live = dp_##name##_available (fr->ring) - fr->owed;                \
    dp_w_u64 (&_w, live);                                                     \
    dp_w_u64 (&_w, sizeof (type));                                            \
    dp_w_bytes (&_w, &fr->ring->data[(t & fr->ring->mask) * 2],               \
                live * 2 * sizeof (type));                                    \
    /* The unused slots are written, as zeros: a byte get_state leaves alone is \
       a byte of the caller's heap shipped in the blob (doppler#1471). */     \
    dp_w_zeros (&_w, (fr->frame_n - 1 - live) * 2 * sizeof (type));           \
    dp_w_u64 (&_w, fr->written);                                              \
    dp_w_u64 (&_w, fr->frames);                                               \
    dp_w_u64 (&_w, fr->hop);                                                  \
  }                                                                           \
                                                                              \
  /* Every refusal a snapshot can earn, in ONE place: set_state applies what  \
     this accepts and state_frames reports it, so the two cannot disagree on  \
     which blobs are snapshots. Reads, never writes. */                       \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_check_state_ (const dp_##name##_framer_t *fr,            \
                                   const void *blob, uint64_t *live,          \
                                   const void **src, uint64_t *written,       \
                                   uint64_t *frames)                          \
  {                                                                           \
    size_t want = dp_##name##_framer_state_bytes (fr);                        \
    DP_SET_OPEN (DP_FRAMER_STATE_MAGIC, DP_FRAMER_STATE_VERSION, want);       \
    *live = dp_r_u64 (&_r);                                                   \
    uint64_t elem_bytes = dp_r_u64 (&_r);                                     \
    *src = dp_r_reserve (&_r, (fr->frame_n - 1) * 2 * sizeof (type));         \
    *written = dp_r_u64 (&_r);                                                \
    *frames = dp_r_u64 (&_r);                                                 \
    uint64_t hop = dp_r_u64 (&_r);                                            \
    /* Frames retired exactly frames*hop samples, so what remains is written  \
       minus that, and a drained framer holds fewer than a frame. Once a      \
       frame has been handed out it also holds at least frame_n - hop: the    \
       last frame covered frame_n samples and only its hop was retired.       \
       Anything else is a corrupt blob, not a snapshot. */                    \
    if (_r.err || elem_bytes != sizeof (type) || hop != fr->hop               \
        || *live > fr->frame_n - 1                                            \
        || (*frames && *live < fr->frame_n - fr->hop)                         \
        || *frames > UINT64_MAX / fr->hop                                     \
        || *written < *frames * fr->hop                                       \
        || *written - *frames * fr->hop != *live)                             \
      return DP_ERR_INVALID;                                                  \
    return DP_OK;                                                             \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief The frames a snapshot records, without restoring it: what lets    \
   *        a composition check its own position against its child's          \
   *        before it writes anything.                                        \
   *                                                                          \
   * DP_OK exactly when dp_##name##_framer_set_state would accept @p blob,    \
   * and DP_ERR_INVALID exactly when it would refuse it: both read it         \
   * through one check. Changes nothing, @p frames included, on a refusal.    \
   *                                                                          \
   * @code                                                                    \
   * DECLARE_DP_BUFFER_FRAMES (f32, float, float _Complex)                    \
   *                                                                          \
   * int main (void)                                                          \
   * {                                                                        \
   *   dp_f32_t *ring = dp_f32_create (32);                                   \
   *   dp_f32_framer_t fr;                                                    \
   *   if (!ring || dp_f32_framer_init (&fr, ring, 8, 8) != DP_OK)            \
   *     return 1;                                                            \
   *   float _Complex x[20] = { 0 };                                          \
   *   dp_f32_framer_feed_view (&fr, x, 20, 2);                               \
   *   while (dp_f32_framer_next_view (&fr))                                  \
   *     ;                                           // 2 frames, 4 carried   \
   *   unsigned char blob[512];                                               \
   *   uint64_t frames = 0;                                                   \
   *   if (dp_f32_framer_state_bytes (&fr) > sizeof blob)                     \
   *     return 1;                                                            \
   *   dp_f32_framer_get_state (&fr, blob);                                   \
   *   int ok = dp_f32_framer_state_frames (&fr, blob, &frames); // 2         \
   *   dp_f32_destroy (ring);                                                 \
   *   return ok == DP_OK && frames == 2 ? 0 : 1;                             \
   * }                                                                        \
   * @endcode                                                                 \
   *                                                                          \
   * @return DP_OK, or DP_ERR_INVALID.                                        \
   */                                                                         \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_state_frames (const dp_##name##_framer_t *fr,            \
                                   const void *blob, uint64_t *frames)        \
  {                                                                           \
    uint64_t live, written, f;                                                \
    const void *src;                                                          \
    int rc = dp_##name##_framer_check_state_ (fr, blob, &live, &src,          \
                                              &written, &f);                  \
    if (rc == DP_OK)                                                          \
      *frames = f;                                                            \
    return rc;                                                                \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief The samples a snapshot holds that no handed-out frame has         \
   *        covered: dp_##name##_framer_pending() of the framer it would      \
   *        restore, read without restoring it.                               \
   *                                                                          \
   * With dp_##name##_framer_state_frames(), what lets a composition that     \
   * counts its position as framed samples plus the carry                     \
   * (dp_correlator_position()) check a child's blob against its own before it       \
   * writes anything. Accepts exactly the blobs                               \
   * dp_##name##_framer_set_state() accepts, through the same check, and      \
   * changes nothing, @p pending included, on a refusal.                      \
   *                                                                          \
   * @code                                                                    \
   * DECLARE_DP_BUFFER_FRAMES (f32, float, float _Complex)                    \
   *                                                                          \
   * int main (void)                                                          \
   * {                                                                        \
   *   dp_f32_t *ring = dp_f32_create (32);                                   \
   *   dp_f32_framer_t fr;                                                    \
   *   if (!ring || dp_f32_framer_init (&fr, ring, 8, 4) != DP_OK)            \
   *     return 1;                                                            \
   *   float _Complex x[22] = { 0 };                                          \
   *   dp_f32_framer_feed_view (&fr, x, 22, 4);                               \
   *   while (dp_f32_framer_next_view (&fr))                                  \
   *     ;                       // 4 overlapping frames cover 20 of 22       \
   *   unsigned char blob[512];                                               \
   *   uint64_t pending = 0;                                                  \
   *   if (dp_f32_framer_state_bytes (&fr) > sizeof blob)                     \
   *     return 1;                                                            \
   *   dp_f32_framer_get_state (&fr, blob);                                   \
   *   int ok = dp_f32_framer_state_pending (&fr, blob, &pending); // 2       \
   *   int same = pending == dp_f32_framer_pending (&fr);                     \
   *   dp_f32_destroy (ring);                                                 \
   *   return ok == DP_OK && pending == 2 && same ? 0 : 1;                    \
   * }                                                                        \
   * @endcode                                                                 \
   *                                                                          \
   * @return DP_OK, or DP_ERR_INVALID.                                        \
   */                                                                         \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_state_pending (const dp_##name##_framer_t *fr,           \
                                    const void *blob, uint64_t *pending)      \
  {                                                                           \
    uint64_t live, written, f;                                                \
    const void *src;                                                          \
    int rc = dp_##name##_framer_check_state_ (fr, blob, &live, &src,          \
                                              &written, &f);                  \
    if (rc == DP_OK)                                                          \
      *pending = written - (f ? (f - 1) * fr->hop + fr->frame_n : 0);         \
    return rc;                                                                \
  }                                                                           \
                                                                              \
  /**                                                                         \
   * @brief Restore a snapshot into a framer of the same shape.               \
   * @return DP_OK, or DP_ERR_INVALID: wrong shape, sample type or magic, or  \
   *         counters that disagree with the buffered samples. Nothing is     \
   *         changed on failure.                                              \
   */                                                                         \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_set_state (dp_##name##_framer_t *fr, const void *blob)   \
  {                                                                           \
    uint64_t live, written, frames;                                           \
    const void *src;                                                          \
    int rc = dp_##name##_framer_check_state_ (fr, blob, &live, &src,          \
                                              &written, &frames);             \
    if (rc != DP_OK)                                                          \
      return rc;                                                              \
    dp_##name##_framer_reset (fr);                                            \
    dp_##name##_write_some (fr->ring, (const type *)src, (size_t)live);       \
    fr->written = written;                                                    \
    fr->frames = frames;                                                      \
    return DP_OK;                                                             \
  }                                                                           \
                                                                              \
  /* The element face: one ELEMENT per sample, as the VIEW macro does. */     \
  static inline DP_BUFFER_UNUSED elem *                                       \
  dp_##name##_framer_next_view (dp_##name##_framer_t *fr)                     \
  {                                                                           \
    return (elem *)dp_##name##_framer_next (fr);                              \
  }                                                                           \
                                                                              \
  static inline DP_BUFFER_UNUSED const elem *                                 \
  dp_##name##_framer_held_view (dp_##name##_framer_t *fr, size_t *n)          \
  {                                                                           \
    return (const elem *)dp_##name##_framer_held (fr, n);                     \
  }                                                                           \
                                                                              \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed_view (dp_##name##_framer_t *fr, const elem *in,     \
                                size_t n, size_t max_frames)                  \
  {                                                                           \
    return dp_##name##_framer_feed (fr, (const type *)in, n, max_frames);     \
  }                                                                           \
                                                                              \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed_frames_view (dp_##name##_framer_t *fr,              \
                                       const elem *in, size_t n,              \
                                       size_t max_frames)                     \
  {                                                                           \
    return dp_##name##_framer_feed_frames (fr, (const type *)in, n,           \
                                           max_frames);                       \
  }                                                                           \
                                                                              \
  static inline DP_BUFFER_UNUSED size_t                                       \
  dp_##name##_framer_feed_carry_view (dp_##name##_framer_t *fr,               \
                                      const elem *in, size_t n)               \
  {                                                                           \
    return dp_##name##_framer_feed_carry (fr, (const type *)in, n);           \
  }                                                                           \
                                                                              \
  static inline DP_BUFFER_UNUSED int                                          \
  dp_##name##_framer_flush_view (dp_##name##_framer_t *fr, elem *row)         \
  {                                                                           \
    return dp_##name##_framer_flush (fr, (type *)row);                        \
  }

/* --- Type instantiations --- */

DECLARE_DP_BUFFER (f32, float)  /**< 32-bit float  complex (8 bytes/sample)  */
DECLARE_DP_BUFFER (f64, double) /**< 64-bit double _Complex (16 bytes/sample) */
DECLARE_DP_BUFFER (i16, int16_t) /**< 16-bit int    complex (4 bytes/sample) */

#ifdef __cplusplus
}
#endif

#endif /* DP_BUFFER_H */
