// own.cpp -- doppler/dp_own.hpp from a C++11 program (doppler#4253).
//
// A stand-in object counts its creates and destroys, which no object of the
// library does; the library's own objects then go through the same two
// macros. `make cxx-headers-check` builds and runs it with every C++
// compiler, with the warnings for converting arguments on: a call through
// DP_OWN converts them as the C call does.
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/lock_combine/lock_combine_core.h"

// --8<-- [start:own]
#include <doppler/dp_own.hpp>
#include <doppler/pn/pn_core.h>

struct Link
{
  DP_OWNED (pn) code; // a dp_pn, freed with the Link
};

static std::vector<std::uint8_t>
first_chips (std::size_t n)
{
  Link link;
  link.code = DP_OWN (pn, create_mls) (0, 1, 15, DP_PN_GALOIS);
  std::vector<std::uint8_t> chips (n);
  dp_pn_generate (link.code.get (), n, chips.data (), n);
  return chips;
}
// --8<-- [end:own]

// The stand-in: a refusal without a reason, one with, one that keeps the
// reason to itself, and a create function with no arguments. dp_told's destroy
// function returns a status, as those that end a file do.
struct dp_fake
{
  std::size_t n;
};
struct dp_told
{
  int *closed;
};
static int made, freed;

extern "C"
{
  static dp_fake *
  dp_fake_create (std::size_t n, const std::uint8_t *data)
  {
    if (n == 0 || data)
      return nullptr;
    made++;
    return new dp_fake{ n };
  }
  static dp_fake *
  dp_fake_create_plain (void)
  {
    return dp_fake_create (1, nullptr);
  }
  static dp_fake *
  dp_fake_create_why (std::size_t n, const char **why)
  {
    if (n == 0)
      *why = "n is 0";
    return n < 2 ? nullptr : dp_fake_create (n, nullptr);
  }
  static void
  dp_fake_destroy (dp_fake *fake)
  {
    freed++;
    delete fake;
  }
  static dp_told *
  dp_told_open (int *closed)
  {
    return new dp_told{ closed };
  }
  static int
  dp_told_destroy (dp_told *told)
  {
    ++*told->closed;
    delete told;
    return -1;
  }
}

static int failed;

static void
check (bool ok, const char *what)
{
  if (!ok)
    {
      std::printf ("own.cpp: FAIL: %s\n", what);
      failed = 1;
    }
}

template <class F>
static std::string
refusal (F make)
{
  try
    {
      make ();
    }
  catch (const std::runtime_error &e)
    {
      return e.what ();
    }
  return "not refused";
}

struct Holder
{
  DP_OWNED (fake) fake;
};

int
main ()
{
  static_assert (sizeof (DP_OWNED (pn)) == sizeof (void *),
                 "the owner is one pointer");
  static_assert (!std::is_copy_constructible<DP_OWNED (pn)>::value,
                 "an owner is not copied");
  {
    // An int for the size_t and a literal 0 for the pointer, as in C.
    const auto fake = DP_OWN (fake, create) (3, 0);
    check (fake->n == 3, "the arguments arrive");
    check (made == 1 && freed == 0, "alive in its scope");
  }
  check (made == 1 && freed == 1, "freed once, at the end of its scope");
  {
    Holder holder;
    check (!holder.fake, "a member starts empty");
    holder.fake = DP_OWN (fake, create_plain) ();
    check (made == 2 && freed == 1, "moved into a member, not freed");
    Holder other = std::move (holder);
    check (other.fake && !holder.fake, "moved on with its struct");
    other.fake = DP_OWN (fake, create_why) (2);
    check (made == 3 && freed == 2, "a new object frees the one before");
  }
  check (made == 3 && freed == 3, "each freed once");
  int closed = 0;
  {
    const DP_OWNED (told) told = DP_OWN (told, open) (&closed);
    check (closed == 0, "alive in its scope");
  }
  check (closed == 1, "a destroy function that returns a status frees too");

  check (refusal ([] { DP_OWN (fake, create) (0, nullptr); })
             == "dp_fake_create refused",
         "a refusal names the function");
  check (refusal ([] { DP_OWN (fake, create_why) (0); })
             == "dp_fake_create_why: n is 0",
         "a refusal with a reason gives it");
  check (refusal ([] { DP_OWN (fake, create_why) (1); })
             == "dp_fake_create_why refused",
         "a refusal that gives no reason has none in its message");
  check (made == 3 && freed == 3, "nothing to free after a refusal");

  // The library's own.
  dp_pn_state_t            *raw = dp_pn_create_mls (0, 1, 15, DP_PN_GALOIS);
  std::vector<std::uint8_t> chips (20);
  dp_pn_generate (raw, chips.size (), chips.data (), chips.size ());
  dp_pn_destroy (raw);
  check (first_chips (20) == chips, "the C call's own chips");
  check (refusal ([] { DP_OWN (pn, create_mls) (0, 1, 99, DP_PN_GALOIS); })
             == "dp_pn_create_mls refused",
         "a PN of 99 bits is refused");
  check (DP_OWN (lock_combine, create) () != nullptr, "no arguments");
  const std::string said = refusal (
      []
        {
          DP_OWN (async_dsss_receiver, create_ccsds415)
          (nullptr, 0, 2.2e9, 0.0, true, 11e6, true, 3000.0, nullptr, -1, 0,
           0.0);
        });
  const std::string name = "dp_async_dsss_receiver_create_ccsds415: ";
  check (said.size () > name.size ()
             && said.compare (0, name.size (), name) == 0,
         "the library's reason is in the message");
  if (!failed)
    std::printf ("own.cpp: OK (%s)\n", said.c_str ());
  return failed;
}
