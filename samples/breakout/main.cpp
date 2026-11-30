/**
 * @file  breakout.cpp
 * @brief Sample strategy: Donchian channel breakout, computed incrementally.
 *
 * The channel that on_bar() sees is the one built from the **previous** 55
 * bars, so a breakout means "today's close exceeds the prior 55-day high".
 * That keeps the rule causal: nothing from the current bar leaks into the
 * threshold it is compared against.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

/** @brief Break out of a 55-bar channel; exit at the mid channel. */
class Breakout : public Strategy {
public:
    Breakout() : hi_(55), lo_(55), prev_hi_(0.0), prev_lo_(0.0), has_prev_(false),
                 lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        series_.clear();
        hi_.reset(55);
        lo_.reset(55);
        prev_hi_ = 0.0;
        prev_lo_ = 0.0;
        has_prev_ = false;
    }

    /** Append the bar, but snapshot the channel first: that is today's threshold. */
    void warmup_bar(const Bar& bar) {
        has_prev_ = hi_.ready() && lo_.ready();
        if (has_prev_) {
            prev_hi_ = hi_.value();
            prev_lo_ = lo_.value();
        }
        series_.push_back(bar);
        hi_.update(bar);
        lo_.update(bar);
    }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (max_orders < 1 || !has_prev_) return 0;

        const double hi = prev_hi_;
        const double lo = prev_lo_;
        const double mid = (hi + lo) / 2.0;

        int want;
        if (bar.close > hi) want = 1;
        else if (bar.close < lo) want = -1;
        else if (position > 0 && bar.close < mid) want = 0;
        else if (position < 0 && bar.close > mid) want = 0;
        else want = position > 0 ? 1 : (position < 0 ? -1 : 0);

        if (want == 0 && position != 0) {
            out[0].side = position > 0 ? SIDE_SELL : SIDE_BUY;
            out[0].offset = OFFSET_CLOSE;
            out[0].size = position > 0 ? position : -position;
            out[0].type = TYPE_MARKET;
            out[0].price = 0.0;
            out[0].lever = lev_;
            return 1;
        }
        if (position != 0 && (position > 0 ? 1 : -1) != want) {
            out[0].side = position > 0 ? SIDE_SELL : SIDE_BUY;
            out[0].offset = OFFSET_CLOSE;
            out[0].size = position > 0 ? position : -position;
            out[0].type = TYPE_MARKET;
            out[0].price = 0.0;
            out[0].lever = lev_;
            return 1;
        }
        if (position == 0 && want != 0) {
            const int sz = position_size(equity, lev_, bar.close, ct_, margin_, max_sz_, lot_sz_);
            if (sz >= lot_sz_) {
                out[0].side = want > 0 ? SIDE_BUY : SIDE_SELL;
                out[0].offset = OFFSET_OPEN;
                out[0].size = sz;
                out[0].type = TYPE_MARKET;
                out[0].price = 0.0;
                out[0].lever = lev_;
                return 1;
            }
        }
        return 0;
    }

private:
    Series series_;
    TA_Highest hi_;
    TA_Lowest lo_;
    double prev_hi_;
    double prev_lo_;
    bool has_prev_;
    double lev_, ct_, margin_, max_sz_;
    int lot_sz_;
};

int main(int argc, char** argv) {
    Breakout strat;
    return run_sample(&strat, argc, argv);
}
