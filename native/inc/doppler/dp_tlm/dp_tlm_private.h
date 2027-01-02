/**
 * @file dp_tlm_private.h
 * @brief One context written by several threads: a lane for each, brought
 *        together by the thread that owns the context's ring.
 *
 * Not part of the public API. A context's ring has one producer. What else an
 * object writes while it runs is its own: its enables and its probes. So
 * objects that run side by side need only keep their records apart: each
 * object's probes point to a lane of its own (dp_tlm_probe_t::lane) while
 * the threads run, and after the join one thread moves the records on, in the
 * order it chooses. AsyncDsssPool is the user.
 */
#ifndef DP_TLM_PRIVATE_H
#define DP_TLM_PRIVATE_H

#include "doppler/dp_tlm/dp_tlm_core.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** Records of one thread, in the order it wrote them. */
struct dp_tlm_lane
{
  dp_tlm_rec_t *r;    /**< Owned by whoever made the lane: @c cap records. */
  size_t        cap;  /**< Room, in records.                               */
  size_t        n;    /**< Written.                                        */
  size_t        from; /**< The first not brought over yet.                 */
  size_t        lost; /**< Found no room: @c cap was too small.            */
};

/**
 * @brief Move a lane's records up to @p to into the context's own ring, as if
 *        their object had written them there now.
 *
 * With too little room in the ring the same records are dropped and counted:
 * an event stays whole, and a probe on change whose last record was dropped
 * owes it, so that its next event writes what it then is.
 *
 * @param t    The context; the caller is its producer.
 * @param lane The lane; its thread has stopped.
 * @param to   As far as this: at most `lane->n`.
 */
void dp__tlm_bring (dp_tlm_t *t, dp_tlm_lane_t *lane, size_t to);

/**
 * @brief dp__tlm_bring() the rest, count what the lane had no room for among
 *        the context's drops, and empty it.
 *
 * @param t    The context; the caller is its producer.
 * @param lane The lane; its thread has stopped.
 */
void dp__tlm_empty (dp_tlm_t *t, dp_tlm_lane_t *lane);

#ifdef __cplusplus
}
#endif

#endif /* DP_TLM_PRIVATE_H */
