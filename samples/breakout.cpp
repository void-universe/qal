/**
 * @file  breakout.cpp
 * @brief Sample strategy: Donchian channel breakout (generic textbook rule).
 *
 *   long  when the close exceeds the highest high of the last N bars
 *   short when the close falls below the lowest low of the last N bars
 *   exit  when the close crosses the mid channel
 */
#include "sample_common.h"

#include "../include/qal/ta.h"

/**
 * @brief Channel breakout strategy driven by precomputed rolling extremes.
 */
class Breakout : public Strategy {
public:
    /**
     * @param[in] hi Rolling highest high (one value per bar).
     * @param[in] lo Rolling lowest low (one value per bar).
     */
    Breakout(const std::vector<double>& hi, const std::vector<double>& lo)
        : hi_(hi), lo_(lo), idx_(0),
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
        if (max_orders < 1 || i < 0 || i >= (int)hi_.size()) return 0;

        const double hi = hi_[i];
        const double lo = lo_[i];
        if (hi != hi || lo != lo) return 0;     /* NaN: warming up */

        const double mid = (hi + lo) / 2.0;
        int want = 0;
        if (bar.close > hi) want = 1;
        else if (bar.close < lo) want = -1;
        else if (position > 0 && bar.close < mid) want = 0;   /* exit long */
        else if (position < 0 && bar.close > mid) want = 0;   /* exit short */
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
    std::vector<double> hi_;
    std::vector<double> lo_;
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

    const int N = 55;                      /* Donchian lookback */
    std::vector<double> hi, lo;
    TA::highest(series, N, hi);
    TA::lowest(series, N, lo);

    Breakout strat(hi, lo);
    return run_sample(&strat, argc, argv);
}
