/**
 * @file dp_own.hpp
 * @brief A C++ program owns a library object in one line.
 *
 * @code{.cpp}
 * #include <doppler/dp_own.hpp>
 * #include <doppler/pn/pn_core.h>
 *
 * const auto pn = DP_OWN (pn, create_mls) (0, 1, 15, DP_PN_GALOIS);
 * dp_pn_generate (pn.get (), n, chips, n);
 *
 * struct Link
 * {
 *   DP_OWNED (pn) code; // filled later: link.code = DP_OWN (...) (...);
 * };
 * @endcode
 *
 * `DP_OWN (obj, create)` stands for `dp_<obj>_<create>()` and takes the same
 * arguments. It returns a `std::unique_ptr` that calls `dp_<obj>_destroy()`,
 * so the object is freed once, when its owner goes. `DP_OWNED (obj)` is the
 * type of that pointer.
 *
 * Where the C function returns NULL, `DP_OWN` throws `std::runtime_error`:
 * "dp_pn_create_mls refused". A function whose last parameter is a
 * `const char **` for the reason is called without it, and the reason follows
 * the function's name in the message.
 *
 * What to know:
 * - Include the object's own header as well.
 * - What an object borrows has to outlive it, as in C.
 * - The owner drops what a destroy function returns. Where it matters whether
 *   everything was written, ask first: `dp_tlm_capture_close()` and
 *   `dp_event_log_close()` say so and leave the object to its owner. A
 *   `wfm_writer`'s close frees it as well, so it takes the object from its
 *   owner: `dp_wfm_writer_close (writer.release ())`.
 * - It fits every object with a `dp_<obj>_destroy()`, made by a function that
 *   is named after that object. Others stay with C's own calls:
 *   `dp_wfm_stream_sink_open()` ends with `dp_wfm_stream_sink_close()`, for
 *   one, and `dp_wfm_seq_pn_create()` makes a `pn`.
 *
 * C++11 or later. It is no part of `doppler.h`, which is C.
 */
#ifndef DP_OWN_HPP
#define DP_OWN_HPP

#ifndef __cplusplus
#error "doppler/dp_own.hpp is for C++; C calls create and destroy itself"
#endif

#include <memory>
#include <stdexcept>
#include <string>

namespace doppler
{
namespace detail
{
// The deleter. The object's type is read off its destroy function. Some
// destroy functions return a status, which has nowhere to go here.
template <class Function, Function *destroy> struct Destroy;
template <class Object, class Result, Result (*destroy) (Object *)>
struct Destroy<Result (Object *), destroy>
{
  typedef std::unique_ptr<Object, Destroy> Owner;
  void
  operator() (Object *object) const
  {
    destroy (object);
  }
};

template <class Owner, class Object>
Owner
own (Object *object, const char *name, const char *why)
{
  if (!object)
    throw std::runtime_error (std::string (name) + (why ? ": " : " refused")
                              + (why ? why : ""));
  return Owner (object);
}

// A create function to call. Its parameters are the C function's, not
// deduced from the arguments, so an argument converts as in a direct call.
template <class Owner, class Create, class... Params> struct Silent
{
  Create     *create;
  const char *name;
  Owner
  operator() (Params... params) const
  {
    return own<Owner> (create (params...), name, nullptr);
  }
};

// The same for one that says why it refused.
template <class Owner, class Create, class... Params> struct Telling
{
  Create     *create;
  const char *name;
  Owner
  operator() (Params... params) const
  {
    const char *why    = nullptr;
    auto       *object = create (params..., &why);
    return own<Owner> (object, name, why);
  }
};

// Which of the two: walk the parameters, and see whether a reason is last.
template <class... Params> struct Seen;
template <class Owner, class Create, class Seen, class... Rest> struct Pick;
template <class Owner, class Create, class... Params>
struct Pick<Owner, Create, Seen<Params...>>
{
  typedef Silent<Owner, Create, Params...> Call;
};
template <class Owner, class Create, class... Params>
struct Pick<Owner, Create, Seen<Params...>, const char **>
{
  typedef Telling<Owner, Create, Params...> Call;
};
template <class Owner, class Create, class... Params, class Next,
          class... Rest>
struct Pick<Owner, Create, Seen<Params...>, Next, Rest...>
    : Pick<Owner, Create, Seen<Params..., Next>, Rest...>
{
};

template <class Owner, class Create> struct Maker;
template <class Owner, class Object, class... Params>
struct Maker<Owner, Object *(Params...)>
    : Pick<Owner, Object *(Params...), Seen<>, Params...>
{
};
}
}

/** @brief The type that owns a `dp_<obj>`: a `std::unique_ptr`. */
#define DP_OWNED(obj)                                                         \
  ::doppler::detail::Destroy<decltype (dp_##obj##_destroy),                   \
                             dp_##obj##_destroy>::Owner

/** @brief `dp_<obj>_<create>()`, to be called with its own arguments. */
#define DP_OWN(obj, create)                                                   \
  (::doppler::detail::Maker<DP_OWNED (obj),                                   \
                            decltype (dp_##obj##_##create)>::Call{            \
      dp_##obj##_##create, "dp_" #obj "_" #create })

#endif /* DP_OWN_HPP */
