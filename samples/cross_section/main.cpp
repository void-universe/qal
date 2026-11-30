/**
 * @file  cross_section/main.cpp
 * @brief Sample: cross-sectional momentum book, driven bar by bar.
 *
 * The same Strategy interface as the single-instrument samples: the callback
 * receives the universe (here 8 synthetic instruments) and returns a target
 * book. Long the top 2 by 20-bar momentum, short the bottom 2, equal weights.
 */
#include "../sample_common.h"

#include "../../include/qal/portfolio.h"

#include <math.h>
#include <string>

static const int kProds = 8;
static const int kBars = 400;
static const int kLookback = 20;

/** @brief Long the top 2 / short the bottom 2 by 20-bar momentum. */
class MomentumBook : public Strategy {
public:
    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        std::vector<double> score(kProds, 0.0);
        std::vector<int> order(kProds);
        int k, m;

        for (k = 0; k < kProds; k++) {
            const Series& s = market[k];
            const int i = s.size() - 1;
            if (i >= kLookback && s.has_ts(now)) {
                const double past = s[i - kLookback].close;
                score[k] = (past > 0.0) ? s[i].close / past - 1.0 : 0.0;
            } else {
                score[k] = 0.0;
            }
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
            leg.id = k;
            leg.dir = 0;
            leg.weight = 0.0;
            out->legs.push_back(leg);
        }
        for (k = 0; k < 2; k++) {
            out->legs[order[k]].dir = 1;
            out->legs[order[k]].weight = 0.5;
            out->legs[order[kProds - 1 - k]].dir = -1;
            out->legs[order[kProds - 1 - k]].weight = 0.5;
        }
    }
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
        b.ts = ts_from_day(b.day);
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
    std::vector<Series> market;
    std::vector<LegSpec> specs;
    int i;

    for (i = 0; i < kProds; i++) {
        std::vector<Bar> bars;
        make_bars(i, &bars);
        Series s;
        s.assign(bars);
        market.push_back(s);

        LegSpec sp;
        sp.ct_val = 10.0;
        sp.margin_ratio = 0.12;
        sp.lot_sz = 1;
        sp.max_lots = 500.0;
        specs.push_back(sp);
    }

    EngineCfg ecfg = sample_engine_cfg();
    MomentumBook strat;
    Portfolio book(market, specs, ecfg);
    PortfolioResult res;
    book.run(&strat, 0.0, &res);

    printf("cross-section sample: %d instruments, %d-bar momentum, driven by on_bar\n",
           kProds, kLookback);
    printf("  days=%d  equity=%.2f  mdd=%.2f%%  sharpe=%.2f  fees=%.0f\n",
           res.days, res.equity_final, res.mdd * 100.0, res.sharpe, res.total_fees);
    return 0;
}
