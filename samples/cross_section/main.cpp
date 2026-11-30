/**
 * @file  cross_section/main.cpp
 * @brief Sample: cross-sectional momentum book, driven bar by bar.
 *
 * The portfolio asks the strategy once per day for its target book:
 *
 *   factor = 20-bar momentum   (close / close[20] - 1)
 *   book   = long the top 2, short the bottom 2, equal weights
 *
 * The MarketView only exposes bars up to the current day, so the same
 * no-look-ahead rule as Engine applies. Instruments and bars are synthetic and
 * deterministic on purpose.
 */
#include "../sample_common.h"

#include "../../include/qal/portfolio.h"

#include <math.h>
#include <string>

static const int kProds = 8;
static const int kBars = 400;
static const int kLookback = 20;

/** @brief Long the top 2 / short the bottom 2 by 20-bar momentum. */
class MomentumBook : public BookStrategy {
public:
    explicit MomentumBook(const std::vector<std::string>& names) : names_(names) {}

    void on_bar(int today, const std::map<std::string, Series>& market, BookTarget* out) {
        std::vector<double> score(kProds, 0.0);
        std::vector<int> order(kProds);
        int k, m;

        for (k = 0; k < kProds; k++) {
            const Series& se = market.find(names_[k])->second;
            const int i = se.size() - 1;
            const double now = se[i].close;
            const double past = (i >= kLookback) ? se[i - kLookback].close : 0.0;
            score[k] = (now > 0.0 && past > 0.0) ? now / past - 1.0 : 0.0;
            if (!se.has(today)) score[k] = 0.0;
            order[k] = k;
        }
        for (k = 0; k < kProds; k++) {
            for (m = k + 1; m < kProds; m++) {
                if (score[order[m]] > score[order[k]]) {
                    const int t = order[k];
                    order[k] = order[m];
                    order[m] = t;
                }
            }
        }

        out->legs.clear();
        for (k = 0; k < kProds; k++) {
            LegTarget leg;
            leg.prod = names_[k];
            leg.dir = 0;
            leg.weight = 0.0;
            out->legs.push_back(leg);
        }
        for (k = 0; k < 2; k++) {
            const int hi = order[k];
            const int lo = order[kProds - 1 - k];
            out->legs[hi].dir = 1;
            out->legs[hi].weight = 0.5;
            out->legs[lo].dir = -1;
            out->legs[lo].weight = 0.5;
        }
    }

private:
    std::vector<std::string> names_;
};

/** @brief Deterministic synthetic bars for one instrument. */
static void make_bars(int idx, std::vector<Bar>* out) {
    unsigned seed = 12345u + (unsigned)idx * 7919u;
    double px = 3000.0 + 200.0 * idx;
    const double drift = 0.0002 * (idx - 3);
    int i;
    out->clear();
    for (i = 0; i < kBars; i++) {
        Bar b;
        seed = seed * 1103515245u + 12345u;
        const double u = ((seed >> 16) & 0x7fff) / 32767.0;
        const double close = px * (1.0 + drift + (u - 0.5) * 0.02);
        b.day = 20260101 + i;
        b.open = px;
        b.high = (px > close ? px : close) * 1.004;
        b.low = (px < close ? px : close) * 0.996;
        b.close = close;
        b.vol = 1000.0;
        out->push_back(b);
        px = close;
    }
}

int main() {
    std::map<std::string, Series> market;
    std::map<std::string, LegSpec> specs;
    std::vector<std::string> names;
    int i;

    for (i = 0; i < kProds; i++) {
        std::vector<Bar> bars;
        char name[8];
        make_bars(i, &bars);
        snprintf(name, sizeof(name), "P%d", i);
        names.push_back(name);

        Series s;
        s.assign(bars);
        market[name] = s;

        LegSpec sp;
        sp.ct_val = 10.0;
        sp.margin_ratio = 0.12;
        sp.lot_sz = 1;
        sp.max_lots = 500.0;
        specs[name] = sp;
    }

    EngineCfg ecfg = sample_engine_cfg();
    std::vector<BookTarget> none;

    MomentumBook strat(names);
    Portfolio book(none, market, specs, ecfg);
    PortfolioResult res;
    book.run(&strat, 0.0, &res);

    printf("cross-section sample: %d instruments, %d-bar momentum, driven by on_bar\n",
           kProds, kLookback);
    printf("  days=%d  equity=%.2f  mdd=%.2f%%  sharpe=%.2f  fees=%.0f\n",
           res.days, res.equity_final, res.mdd * 100.0, res.sharpe, res.total_fees);
    return 0;
}
