/**
 * @file  engine.cpp
 * @brief Single-instrument driver: target weight in, next-open fill out.
 */
#include "../include/qal/engine.h"
#include "../include/qal/exec.h"
#include "../include/qal/metrics.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

Engine::Engine(Strategy* s) {
    strategy_ = s;
}

Engine::~Engine() {
}

void Engine::add_trade(int day, int idx, int side, int size, double px, double pnl) {
    TradeRec t;
    t.day = day;
    t.idx = idx;
    t.side = side;
    t.size = size;
    t.price = px;
    t.pnl = pnl;
    trades_.push_back(t);
}

/**
 * @brief Convert a target weight into lots.
 *
 * notional = equity * (lev / margin) * weight, so weight = 1 reproduces the
 * classic `position_size` formula used by the single-instrument strategies.
 */
static int lots_from_weight(double equity, double lev, double margin, double weight,
                            double price, double ct_val, int lot_sz, double max_lots) {
    double raw, sz;
    if (price <= 0.0 || ct_val <= 0.0 || lot_sz <= 0 || margin <= 0.0) return 0;
    raw = equity * (lev / margin) * weight / (price * ct_val);
    sz = floor(raw / (double)lot_sz + 0.5) * (double)lot_sz;
    if (sz < 0.0) sz = 0.0;
    if (sz > max_lots) sz = max_lots;
    return (int)sz;
}

