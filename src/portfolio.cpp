/**
 * @file  portfolio.cpp
 * @brief Multi-instrument book driver (mechanics only).
 */
#include "../include/qal/portfolio.h"
#include "../include/qal/exec.h"
#include "../include/qal/metrics.h"

#include <math.h>
#include <string.h>

struct Portfolio::Impl {
    std::vector<BookTarget> sched;
    std::map<std::string, Series> series;
    std::map<std::string, LegSpec> specs;
    EngineCfg cfg;
    std::map<std::string, PositionTracker> tr;
    std::map<std::string, double> realized;
    double fees;
    int roundtrips;

    /** @brief Equity of the book marked to @p day's closes. */
    double mark(int day) const {
        double eq = cfg.cap;
        std::map<std::string, PositionTracker>::const_iterator it;
        for (it = tr.begin(); it != tr.end(); ++it) {
            const PositionTracker& t = it->second;
            double px = 0.0;
            const Series& se = series.find(it->first)->second;
            int i;
            for (i = 0; i < se.size(); i++) {
                if (se[i].day == day) { px = se[i].close; break; }
            }
            std::map<std::string, double>::const_iterator r = realized.find(it->first);
            if (r != realized.end()) eq += r->second;
            if (t.pos != 0 && px > 0.0) {
                const LegSpec& sp = specs.find(it->first)->second;
                eq += (double)t.pos * sp.ct_val * (px - t.avg_ep);
            }
        }
        return eq;
    }
};

Portfolio::Portfolio(const std::vector<BookTarget>& schedules,
                     const std::map<std::string, Series>& series,
                     const std::map<std::string, LegSpec>& specs,
                     const EngineCfg& cfg) {
    impl_ = new Impl();
    impl_->sched = schedules;
    impl_->series = series;
    impl_->specs = specs;
    impl_->cfg = cfg;
    impl_->fees = 0.0;
    impl_->roundtrips = 0;
    std::map<std::string, Series>::const_iterator it;
    for (it = series.begin(); it != series.end(); ++it) {
        PositionTracker t;
        tracker_init(&t);
        impl_->tr[it->first] = t;
        impl_->realized[it->first] = 0.0;
    }
}

Portfolio::~Portfolio() {
    delete impl_;
    impl_ = 0;
}

/** @brief Mark the book to a close price of each instrument. */
static double mark(const Portfolio::Impl* p, int day) {
    double eq = p->cfg.cap;
    std::map<std::string, PositionTracker>::const_iterator it;
    for (it = p->tr.begin(); it != p->tr.end(); ++it) {
        const PositionTracker& t = it->second;
        double px = 0.0;
        const Series& s = p->series.find(it->first)->second;
        int i;
        for (i = 0; i < s.size(); i++) {
            if (s[i].day == day) { px = s[i].close; break; }
        }
        std::map<std::string, double>::const_iterator r = p->realized.find(it->first);
        if (r != p->realized.end()) eq += r->second;
        if (t.pos != 0 && px > 0.0) {
            const LegSpec& sp = p->specs.find(it->first)->second;
            eq += (double)t.pos * sp.ct_val * (px - t.avg_ep);
        }
    }
    return eq;
}

/** --- MarketView ------------------------------------------------------- */

MarketView::MarketView(const std::map<std::string, Series>* market, int day)
    : market_(market), day_(day) {}

static int index_of_day(const Series& s, int day) {
    int i;
    for (i = 0; i < s.size(); i++) if (s[i].day == day) return i;
    return -1;
}

bool MarketView::has(const std::string& prod) const {
    std::map<std::string, Series>::const_iterator it = market_->find(prod);
    if (it == market_->end()) return false;
    return index_of_day(it->second, day_) >= 0;
}

double MarketView::close_back(const std::string& prod, int back) const {
    std::map<std::string, Series>::const_iterator it = market_->find(prod);
    int i;
    if (it == market_->end()) return 0.0;
    i = index_of_day(it->second, day_);
    if (i < 0 || i - back < 0) return 0.0;
    return it->second[i - back].close;
}

Bar MarketView::bar(const std::string& prod) const {
    Bar zero;
    std::map<std::string, Series>::const_iterator it = market_->find(prod);
    int i;
    zero.day = day_; zero.open = zero.high = zero.low = zero.close = 0.0; zero.vol = 0.0;
    if (it == market_->end()) return zero;
    i = index_of_day(it->second, day_);
    if (i < 0) return zero;
    return it->second[i];
}

