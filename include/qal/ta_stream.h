/**
 * @file  ta_stream.h
 * @brief Streaming (incremental) indicators.
 *
 * In a backtest or in live trading the bars arrive one at a time, so the
 * indicator state must advance with each bar instead of being precomputed over
 * the whole series. Each class below keeps its own state and is updated from
 * Strategy::warmup_bar():
 *
 * @code
 * void warmup_bar(const Bar& bar) {
 *     series_.push_back(bar);      // append as the bar arrives
 *     sma20_.update(bar.close);
 * }
 *
 * int on_bar(const Bar& bar, ...) {
 *     if (!sma20_.ready()) return 0;
 *     double ma = sma20_.value();  // value as of this bar only
 * }
 * @endcode
 *
 * Every class is O(1) per bar (except the channel scans, which are O(period)),
 * and exposes `ready()` plus `value()`; `value()` returns NaN until enough
 * samples have been seen, which keeps it parallel to the batch TA functions.
 */
#ifndef QAL_TA_STREAM_H
#define QAL_TA_STREAM_H

#include <vector>

#include "types.h"

/** @brief Simple moving average, O(1) per sample. */
class TA_SMA {
public:
    explicit TA_SMA(int period = 1);

    /** @brief Reset the state and change the window. */
    void reset(int period);

    /** @brief Feed one sample (usually the close). */
    void update(double x);

    /** @return true once at least `period` samples were fed. */
    bool ready() const { return n_ >= period_; }

    /** @return Current average, NaN while warming up. */
    double value() const;

    /** @return Number of samples fed so far. */
    int count() const { return n_; }

private:
    int period_;
    int n_;
    int head_;
    double sum_;
    std::vector<double> buf_;
};

/** @brief Exponential moving average, seeded with the first SMA. */
class TA_EMA {
public:
    explicit TA_EMA(int period = 1);

    void reset(int period);
    void update(double x);
    bool ready() const { return ready_; }
    double value() const;

private:
    int period_;
    int n_;
    double alpha_;
    double ema_;
    double seed_sum_;
    bool ready_;
};

/** @brief Average true range (Wilder smoothing). */
class TA_ATR {
public:
    explicit TA_ATR(int period = 1);

    void reset(int period);

    /** @brief Feed one bar; the true range needs the previous close. */
    void update(const Bar& bar);

    bool ready() const { return ready_; }
    double value() const;
    int count() const { return n_; }

private:
    int period_;
    int n_;
    double prev_close_;
    bool has_prev_;
    double atr_;
    double seed_sum_;
    bool ready_;
};

/** @brief Relative strength index (Wilder smoothing, 0..100). */
class TA_RSI {
public:
    explicit TA_RSI(int period = 14);

    void reset(int period);
    void update(double close);
    bool ready() const { return ready_; }
    double value() const;

private:
    int period_;
    int n_;
    double prev_close_;
    double gain_;
    double loss_;
    double seed_gain_;
    double seed_loss_;
    bool ready_;
};

/** @brief Rolling highest high, O(period) per bar. */
class TA_Highest {
public:
    explicit TA_Highest(int period = 1);

    void reset(int period);
    void update(const Bar& bar);
    bool ready() const { return (int)buf_.size() >= period_; }
    double value() const;

private:
    int period_;
    std::vector<double> buf_;   /**< ring buffer of highs */
};

/** @brief Rolling lowest low, O(period) per bar. */
class TA_Lowest {
public:
    explicit TA_Lowest(int period = 1);

    void reset(int period);
    void update(const Bar& bar);
    bool ready() const { return (int)buf_.size() >= period_; }
    double value() const;

private:
    int period_;
    std::vector<double> buf_;   /**< ring buffer of lows */
};

/**
 * @brief SuperTrend (streaming version of TA::supertrend).
 *
 * Mirrors the Pine v4 study: ATR trailing bands with ratcheting, plus a trend
 * direction that flips when the close crosses the previous opposite band.
 */
class TA_SuperTrend {
public:
    /**
     * @param[in] period     ATR period.
     * @param[in] multiplier ATR multiplier.
     * @param[in] atr_sma    false = Wilder/RMA ATR (Pine atr()), true = SMA of TR.
     */
    explicit TA_SuperTrend(int period = 10, double multiplier = 3.0, bool atr_sma = false);

    void reset(int period, double multiplier, bool atr_sma);

    void update(const Bar& bar);

    bool ready() const { return ready_; }

    /** @return +1 (up) or -1 (down). */
    double trend() const { return trend_; }

    /** @return The band currently trailed (up while trend is +1, down otherwise). */
    double line() const { return line_; }

private:
    int period_;
    double multiplier_;
    bool atr_sma_;
    int n_;                 /**< bars seen */
    double prev_close_;
    bool has_prev_;
    /* SMA-of-TR bookkeeping (used when atr_sma is true) */
    std::vector<double> tr_buf_;
    double tr_sum_;
    /* RMA bookkeeping (used when atr_sma is false) */
    double atr_;
    double seed_sum_;
    bool ready_;
    /* bands and trend */
    double up_;
    double dn_;
    double line_;
    double trend_;
};

#endif /* QAL_TA_STREAM_H */
