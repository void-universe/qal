/**
 * @file  supertrend.cpp
 * @brief Sample strategy: SuperTrend, computed incrementally.
 *
 * The indicator state advances with each bar, exactly like a live feed: the
 * trend in on_bar() is the value as of the current bar only.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

/** @brief Long while the SuperTrend is up, short while it is down. */
class SuperTrendSample : public Strategy {
public:
    SuperTrendSample() : st_(10, 3.0, false),
                         lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        series_.clear();
        st_.reset(10, 3.0, false);   /* original study defaults */
    }

    void warmup_bar(const Bar& bar) {
        series_.push_back(bar);
        st_.update(bar);
    }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (max_orders < 1 || !st_.ready()) return 0;

        const int want = (st_.trend() > 0.0) ? 1 : -1;

        if (position != 0 && (position > 0 ? 1 : -1) != want) {
            out[0].side = position > 0 ? SIDE_SELL : SIDE_BUY;
            out[0].offset = OFFSET_CLOSE;
            out[0].size = position > 0 ? position : -position;
            out[0].type = TYPE_MARKET;
            out[0].price = 0.0;
            out[0].lever = lev_;
            return 1;
        }
        if (position == 0) {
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
    TA_SuperTrend st_;
    double lev_, ct_, margin_, max_sz_;
    int lot_sz_;
};

int main(int argc, char** argv) {
    SuperTrendSample strat;
    return run_sample(&strat, argc, argv);
}