void Portfolio::run(BookStrategy* strat, double target_vol, PortfolioResult* res) {
    /* Materialise the days from the market, then reuse the regular driver. */
    std::vector<BookTarget> books;
    std::map<std::string, Series>::const_iterator it;
    std::map<int, int> counts;
    std::map<int, int>::const_iterator cit;
    for (it = impl_->series.begin(); it != impl_->series.end(); ++it) {
        int i;
        for (i = 0; i < it->second.size(); i++) counts[it->second[i].day]++;
    }
    for (cit = counts.begin(); cit != counts.end(); ++cit) {
        BookTarget book;
        book.day = cit->first;
        if (cit->second < (int)impl_->series.size()) continue;   /* keep full days */
        books.push_back(book);
    }
    {
        std::vector<BookTarget> sched;
        size_t k;
        for (k = 0; k < books.size(); ++k) {
            BookTarget book = books[k];
            MarketView view(&impl_->series, book.day);
            strat->on_bar(view, &book);
            book.day = books[k].day;
            sched.push_back(book);
        }
        impl_->sched = sched;
    }
    run(target_vol, res);
}

void Portfolio::run(double target_vol, PortfolioResult* res) {
    const double cap = impl_->cfg.cap;
    std::vector<double> eq_hist;
    std::vector<double> pnl_hist;
    double prev_eq = cap;
    size_t k;
    int i;

    for (k = 0; k < impl_->sched.size(); ++k) {
        const BookTarget& book = impl_->sched[k];
        const int day = book.day;

        /* 1. Mark the book before trading (previous close basis). */
        const double eq_before = impl_->mark(day);

        /* 2. Volatility overlay: scale exposure by target / realised. */
        double scale = 1.0;
        if (target_vol > 0.0 && pnl_hist.size() >= 20) {
            const size_t n = pnl_hist.size();
            const size_t from = n > 60 ? n - 60 : 0;
            double mean = 0.0, var = 0.0;
            size_t j;
            for (j = from; j < n; j++) mean += pnl_hist[j];
            mean /= (double)(n - from);
            for (j = from; j < n; j++) var += (pnl_hist[j] - mean) * (pnl_hist[j] - mean);
            var /= (double)(n - from);
            const double vol = sqrt(var) * sqrt(252.0);
            if (vol > 1e-9) {
                scale = target_vol / vol;
                if (scale < 0.2) scale = 0.2;
                if (scale > 2.0) scale = 2.0;
            }
        }

        /* 3. Trade each leg towards its target. */
        for (i = 0; i < (int)book.legs.size(); ++i) {
            const LegTarget& leg = book.legs[i];
            std::map<std::string, LegSpec>::const_iterator si = impl_->specs.find(leg.prod);
            std::map<std::string, Series>::const_iterator di = impl_->series.find(leg.prod);
            if (si == impl_->specs.end() || di == impl_->series.end()) continue;
            const LegSpec& sp = si->second;
            const Series& s = di->second;

            double px = 0.0;
            int j;
            for (j = 0; j < s.size(); j++) {
                if (s[j].day == day) { px = s[j].close; break; }
            }
            if (px <= 0.0) continue;

            double notional = eq_before * leg.weight * scale;
            double raw = notional / (px * sp.ct_val);
            int target = (int)floor(raw / (double)sp.lot_sz + 0.5) * sp.lot_sz;
            if (target > (int)sp.max_lots) target = (int)sp.max_lots;
            if (leg.dir == 0) target = 0;
            else target *= leg.dir;

            PositionTracker& t = impl_->tr[leg.prod];
            const int delta = target - t.pos;
            if (delta == 0) continue;

            const int side = delta > 0 ? SIDE_BUY : SIDE_SELL;
            const double fill = next_open_fill_px(side, px, impl_->cfg.slip);
            const double pnl = tracker_execute(&t, side, delta > 0 ? delta : -delta,
                                               fill, sp.ct_val, 1.0, impl_->cfg.fee);
            impl_->realized[leg.prod] += pnl;
            impl_->fees += (double)(delta > 0 ? delta : -delta) * fill * sp.ct_val * impl_->cfg.fee;
            if (t.pos == 0) impl_->roundtrips++;
        }

        /* 4. Record the day. */
        const double eq_after = impl_->mark(day);
        const double pnl = eq_after - prev_eq;
        pnl_hist.push_back(pnl);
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
}
