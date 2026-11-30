/**
 * @file  ma_cross.cpp
 * @brief Sample strategy: moving-average crossover (generic textbook rule).
 *
 *   long  while SMA(fast) > SMA(slow)
 *   short while SMA(fast) < SMA(slow)
 *
 * Indicators are precomputed on the whole Series with qal's TA class and the
 * strategy just indexes into them, which is the usual way to reuse TA output.
 */
#include "sample_common.h"

#include "../include/qal/ta.h"

/**
 * @brief MA crossover strategy driven by precomputed SMA arrays.
 */
class MaCross : public Strategy {
public:
    /**
     * @param[in] fast_ma Precomputed fast SMA (one value per bar).
     * @param[in] slow_ma Precomputed slow SMA (one value per bar).
     */
    MaCross(const std::vector<double>& fast_ma, const std::vector<double>& slow_ma)
        : fast_ma_(fast_ma), slow_ma_(slow_ma), idx_(0),
          lev_(0.3), ct_(10.0), margin_(0.12), max_sz_(999999.0), lot_sz_(1) {}

    void init(const StrategyCfg& cfg) {
        lev_ = cfg.lev;
        ct_ = cfg.ct_val;
        margin_ = cfg.margin_ratio;
        max_sz_ = cfg.max_sz;
        lot_sz_ = cfg.lot_sz;
        idx_ = 0;
    }

    /** Every bar is fed here first: keep the index in sync. */
    void warmup_bar(const Bar&) { ++idx_; }

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        const int i = idx_ - 1;                 /* warmup_bar already advanced */
        if (max_orders < 1 || i < 0 || i >= (int)fast_ma_.size()) return 0;

        const double f = fast_ma_[i];
        const double s = slow_ma_[i];
        if (f != f || s != s) return 0;         /* NaN: not warmed up */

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
    std::vector<double> fast_ma_;
    std::vector<double> slow_ma_;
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

    const int FAST = 20;
    const int SLOW = 60;
    std::vector<double> fast_ma, slow_ma;
    TA::sma(series, FAST, fast_ma);
    TA::sma(series, SLOW, slow_ma);

    MaCross strat(fast_ma, slow_ma);
    return run_sample(&strat, argc, argv);
}
