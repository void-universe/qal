/**
 * @file  supertrend.cpp
 * @brief Sample strategy: SuperTrend trend following (public TradingView study).
 *
 * Uses the numbers from the original Pine v4 study (ATR 10, multiplier 3.0) and
 * the classic rule: be long while the trend is +1, short while it is -1.
 * This is the textbook indicator, not a tuned production configuration.
 */
#include "sample_common.h"

#include "../include/qal/ta.h"

/**
 * @brief Flips with the SuperTrend direction; always in the market.
 */
class SuperTrendSample : public Strategy {
public:
    /**
     * @param[in] trend Precomputed SuperTrend direction (+1 / -1, NaN while warming up).
     */
    explicit SuperTrendSample(const std::vector<double>& trend)
        : trend_(trend), idx_(0),
          lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        idx_ = 0;
    }

    void warmup_bar(const Bar&) { ++idx_; }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        const int i = idx_ - 1;
        if (max_orders < 1 || i < 0 || i >= (int)trend_.size()) return 0;

        const double t = trend_[i];
        if (t != t) return 0;                       /* NaN: warming up */
        const int want = (t > 0.0) ? 1 : -1;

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
    std::vector<double> trend_;
    int    idx_;
    double lev_, ct_, margin_, max_sz_;
    int    lot_sz_;
};

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("usage: %s bars.csv\n", argv[0]);
        return 2;
    }

    Series series;
    if (!series.load(argv[1])) {
        printf("cannot read %s\n", argv[1]);
        return 2;
    }

    /* Original study defaults: ATR period 10, multiplier 3.0. */
    std::vector<double> trend, line;
    TA::supertrend(series, 10, 3.0, trend, line);

    SuperTrendSample strat(trend);
    return run_sample(&strat, argc, argv);
}
