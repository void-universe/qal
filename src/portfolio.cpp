/**
 * @file  portfolio.cpp
 * @brief Multi-instrument book driver (mechanics only).
 */
#include "../include/qal/portfolio.h"
#include "../include/qal/exec.h"
#include "../include/qal/position.h"
#include "../include/qal/metrics.h"

#include <map>
#include <math.h>
#include <string.h>

struct Portfolio::Impl {
    std::vector<Series> series;
    std::vector<LegSpec> specs;
    EngineCfg cfg;
    std::vector<PositionTracker> tr;
    std::vector<double> realized;
    double fees;
    int roundtrips;

    double mark(int day) const {
        double eq = cfg.cap;
        size_t k;
        for (k = 0; k < tr.size(); ++k) {
            const PositionTracker& t = tr[k];
            const Series& se = series[k];
            double px = 0.0;
            int i;
            for (i = se.size() - 1; i >= 0; --i) {
                if (se[i].day == day) { px = se[i].close; break; }
                if (se[i].day < day) break;
            }
            eq += realized[k];
            if (t.pos != 0 && px > 0.0) {
                eq += (double)t.pos * specs[k].ct_val * (px - t.avg_ep);
            }
        }
        return eq;
    }
};

Portfolio::Portfolio(const std::vector<Series>& market,
                     const std::vector<LegSpec>& specs,
                     const EngineCfg& cfg) {
    impl_ = new Impl();
    impl_->series = market;
    impl_->specs = specs;
    impl_->cfg = cfg;
    impl_->fees = 0.0;
    impl_->roundtrips = 0;
    impl_->tr.resize(market.size());
    impl_->realized.assign(market.size(), 0.0);
    size_t i;
    for (i = 0; i < impl_->tr.size(); ++i) tracker_init(&impl_->tr[i]);
}

Portfolio::~Portfolio() {
    delete impl_;
    impl_ = 0;
}

void Portfolio::run(Strategy* strat, double target_vol, PortfolioResult* res) {
    const double cap = impl_->cfg.cap;
    std::vector<double> eq_hist;
    std::vector<double> pnl_hist;
    double prev_eq = cap;
    std::map<int, int> counts;
    std::map<int, int>::const_iterator cit;
    size_t k;

    /* Append-only views: the strategy must only see bars up to today, and each
     * day only advances the cursor by the new bars (O(N) per day, not O(N*T)). */
    std::vector<Series> view(impl_->series.size());
    std::vector<int> cursor(impl_->series.size(), 0);

    for (k = 0; k < impl_->series.size(); ++k) {
        int i;
        for (i = 0; i < impl_->series[k].size(); i++) counts[impl_->series[k][i].day]++;
    }

    EngineCfg ecfg = impl_->cfg;
    StrategyCfg scfg;
    scfg.lev = 1.0;
    scfg.margin_ratio = 1.0;
    scfg.ct_val = 1.0;
    scfg.lot_sz = 1;
    scfg.max_sz = 1e9;
    scfg.atr_period = 20;
    scfg.multiplier = 2.0;
    scfg.stop_loss_atr = 0.0;
    scfg.cooldown_bars = 0;
    strat->init(scfg);

    for (cit = counts.begin(); cit != counts.end(); ++cit) {
        const int day = cit->first;
        if (cit->second < 2) continue;   /* a day needs at least two legs */

        const double eq_before = impl_->mark(day);

        double scale = 1.0;
        if (target_vol > 0.0 && pnl_hist.size() >= 20) {
            const size_t n = pnl_hist.size();
            const size_t from = n > 60 ? n - 60 : 0;
            double mean = 0.0, var = 0.0;
            size_t j;
            for (j = from; j < n; j++) mean += pnl_hist[j];
            mean /= (double)(n - from);
            for (j = from; j < n; j++) var += (pnl_hist[j] - mean) * (pnl_hist[j] - mean);
            var /= (n - from > 1) ? (double)(n - from - 1) : 1.0;
            const double vol = sqrt(var) * sqrt(252.0);
            if (vol > 1e-9) {
                scale = target_vol / vol;
                if (scale < 0.2) scale = 0.2;
                if (scale > 2.0) scale = 2.0;
            }
        }

        /* Ask the strategy for today's book (it only sees bars up to today). */
        for (k = 0; k < impl_->series.size(); ++k) {
            const Series& full = impl_->series[k];
            while (cursor[k] < (int)full.size() && full[cursor[k]].day <= day) {
                view[k].push_back(full[cursor[k]]);
                cursor[k]++;
            }
        }
        BookTarget book;
        strat->on_bar(ts_from_day(day), view, &book);

        int i;
        for (i = 0; i < (int)book.legs.size(); ++i) {
            const LegTarget& leg = book.legs[i];
            if (leg.id < 0 || leg.id >= (int)impl_->specs.size()) continue;
            const LegSpec& sp = impl_->specs[leg.id];
            const Series& s = impl_->series[leg.id];
            double px = 0.0;
            int j;
            for (j = s.size() - 1; j >= 0; --j) {
                if (s[j].day == day) { px = s[j].close; break; }
                if (s[j].day < day) break;
            }
            if (px <= 0.0) continue;

            double raw = eq_before * leg.weight * scale / (px * sp.ct_val);
            int target = (int)floor(raw / (double)sp.lot_sz + 0.5) * sp.lot_sz;
            if (target > (int)sp.max_lots) target = (int)sp.max_lots;
            if (leg.dir == 0) target = 0;
            else target *= leg.dir;

            PositionTracker& t = impl_->tr[leg.id];
            const int delta = target - t.pos;
            if (delta == 0) continue;

            const int side = delta > 0 ? SIDE_BUY : SIDE_SELL;
            const double fill = next_open_fill_px(side, px, impl_->cfg.slip);
            const int sz = delta > 0 ? delta : -delta;
            const double pnl = tracker_execute(&t, side, sz, fill, sp.ct_val, 1.0, impl_->cfg.fee);
            impl_->realized[leg.id] += pnl;
            impl_->fees += (double)sz * fill * sp.ct_val * impl_->cfg.fee;
            if (t.pos == 0) impl_->roundtrips++;
        }

        const double eq_after = impl_->mark(day);
        /* Vol targeting must look at *returns*: a scale computed from absolute
         * P&L (yuan) is dimensionally wrong and pins the book at the clip floor. */
        pnl_hist.push_back(prev_eq > 0.0 ? (eq_after - prev_eq) / prev_eq : 0.0);
        eq_hist.push_back(eq_after);
        prev_eq = eq_after;
    }

    res->days = (int)eq_hist.size();
    res->equity_final = eq_hist.empty() ? cap : eq_hist.back();
    res->total_fees = impl_->fees;
    res->roundtrips = impl_->roundtrips;
    if (!eq_hist.empty()) {
        res->mdd = calc_mdd(&eq_hist[0], (int)eq_hist.size());
        res->sharpe = calc_sharpe(&eq_hist[0], (int)eq_hist.size());
    } else {
        res->mdd = 0.0;
        res->sharpe = 0.0;
    }
    daily_pnl_ = pnl_hist;
    (void)ecfg;
}
