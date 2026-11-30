/**
 * @file  ta_stream.cpp
 * @brief Streaming indicator implementations.
 */
#include "../include/qal/ta_stream.h"

#include <math.h>
#include <limits>

namespace {
const double kNaN = std::numeric_limits<double>::quiet_NaN();
}

/* ------------------------------------------------------------------ */
/* SMA                                                                 */
/* ------------------------------------------------------------------ */

TA_SMA::TA_SMA(int period) : period_(1), n_(0), head_(0), sum_(0.0) {
    reset(period);
}

void TA_SMA::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    n_ = 0;
    head_ = 0;
    sum_ = 0.0;
    buf_.assign(period_, 0.0);
}

void TA_SMA::update(double x) {
    if (n_ < period_) {
        buf_[n_] = x;
        sum_ += x;
        ++n_;
    } else {
        sum_ -= buf_[head_];
        buf_[head_] = x;
        sum_ += x;
        head_ = (head_ + 1) % period_;
    }
}

double TA_SMA::value() const {
    if (n_ < period_) return kNaN;
    return sum_ / (double)period_;
}

/* ------------------------------------------------------------------ */
/* EMA                                                                 */
/* ------------------------------------------------------------------ */

TA_EMA::TA_EMA(int period) : period_(1), n_(0), alpha_(1.0), ema_(0.0),
                             seed_sum_(0.0), ready_(false) {
    reset(period);
}

void TA_EMA::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    n_ = 0;
    alpha_ = 2.0 / (double)(period_ + 1);
    ema_ = 0.0;
    seed_sum_ = 0.0;
    ready_ = false;
}

void TA_EMA::update(double x) {
    if (!ready_) {
        seed_sum_ += x;
        ++n_;
        if (n_ >= period_) {
            ema_ = seed_sum_ / (double)period_;
            ready_ = true;
        }
        return;
    }
    ema_ = ema_ + alpha_ * (x - ema_);
}

double TA_EMA::value() const {
    return ready_ ? ema_ : kNaN;
}

/* ------------------------------------------------------------------ */
/* ATR                                                                 */
/* ------------------------------------------------------------------ */

TA_ATR::TA_ATR(int period) : period_(1), n_(0), prev_close_(0.0), has_prev_(false),
                             atr_(0.0), seed_sum_(0.0), ready_(false) {
    reset(period);
}

void TA_ATR::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    n_ = 0;
    prev_close_ = 0.0;
    has_prev_ = false;
    atr_ = 0.0;
    seed_sum_ = 0.0;
    ready_ = false;
}

void TA_ATR::update(const Bar& bar) {
    double tr;
    if (!has_prev_) {
        tr = bar.high - bar.low;
        has_prev_ = true;
    } else {
        const double hl = bar.high - bar.low;
        const double hc = fabs(bar.high - prev_close_);
        const double lc = fabs(bar.low - prev_close_);
        tr = hl;
        if (hc > tr) tr = hc;
        if (lc > tr) tr = lc;
    }
    prev_close_ = bar.close;
    ++n_;

    if (!ready_) {
        seed_sum_ += tr;
        if (n_ >= period_) {
            atr_ = seed_sum_ / (double)period_;
            ready_ = true;
        }
        return;
    }
    atr_ = (atr_ * (double)(period_ - 1) + tr) / (double)period_;
}

double TA_ATR::value() const {
    return ready_ ? atr_ : kNaN;
}

/* ------------------------------------------------------------------ */
/* RSI                                                                 */
/* ------------------------------------------------------------------ */

TA_RSI::TA_RSI(int period) : period_(14), n_(0), prev_close_(0.0), gain_(0.0),
                             loss_(0.0), seed_gain_(0.0), seed_loss_(0.0),
                             ready_(false) {
    reset(period);
}

void TA_RSI::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    n_ = 0;
    prev_close_ = 0.0;
    gain_ = 0.0;
    loss_ = 0.0;
    seed_gain_ = 0.0;
    seed_loss_ = 0.0;
    ready_ = false;
}

void TA_RSI::update(double close) {
    if (n_ == 0) {
        prev_close_ = close;
        ++n_;
        return;
    }

    const double d = close - prev_close_;
    const double g = (d > 0.0) ? d : 0.0;
    const double l = (d < 0.0) ? -d : 0.0;
    prev_close_ = close;
    ++n_;

    if (!ready_) {
        seed_gain_ += g;
        seed_loss_ += l;
        if (n_ >= period_ + 1) {
            gain_ = seed_gain_ / (double)period_;
            loss_ = seed_loss_ / (double)period_;
            ready_ = true;
        }
        return;
    }
    gain_ = (gain_ * (double)(period_ - 1) + g) / (double)period_;
    loss_ = (loss_ * (double)(period_ - 1) + l) / (double)period_;
}

double TA_RSI::value() const {
    if (!ready_) return kNaN;
    if (loss_ == 0.0) return 100.0;
    return 100.0 - 100.0 / (1.0 + gain_ / loss_);
}

