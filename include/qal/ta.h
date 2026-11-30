/**
 * @file  ta.h
 * @brief Technical indicators computed on a Series.
 *
 * All functions take the price series and write a full-length output array:
 * the first `period - 1` entries are NaN (not enough history yet), so callers
 * can simply skip them.
 */
#ifndef QAL_TA_H
#define QAL_TA_H

#include <vector>

#include "data.h"

/**
 * @brief Collection of classic technical indicators.
 *
 * Every method is static and pure: it reads @p s and fills @p out with
 * @c s.size() values. Outputs use NaN during the warm-up window.
 */
class TA {
public:
    /**
     * @brief Simple moving average of the close price.
     * @param[in]  s      Bar series.
     * @param[in]  period Window length (>= 1).
     * @param[out] out    s.size() values; NaN before the window is full.
     */
    static void sma(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief Exponential moving average, seeded with the first SMA.
     * @param[in]  s      Bar series.
     * @param[in]  period Window length (>= 1).
     * @param[out] out    s.size() values; NaN before the seed is available.
     */
    static void ema(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief True range: max(high-low, |high-prev_close|, |low-prev_close|).
     * @param[in]  s   Bar series.
     * @param[out] out s.size() values; out[0] is high-low (no previous close).
     */
    static void true_range(const Series& s, std::vector<double>& out);

    /**
     * @brief Average true range, Wilder smoothing.
     * @param[in]  s      Bar series.
     * @param[in]  period Smoothing period (>= 1).
     * @param[out] out    s.size() values; NaN until `period` ranges exist.
     */
    static void atr(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief Relative strength index, Wilder smoothing (0..100).
     * @param[in]  s      Bar series.
     * @param[in]  period Lookback (>= 1).
     * @param[out] out    s.size() values; NaN until enough history.
     */
    static void rsi(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief Rolling highest high.
     * @param[in]  s      Bar series.
     * @param[in]  period Window length.
     * @param[out] out    s.size() values; NaN before the window is full.
     */
    static void highest(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief Rolling lowest low.
     * @param[in]  s      Bar series.
     * @param[in]  period Window length.
     * @param[out] out    s.size() values; NaN before the window is full.
     */
    static void lowest(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief Rolling population standard deviation of the close price.
     * @param[in]  s      Bar series.
     * @param[in]  period Window length.
     * @param[out] out    s.size() values; NaN before the window is full.
     */
    static void stdev(const Series& s, int period, std::vector<double>& out);

    /**
     * @brief MACD line, signal line and histogram.
     * @param[in]  s        Bar series.
     * @param[in]  fast     Fast EMA period (typically 12).
     * @param[in]  slow     Slow EMA period (typically 26).
     * @param[in]  signal   Signal EMA period (typically 9).
     * @param[out] macd     MACD line = EMA(fast) - EMA(slow).
     * @param[out] signal_  EMA of the MACD line.
     * @param[out] hist     MACD - signal.
     */
    static void macd(const Series& s, int fast, int slow, int signal,
                     std::vector<double>& macd,
                     std::vector<double>& signal_,
                     std::vector<double>& hist);
};

#endif /* QAL_TA_H */