void Engine::run(const Series& series, const EngineCfg& ecfg, const StrategyCfg& scfg,
                 BtResult* res, double* eq_curve, int* pos_log) {
    PositionTracker tr;
    const int n = series.size();
    int i;
    double E = ecfg.cap;
    double total_fee = 0.0;
    int roundtrips = 0;

    int pending_dir = 0;
    double pending_weight = 0.0;
    bool has_pending = false;
    bool sees_bar0 = false;          /* include bar 0 in the market view */

    Series acc;                       /* bars up to and including the current one */
    std::vector<Series> market(1);

    memset(res, 0, sizeof(*res));
    trades_.clear();
    tracker_init(&tr);
    if (n <= 0) return;

    strategy_->init(scfg);

    eq_curve[0] = E;
    pos_log[0] = 0;

    for (i = 1; i < n; i++) {
        /* Step 1: fill the target queued on the previous bar at today's open.
         * The engine only trades on a direction change or a flat signal, so a
         * steady target does not churn lots every bar. */
        if (has_pending) {
            const int cur_dir = (tr.pos > 0) ? 1 : (tr.pos < 0 ? -1 : 0);
            if (pending_dir != cur_dir) {
                const double eq_size = ecfg.cap + (E - ecfg.cap) * ecfg.reinvest;
                /* Close the existing position first (its own fill and fee). */
                if (tr.pos != 0) {
                    const int side = tr.pos > 0 ? SIDE_SELL : SIDE_BUY;
                    const int sz = tr.pos > 0 ? tr.pos : -tr.pos;
                    const double fill = next_open_fill_px(side, series[i].open, ecfg.slip);
                    const double pnl = tracker_execute(&tr, side, sz, fill, scfg.ct_val,
                                                       1.0, ecfg.fee);
                    total_fee += (double)sz * fill * scfg.ct_val * ecfg.fee;
                    E += pnl;
                    add_trade(series[i].day, i, side, sz, fill, pnl);
                    roundtrips++;
                }
                /* Then open the new direction (a second fill, like the Python engine). */
                if (pending_dir != 0 && tr.pos == 0) {
                    const int dir = pending_dir;
                    const double px = next_open_fill_px(dir > 0 ? SIDE_BUY : SIDE_SELL,
                                                        series[i].open, ecfg.slip);
                    const int lots = lots_from_weight(eq_size, scfg.lev, scfg.margin_ratio,
                                                      pending_weight, px, scfg.ct_val,
                                                      scfg.lot_sz, scfg.max_sz);
                    if (lots > 0) {
                        const int side = dir > 0 ? SIDE_BUY : SIDE_SELL;
                        const double pnl = tracker_execute(&tr, side, lots, px, scfg.ct_val,
                                                           1.0, ecfg.fee);
                        total_fee += (double)lots * px * scfg.ct_val * ecfg.fee;
                        E += pnl;
                        add_trade(series[i].day, i, side, lots, px, pnl);
                    }
                }
            }
            has_pending = false;
        }

        /* Step 2: margin liquidation. */
        if (tr.pos != 0 && tr.avg_ep > 0.0) {
            const double mmr = scfg.margin_ratio * 0.5;
            double liq_px;
            int hit;
            if (tr.pos > 0) {
                liq_px = tr.avg_ep * (1.0 - scfg.margin_ratio + mmr);
                hit = series[i].low <= liq_px;
            } else {
                liq_px = tr.avg_ep * (1.0 + scfg.margin_ratio - mmr);
                hit = series[i].high >= liq_px;
            }
            if (hit) {
                const int side = tr.pos > 0 ? SIDE_SELL : SIDE_BUY;
                const double fill = next_open_fill_px(side, liq_px, ecfg.slip);
                const int sz = tr.pos > 0 ? tr.pos : -tr.pos;
                const double pnl = tracker_execute(&tr, side, sz, fill, scfg.ct_val,
                                                   1.0, ecfg.fee);
                total_fee += (double)sz * fill * scfg.ct_val * ecfg.fee;
                E += pnl;
                add_trade(series[i].day, i, side, sz, fill, pnl);
                roundtrips++;
                has_pending = false;
                eq_curve[i] = E;
                pos_log[i] = tr.pos;
                continue;
            }
        }

        /* Step 3: extend the market view and ask the strategy. */
        if (!sees_bar0) {
            acc.push_back(series[0]);
            sees_bar0 = true;
        }
        acc.push_back(series[i]);
        market[0] = acc;

        /* Warm-up: indicators advance, but no signal is taken yet. */
        if (i < ecfg.warmup) {
            eq_curve[i] = E;
            pos_log[i] = tr.pos;
            continue;
        }

        BookTarget book;
        strategy_->on_bar(series[i].ts, market, &book);

        /* A single-instrument run applies only the first leg. Warn once if a
         * multi-instrument book is fed to the wrong driver. */
        if (book.legs.size() > 1) {
            static bool warned_multi_leg = false;
            if (!warned_multi_leg) {
                fprintf(stderr, "qal: Engine applies only book.legs[0]; "
                                "use Portfolio for multi-instrument books\n");
                warned_multi_leg = true;
            }
        }

        if (!book.legs.empty() && book.legs[0].dir != 0) {
            pending_dir = book.legs[0].dir;
            pending_weight = book.legs[0].weight;
            has_pending = true;
        } else {
            pending_dir = 0;
            pending_weight = 0.0;
            has_pending = true;       /* flat target still has to be applied */
        }

        eq_curve[i] = E;
        pos_log[i] = tr.pos;

        if (E <= 0.0) break;
    }

    /* End-of-series liquidation. */
    if (tr.pos != 0) {
        const int side = tr.pos > 0 ? SIDE_SELL : SIDE_BUY;
        const int last_sz = tr.pos > 0 ? tr.pos : -tr.pos;
        const double fill = next_open_fill_px(side, series[n - 1].close, ecfg.slip);
        const double pnl = tracker_execute(&tr, side, last_sz, fill, scfg.ct_val, 1.0, ecfg.fee);
        total_fee += (double)last_sz * fill * scfg.ct_val * ecfg.fee;
        E += pnl;
        add_trade(series[n - 1].day, n - 1, side, last_sz, fill, pnl);
        roundtrips++;
    }

    res->bars = n;
    res->trades = trade_count();
    res->roundtrips = roundtrips;
    res->equity_final = E;
    res->cagr = (E > 0.0 && ecfg.cap > 0.0) ? pow(E / ecfg.cap, 252.0 / (double)n) - 1.0 : -1.0;
    res->mdd = calc_mdd(eq_curve, n);
    res->sharpe = calc_sharpe(eq_curve, n);
    res->total_fee = total_fee;
    res->win_rate = 0.0;
    res->final_pos = tr.pos;
}