/* ------------------------------------------------------------------ */
/* Channels                                                            */
/* ------------------------------------------------------------------ */

TA_Highest::TA_Highest(int period) : period_(1) { reset(period); }

void TA_Highest::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    buf_.clear();
}

void TA_Highest::update(const Bar& bar) {
    buf_.push_back(bar.high);
    if ((int)buf_.size() > period_) buf_.erase(buf_.begin());
}

double TA_Highest::value() const {
    int i;
    double hi;
    if ((int)buf_.size() < period_) return kNaN;
    hi = buf_[0];
    for (i = 1; i < (int)buf_.size(); ++i) {
        if (buf_[i] > hi) hi = buf_[i];
    }
    return hi;
}

TA_Lowest::TA_Lowest(int period) : period_(1) { reset(period); }

void TA_Lowest::reset(int period) {
    period_ = (period < 1) ? 1 : period;
    buf_.clear();
}

void TA_Lowest::update(const Bar& bar) {
    buf_.push_back(bar.low);
    if ((int)buf_.size() > period_) buf_.erase(buf_.begin());
}

double TA_Lowest::value() const {
    int i;
    double lo;
    if ((int)buf_.size() < period_) return kNaN;
    lo = buf_[0];
    for (i = 1; i < (int)buf_.size(); ++i) {
        if (buf_[i] < lo) lo = buf_[i];
    }
    return lo;
}

/* ------------------------------------------------------------------ */
/* SuperTrend                                                          */
/* ------------------------------------------------------------------ */

TA_SuperTrend::TA_SuperTrend(int period, double multiplier, bool atr_sma)
    : period_(10), multiplier_(3.0), atr_sma_(false), n_(0), prev_close_(0.0),
      has_prev_(false), tr_sum_(0.0), atr_(0.0), seed_sum_(0.0), ready_(false),
      up_(0.0), dn_(0.0), line_(kNaN), trend_(1.0) {
    reset(period, multiplier, atr_sma);
}

void TA_SuperTrend::reset(int period, double multiplier, bool atr_sma) {
    period_ = (period < 1) ? 1 : period;
    multiplier_ = multiplier;
    atr_sma_ = atr_sma;
    n_ = 0;
    prev_close_ = 0.0;
    has_prev_ = false;
    tr_buf_.clear();
    tr_sum_ = 0.0;
    atr_ = 0.0;
    seed_sum_ = 0.0;
    ready_ = false;
    up_ = 0.0;
    dn_ = 0.0;
    line_ = kNaN;
    trend_ = 1.0;
}

void TA_SuperTrend::update(const Bar& bar) {
    double tr;
    if (!has_prev_) {
        tr = bar.high - bar.low;
        has_prev_ = true;
    } else {
        const double hl = bar.high - bar.low;
        const double hc = fabs(bar.high - prev_close_);
        const double lc = fabs(bar.low - prev_close_);
        tr = hl;
        if (hc > tr) tr = hc;
        if (lc > tr) tr = lc;
    }
    const double close_prev = prev_close_;
    prev_close_ = bar.close;
    ++n_;

    /* ATR: Wilder (RMA) or simple SMA of the true range. */
    if (atr_sma_) {
        tr_buf_.push_back(tr);
        tr_sum_ += tr;
        if ((int)tr_buf_.size() > period_) {
            tr_sum_ -= tr_buf_[0];
            tr_buf_.erase(tr_buf_.begin());
        }
        if ((int)tr_buf_.size() < period_) return;
        atr_ = tr_sum_ / (double)period_;
    } else {
        if (!ready_) {
            seed_sum_ += tr;
            if (n_ < period_) return;
            atr_ = seed_sum_ / (double)period_;
        } else {
            atr_ = (atr_ * (double)(period_ - 1) + tr) / (double)period_;
        }
    }

    const double src = (bar.high + bar.low) / 2.0;
    const double raw_up = src - multiplier_ * atr_;
    const double raw_dn = src + multiplier_ * atr_;

    if (!ready_) {
        /* First bar with a full ATR: initialise the bands and trend. */
        up_ = raw_up;
        dn_ = raw_dn;
        trend_ = 1.0;
        line_ = up_;
        ready_ = true;
        return;
    }

    /* Pine: up := close[1] > up1 ? max(up, up1) : up */
    const double prev_up = up_;
    const double prev_dn = dn_;
    if (close_prev > prev_up) up_ = (raw_up > prev_up) ? raw_up : prev_up;
    else up_ = raw_up;
    if (close_prev < prev_dn) dn_ = (raw_dn < prev_dn) ? raw_dn : prev_dn;
    else dn_ = raw_dn;

    if (trend_ == -1.0 && bar.close > prev_dn) trend_ = 1.0;
    else if (trend_ == 1.0 && bar.close < prev_up) trend_ = -1.0;

    line_ = (trend_ == 1.0) ? up_ : dn_;
}
