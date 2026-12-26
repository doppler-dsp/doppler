/**
 * @file bpsk_only_private.h
 * @brief The one place the DSSS receivers say which PSK orders they take:
 *        internals, never a caller's API.
 *
 * DsssReceiver and AsyncDsssReceiver, and through it AsyncDsssPool, take BPSK
 * only for now (doppler#4159): the carrier loop ahead of each demodulator is
 * set up for BPSK. One copy, so all three refuse the same orders in the same
 * words.
 */
#ifndef DP_BPSK_ONLY_PRIVATE_H
#define DP_BPSK_ONLY_PRIVATE_H

#include <stdio.h>

/**
 * @brief Why a DSSS receiver refuses a PSK order, or NULL when it takes it.
 *
 * @param m  The PSK order asked for.
 * @return NULL for 2 (BPSK); else a sentence naming @p m, valid until this
 *         thread asks again.
 */
static inline const char *
dp_bpsk_only_why (int m)
{
#ifdef __cplusplus
  static thread_local char buf[224];
#else
  static _Thread_local char buf[224];
#endif
  if (m == 2)
    return NULL;
  (void)snprintf (buf, sizeof buf,
                  "m = %d is not supported yet: this receiver takes BPSK only "
                  "(m = 2). For QPSK or 8PSK, despread the signal first and "
                  "give the result to MpskReceiver, which decodes both.",
                  m);
  return buf;
}

#endif /* DP_BPSK_ONLY_PRIVATE_H */
