/**
 * @file wfm_plan_private.h
 * @brief When the waveform planner hands work to other threads (internal).
 *
 * Read by wfm_plan.c and by its tests, whose scene lengths follow these.
 *
 * These must NOT move to wfm_private.h. That header is hashed into the
 * fingerprint that decides whether a saved plan's cache can be reused, so
 * retuning a value there would make every saved plan rebuild, though none
 * of this changes a sample.
 *
 * Each value comes from timing the planner's own work, split and unsplit,
 * in alternating rounds on three machines: x86 with 20 threads on native
 * Linux and x86 with 16 threads under WSL2, eight rounds each, and a
 * four-core ARM board, six. Two pieces of work, so two threads: the hardest
 * case, since more pieces gain more. The figures are the median speedup of
 * the split.
 *
 * A Doppler render has no length here. Each source, or each repeat of a
 * segment, costs about 2 ms on x86 and 42 ms on the ARM board before its
 * first sample (its resampler computes a filter table each time,
 * doppler#3775), so two or more are always split: 1.20x to 1.80x natively,
 * 1.55x to 1.85x under WSL2 and 1.91x to 1.98x on the ARM board, from 256
 * samples to 1048576, and no round below 1.11x.
 */
#ifndef WFM_PLAN_PRIVATE_H
#define WFM_PLAN_PRIVATE_H

/** Samples in a segment from which its clean sources are built on several
 *  threads, one source each.
 *
 *  samples          4096   32768   65536  131072  262144
 *  QPSK, native    0.49x   0.97x   1.11x   1.20x   1.25x
 *  QPSK, WSL2      0.47x   0.89x   1.18x   1.29x   1.37x
 *  QPSK, ARM       0.78x   1.16x   1.23x   1.46x   1.68x
 *  tone, native    0.57x   1.37x   1.84x   2.30x   2.63x
 *  tone, WSL2      0.21x   1.45x   2.44x   3.58x   4.17x
 *  tone, ARM       0.67x   1.51x   1.82x   2.29x   2.74x
 *
 *  Set by QPSK, the slower of the two to pay, so a scene of tones gives up
 *  what it gained between 32768 and this. At this length a QPSK source is
 *  about 180 us of work natively. In validate_dp_parallel_rod --full on the
 *  same machine, two items of pure arithmetic on two threads, back to back,
 *  gain 1.18x to 1.19x at 100 to 101 us each and 1.27x at 301 to 304 us, the
 *  work as the serial loop took it, over three passes. That is
 *  dp_parallel_for() called back to back: 1 ms apart, one pass of the three
 *  read 0.71x at 101 us. The tone rows pass 2x on two threads, which
 *  threads alone cannot give. That excess is unexplained, so a tone's row
 *  is not a break-even for threads and does not set the value. */
#define WFM_PLAN_BUILD_SPLIT_MIN_SAMPLES 131072u

/** Samples in a segment from which its background sources are built, and
 *  then summed, on several threads.
 *
 *  samples           4096   65536  262144  1048576
 *  fold, native     0.55x   0.57x   0.63x    1.25x
 *  fold, WSL2       0.26x   0.66x   0.68x    1.23x
 *  fold, ARM        0.62x   0.95x   1.62x    1.80x
 *
 *  The first length measured at which no machine loses (worst round 1.08x);
 *  the ARM board gives up a gain from 131072, where it reaches 1.30x. It is
 *  higher than a build's because a fold hands out work twice, and natively
 *  its sum alone is slower split at every shorter length. */
#define WFM_PLAN_FOLD_SPLIT_MIN_SAMPLES 1048576u

#endif /* WFM_PLAN_PRIVATE_H */
