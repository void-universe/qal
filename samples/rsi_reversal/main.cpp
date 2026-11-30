/**
 * @file  rsi_reversal.cpp
 * @brief Sample strategy: RSI mean reversion, computed incrementally.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

/** @brief RSI(14): buy after leaving oversold, sell after leaving overbought. */
class RsiReversal : public Strategy {
public:
    RsiReversal() : rsi_(14), prev_(0.0), has_prev_(false),
                    lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        series_.clear();
        rsi_.reset(14);
        prev_ = 0.0;
        has_prev_ = false;
    }

    void warmup_bar(const Bar& bar) {
        series_.push_back(bar);
        rsi_.update(bar.close);
    }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (max_orders < 1 || !rsi_.ready()) return 0;

        const double r = rsi_.value();
        const double rp = has_prev_ ? prev_ : r;
        prev_ = r;
        has_prev_ = true;

        if (position == 0 && rp <= 30.0 && r > 30.0) return open_order(bar, equity, +1, out);
        if (position == 0 && rp >= 70.0 && r < 70.0) return open_order(bar, equity, -1, out);

        if ((position > 0 && r > 50.0) || (position < 0 && r < 50.0)) {
            out[0].side = position > 0 ? SIDE_SELL : SIDE_BUY;
            out[0].offset = OFFSET_CLOSE;
            out[0].size = position > 0 ? position : -position;
            out[0].type = TYPE_MARKET;
            out[0].price = 0.0;
            out[0].lever = lev_;
            return 1;
        }
        return 0;
    }

private:
    int open_order(const Bar& bar, double equity, int dir, Order* out) {
        const int sz = position_size(equity, lev_, bar.close, ct_, margin_, max_sz_, lot_sz_);
        if (sz < lot_sz_) return 0;
        out[0].side = dir > 0 ? SIDE_BUY : SIDE_SELL;
        out[0].offset = OFFSET_OPEN;
        out[0].size = sz;
        out[0].type = TYPE_MARKET;
        out[0].price = 0.0;
        out[0].lever = lev_;
        return 1;
    }

    Series series_;
    TA_RSI rsi_;
    double prev_;
    bool has_prev_;
    double lev_, ct_, margin_, max_sz_;
    int lot_sz_;
};

int main(int argc, char** argv) {
    RsiReversal strat;
    return run_sample(&strat, argc, argv);
}
