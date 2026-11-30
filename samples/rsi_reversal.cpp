/**
 * @file  rsi_reversal.cpp
 * @brief Sample strategy: RSI mean reversion (generic textbook rule).
 *
 *   long  when RSI crosses back above the oversold level (30)
 *   short when RSI crosses back below the overbought level (70)
 *   exit  when RSI returns to the neutral zone (50)
 */
#include "sample_common.h"

#include "../include/qal/ta.h"

/**
 * @brief RSI reversal strategy driven by a precomputed RSI array.
 */
class RsiReversal : public Strategy {
public:
    /**
     * @param[in] rsi Precomputed RSI (one value per bar, NaN while warming up).
     */
    explicit RsiReversal(const std::vector<double>& rsi)
        : rsi_(rsi), idx_(0), prev_(0.0),
          lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        idx_ = 0;
        prev_ = 0.0;
    }

    void warmup_bar(const Bar&) { ++idx_; }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        const int i = idx_ - 1;
        if (max_orders < 1 || i < 0 || i >= (int)rsi_.size()) return 0;

        const double r = rsi_[i];
        if (r != r) return 0;                /* NaN: warming up */
        const double rp = prev_;
        prev_ = r;

        /* Enter long after dipping below 30 and turning back up. */
        if (position == 0 && rp <= 30.0 && r > 30.0) {
            return open_order(bar, equity, +1, out);
        }
        /* Enter short after rising above 70 and turning back down. */
        if (position == 0 && rp >= 70.0 && r < 70.0) {
            return open_order(bar, equity, -1, out);
        }
        /* Exit once the RSI is neutral again. */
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

    std::vector<double> rsi_;
    int    idx_;
    double prev_;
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

    std::vector<double> rsi;
    TA::rsi(series, 14, rsi);

    RsiReversal strat(rsi);
    return run_sample(&strat, argc, argv);
}
