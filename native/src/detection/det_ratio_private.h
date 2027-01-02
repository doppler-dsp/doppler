/**
 * @file det_ratio_private.h
 * @brief Shared by the two sizings of a ratio-of-sums lock; nothing exported.
 */
#ifndef DP_DET_RATIO_PRIVATE_H
#define DP_DET_RATIO_PRIVATE_H

/**
 * @brief The least block of @p n0 or more that detects with probability
 *        @p pd.
 *
 * @param n0         The shortest block to ask about, >= 1.
 * @param gamma      As dp_det_ratio_pd()'s.
 * @param phase_var  As dp_det_ratio_pd()'s.
 * @param pfa        The false-alarm rate its threshold is for.
 * @param pd         The probability to reach, in (0, 1).
 * @param max_n      The longest block to ask about.
 * @return           Its length; 0 for an argument out of range, or when no
 *                   block up to @p max_n reaches @p pd.
 */
int dp__det_ratio_len_from (int n0, double gamma, double phase_var, double pfa,
                            double pd, int max_n);

#endif
