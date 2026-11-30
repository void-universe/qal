/**
 * @file  ma_cross.cpp
 * @brief Sample strategy: moving-average crossover, computed incrementally.
 *
 * The bars arrive one at a time: every call to warmup_bar() appends the bar to
 * the strategy's own Series and advances two streaming SMAs, so the signal in
 * on_bar() only ever uses data up to the current bar.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

/** @brief SMA(20) / SMA(60) crossover, long or short. */
class MaCross : public Strategy {
public:
    MaCross() : fast_(20), slow_(60),
                lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        series_.clear();
        fast_.reset(20);
        slow_.reset(60);
    }

    /** Bars arrive here first: append and advance the indicators. */
    void warmup_bar(const Bar& bar) {
        series_.push_back(bar);
        fast_.update(bar.close);
        slow_.update(bar.close);
    }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (max_orders < 1 || !fast_.ready() || !slow_.ready()) return 0;

        const double f = fast_.value();
        const double s = slow_.value();
        const int want = (f > s) ? 1 : -1;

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
    Series series_;     /* bars as they arrive (available for ad-hoc TA) */
    TA_SMA fast_;
    TA_SMA slow_;
    double lev_, ct_, margin_, max_sz_;
    int lot_sz_;
};

int main(int argc, char** argv) {
    MaCross strat;
    return run_sample(&strat, argc, argv);
}
