/**
 * @file  engine.cpp
 * @brief Backtest engine implementation (mirrors BacktestEngine.run).
 */
#include "../include/qal/engine.h"
#include "../include/qal/metrics.h"
#include "../include/qal/exec.h"

#include <string.h>
#include <math.h>

/* Cache hint: pull the bar we will need in a few iterations into L1. */
#if defined(_MSC_VER)
#include <intrin.h>
#define QAL_PREFETCH(p) _mm_prefetch((const char*)(p), _MM_HINT_T0)
#elif defined(__GNUC__)
#define QAL_PREFETCH(p) __builtin_prefetch((p), 0, 3)
#else
#define QAL_PREFETCH(p) ((void)0)
#endif
#define QAL_PREFETCH_DIST 8

/**
 * @brief Constructor.
 * @param[in] s Strategy instance (borrowed, not owned).
 */
Engine::Engine(Strategy* s) {
    strategy_ = s;
}

/** @brief Destructor; trades_ is released by std::vector. */
Engine::~Engine() {
}

/**
 * @brief Append one fill to the trade log.
 * @param[in] day   Trading day.
 * @param[in] idx   Bar index.
 * @param[in] side  +1 buy, -1 sell.
 * @param[in] size  Lots.
 * @param[in] px    Fill price.
 * @param[in] pnl   Realised P&L.
 */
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
 * @brief Run the backtest over a bar series.
 * @param[in]  series   Bar series (>= 2 bars).
 * @param[in]  ecfg     Engine parameters.
 * @param[in]  scfg     Strategy parameters.
 * @param[out] res      Aggregate result.
 * @param[out] eq_curve Daily equity, buffer size >= series.size().
 * @param[out] pos_log  Daily position, buffer size >= series.size().
 */
void Engine::run(const Series& series, const EngineCfg& ecfg, const StrategyCfg& scfg,
                 BtResult* res, double* eq_curve, int* pos_log) {
    PositionTracker tr;
    Order orders[8];
    const int n = series.size();
    int i, k;
    double E = ecfg.cap;
    double total_fee = 0.0;
    int roundtrips = 0;
    int pending_size = 0;
    int pending_side = 0;
    int ruins_at = -1;

    memset(res, 0, sizeof(*res));
    trades_.clear();
    trades_.reserve((size_t)(n / 2 + 8));   /* amortise the trade-log growth */
    tracker_init(&tr);
    if (n <= 0) return;

    eq_curve[0] = E;
    pos_log[0] = 0;
    strategy_->warmup_bar(series[0]);      /* bar 0 must also feed the indicators */

    for (i = 1; i < n; i++) {
        if (i + QAL_PREFETCH_DIST < n) QAL_PREFETCH(&series[i + QAL_PREFETCH_DIST]);

        /* Step 1: market orders queued on the previous bar -> fill at today's open. */
        if (pending_size != 0) {
            double fill = next_open_fill_px(pending_side, series[i].open, ecfg.slip);
            double pnl = tracker_execute(&tr, pending_side, pending_size, fill,
                                         scfg.ct_val, 1.0, ecfg.fee);
            total_fee += (double)pending_size * fill * scfg.ct_val * ecfg.fee;
            E += pnl;
            add_trade(series[i].day, i, pending_side, pending_size, fill, pnl);
            if (tr.pos == 0) roundtrips++;
            pending_size = 0;
            pending_side = 0;
        }

        /* Step 2: margin liquidation (MMR = margin_ratio * 0.5). */
        if (tr.pos != 0 && tr.avg_ep > 0.0) {
            double mmr = scfg.margin_ratio * 0.5;
            double liq_px;
            int    hit;
            if (tr.pos > 0) {
                liq_px = tr.avg_ep * (1.0 - scfg.margin_ratio + mmr);
                hit = series[i].low <= liq_px;
            } else {
                liq_px = tr.avg_ep * (1.0 + scfg.margin_ratio - mmr);
                hit = series[i].high >= liq_px;
            }
            if (hit) {
                int side = tr.pos > 0 ? SIDE_SELL : SIDE_BUY;
                double fill = next_open_fill_px(side, liq_px, ecfg.slip);
                int sz = abs(tr.pos);
                double liq_pnl = tracker_execute(&tr, side, sz, fill, scfg.ct_val,
                                                 1.0, ecfg.fee);
                total_fee += (double)sz * fill * scfg.ct_val * ecfg.fee;
                E += liq_pnl;
                add_trade(series[i].day, i, side, sz, fill, liq_pnl);
                roundtrips++;
                pending_size = 0;
                pending_side = 0;
                eq_curve[i] = E;
                pos_log[i] = tr.pos;
                continue;   /* Python skips the rest of the bar after liquidation */
            }
        }

        /* Step 3: update indicators. */
        strategy_->warmup_bar(series[i]);
        if (i < ecfg.warmup) {          /* warm-up period: no orders */
            eq_curve[i] = E;
            pos_log[i] = tr.pos;
            continue;
        }

        /* Step 4: ask the strategy for orders. */
        double eq_size = ecfg.cap + (E - ecfg.cap) * ecfg.reinvest;
        int n_ord = strategy_->on_bar(series[i], tr.pos, eq_size, orders, 8);

        /* Step 5: queue market orders for the next bar. */
        for (k = 0; k < n_ord; k++) {
            if (orders[k].type != TYPE_MARKET) continue;
            pending_side = orders[k].side;
            pending_size = orders[k].size;
        }
        eq_curve[i] = E;
        pos_log[i] = tr.pos;

        /* Ruin: stop trading once equity is exhausted (matches the Python engine). */
        if (E <= 0.0) {
            ruins_at = i;
            break;
        }
    }

    /* End-of-series liquidation. */
    if (tr.pos != 0) {
        int side = tr.pos > 0 ? SIDE_SELL : SIDE_BUY;
        int last_sz = abs(tr.pos);
        double fill = next_open_fill_px(side, series[n - 1].close, ecfg.slip);
        double pnl = tracker_execute(&tr, side, last_sz, fill, scfg.ct_val, 1.0, ecfg.fee);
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
    res->bars = (ruins_at >= 0) ? (ruins_at + 1) : n;   /* stop counting after ruin */
}
