/**
 * @file  cross_section.cpp
 * @brief Sample: a cross-sectional multi-factor book over synthetic instruments.
 *
 * Everything here is fake on purpose: the instruments ("AA" .. "HH") and their
 * bars are generated deterministically, and the factors are two arbitrary
 * numbers, so the sample demonstrates the mechanics without carrying any real
 * signal.
 *
 *   factor 1 = 20-bar momentum          (close / close[20] - 1)
 *   factor 2 = 10-bar reversal          -(close / close[10] - 1)
 *   score    = 0.5 * z(factor 1) + 0.5 * z(factor 2)
 *   book     = long the top 2, short the bottom 2, equal weights
 */
#include "sample_common.h"

#include "../include/qal/portfolio.h"

#include <math.h>
#include <string>

static const int kProds = 8;
static const int kBars = 400;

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
        const double ret = drift + (u - 0.5) * 0.02;
        const double close = px * (1.0 + ret);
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
    std::vector<Series> series(kProds);
    std::map<std::string, Series> smap;
    std::map<std::string, LegSpec> specs;
    std::vector<std::string> names;
    int i, d;

    for (i = 0; i < kProds; i++) {
        std::vector<Bar> bars;
        char name[8];
        make_bars(i, &bars);
        series[i].assign(bars);
        snprintf(name, sizeof(name), "P%d", i);
        names.push_back(name);
        smap[name] = series[i];
        LegSpec sp;
        sp.ct_val = 10.0;
        sp.margin_ratio = 0.12;
        sp.lot_sz = 1;
        sp.max_lots = 500.0;
        specs[name] = sp;
    }

    /* Build the daily books from the two fake factors. */
    std::vector<BookTarget> books;
    const int warmup = 20;
    for (d = warmup; d < kBars; d++) {
        std::vector<double> score(kProds, 0.0);
        double mu1 = 0.0, mu2 = 0.0, sd1 = 1.0, sd2 = 1.0;
        int k;

        for (k = 0; k < kProds; k++) {
            const double c = series[k][d].close;
            const double f1 = c / series[k][d - 20].close - 1.0;
            const double f2 = -(c / series[k][d - 10].close - 1.0);
            score[k] = f1 * 1e6 + f2;      /* temporary, replaced by z-scores below */
            mu1 += f1; mu2 += f2;
        }
        mu1 /= kProds; mu2 /= kProds;
        {
            double v1 = 0.0, v2 = 0.0;
            for (k = 0; k < kProds; k++) {
                const double c = series[k][d].close;
                const double f1 = c / series[k][d - 20].close - 1.0;
                const double f2 = -(c / series[k][d - 10].close - 1.0);
                v1 += (f1 - mu1) * (f1 - mu1);
                v2 += (f2 - mu2) * (f2 - mu2);
            }
            sd1 = sqrt(v1 / kProds); if (sd1 < 1e-12) sd1 = 1.0;
            sd2 = sqrt(v2 / kProds); if (sd2 < 1e-12) sd2 = 1.0;
            for (k = 0; k < kProds; k++) {
                const double c = series[k][d].close;
                const double f1 = c / series[k][d - 20].close - 1.0;
                const double f2 = -(c / series[k][d - 10].close - 1.0);
                score[k] = 0.5 * (f1 - mu1) / sd1 + 0.5 * (f2 - mu2) / sd2;
            }
        }

        /* Rank: long the top 2, short the bottom 2. */
        std::vector<int> order(kProds);
        for (k = 0; k < kProds; k++) order[k] = k;
        for (k = 0; k < kProds; k++) {
            int m;
            for (m = k + 1; m < kProds; m++) {
                if (score[order[m]] > score[order[k]]) {
                    const int t = order[k];
                    order[k] = order[m];
                    order[m] = t;
                }
            }
        }

        BookTarget book;
        book.day = series[0][d].day;
        for (k = 0; k < kProds; k++) {
            LegTarget leg;
            leg.prod = names[k];
            leg.dir = 0;
            leg.weight = 0.0;
            book.legs.push_back(leg);
        }
        for (k = 0; k < 2; k++) {
            const int hi = order[k];
            const int lo = order[kProds - 1 - k];
            book.legs[hi].dir = 1;
            book.legs[hi].weight = 0.5;
            book.legs[lo].dir = -1;
            book.legs[lo].weight = 0.5;
        }
        books.push_back(book);
    }

    EngineCfg ecfg = sample_engine_cfg();
    Portfolio book(books, smap, specs, ecfg);
    PortfolioResult res;
    book.run(0.0, &res);

    printf("cross-section sample: %d instruments, %d days\n", kProds, res.days);
    printf("  equity=%.2f  mdd=%.2f%%  sharpe=%.2f  fees=%.0f\n",
           res.equity_final, res.mdd * 100.0, res.sharpe, res.total_fees);
    return 0;
}
