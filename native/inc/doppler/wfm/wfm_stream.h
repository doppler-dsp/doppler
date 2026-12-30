/**
 * @file wfm_stream.h
 * @brief How large a chunk is when a signal is read or made piece by piece.
 *
 * Python's `Composer.stream()` and `Reader.stream()` take their defaults from
 * here. A C loop over dp_wfm_reader_read() or dp_wfm_compose_execute() can size
 * its buffer with the same constant.
 */
#ifndef DP_WFM_STREAM_H
#define DP_WFM_STREAM_H

/** Samples in a chunk, unless told otherwise. `make bench-chunk-size` prints
    the speed and the memory at each size. On an x86 laptop and on an ARM
    Cortex-A53 it is the smallest size within 5 % of the fastest. */
#define DP_STREAM_BLOCK 65536

/** Seconds of signal in a chunk handed out in real time, unless told
    otherwise: at most DP_STREAM_BLOCK samples. */
#define DP_STREAM_LATENCY_S 0.1

#endif /* DP_WFM_STREAM_H */
