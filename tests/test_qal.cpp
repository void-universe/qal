/**
 * @file  test_qal.cpp
 * @brief Unit and golden tests for the QAL backtest framework.
 *
 * The suite runs without any external test framework: failures increment a
 * counter and the process returns non-zero, so CTest reports them.
 *
 * Golden scenario (hand-computable):
 *   bars:  open/close = 100/101, 101/102, 102/103, 103/104
 *   strategy "BuyOnce" buys 1 lot as soon as it is flat.
 *   Engine queues the order on bar 1 and fills it at bar 2's OPEN (102),
 *   then liquidates at the last close (104) => PnL = 2.0, equity = 100002.
 *
 * This also proves there is no look-ahead: the fill price must be the NEXT
 * bar's open, never the decision bar's close.
 */
#include "../include/qal/qal.h"
#include "../include/qal/ta.h"
#include "../include/qal/ta_stream.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_failures;                                                    \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                \
    do {                                                                     \
        double _a = (a), _b = (b);                                           \
        ++g_checks;                                                          \
        if (fabs(_a - _b) > (eps)) {                                         \
            ++g_failures;                                                    \
            printf("FAIL %s:%d  %s=%.6f vs %s=%.6f (eps %.2g)\n",            \
                   __FILE__, __LINE__, #a, _a, #b, _b, (double)(eps));       \
        }                                                                    \
    } while (0)

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "."
#endif

/* ------------------------------------------------------------------ */
/* Toy strategies used by the golden tests.                            */
/* ------------------------------------------------------------------ */

/** @brief Buys one lot as soon as it is flat, then holds. */
class BuyOnce : public Strategy {
public:
    void init(const StrategyCfg&) {}
    void warmup_bar(const Bar&) {}
    int on_bar(const Bar&, int position, double, Order* out, int) {
        if (position != 0) return 0;
        out[0].side = SIDE_BUY;
        out[0].offset = OFFSET_OPEN;
        out[0].size = 1;
        out[0].type = TYPE_MARKET;
        out[0].price = 0.0;
        out[0].lever = 1.0;
        return 1;
    }
};

/** @brief Records every bar it sees, in order (used for the look-ahead test). */
class Recorder : public Strategy {
public:
    Recorder() : n_(0) {}
    void init(const StrategyCfg&) {}
    void warmup_bar(const Bar&) {}
    int on_bar(const Bar& bar, int, double, Order*, int) {
        if (n_ < 64) seen_[n_++] = bar.day;
        return 0;
    }
    int n_;
    int seen_[64];
};

/* ------------------------------------------------------------------ */
/* Unit tests                                                          */
/* ------------------------------------------------------------------ */

static void test_position_size() {
    Strategy* s = 0;
    BuyOnce toy;
    s = &toy;
    /* leverage = 0.3/0.12 = 2.5; raw = 100000*2.5/(2000*10) = 12.5 -> 13 lots */
    CHECK(s->position_size(100000.0, 0.3, 2000.0, 10.0, 0.12, 999999.0, 1) == 13);
    /* same inputs but a 0.5 lot step -> floor(12.5/0.5)=25 steps -> 12.5 lots */
    CHECK(s->position_size(100000.0, 0.3, 2000.0, 10.0, 0.12, 999999.0, 2) == 12);
    /* max_sz caps the result */
    CHECK(s->position_size(1000000.0, 0.3, 2000.0, 10.0, 0.12, 5.0, 1) == 5);
    /* degenerate inputs return 0 */
    CHECK(s->position_size(100000.0, 0.3, 0.0, 10.0, 0.12, 999999.0, 1) == 0);
    CHECK(s->position_size(100000.0, 0.3, 2000.0, 10.0, 0.0, 999999.0, 1) == 0);
}

static void test_tracker_roundtrip() {
    PositionTracker t;
    tracker_init(&t);
    /* open long 2 @100, ct_val 10, no fee */
    CHECK_NEAR(tracker_execute(&t, SIDE_BUY, 2, 100.0, 10.0, 1.0, 0.0), 0.0, 1e-9);
    CHECK(t.pos == 2);
    CHECK_NEAR(t.avg_ep, 100.0, 1e-12);
    /* add 2 @110 -> avg 105 */
    CHECK_NEAR(tracker_execute(&t, SIDE_BUY, 2, 110.0, 10.0, 1.0, 0.0), 0.0, 1e-9);
    CHECK(t.pos == 4);
    CHECK_NEAR(t.avg_ep, 105.0, 1e-12);
    /* close all 4 @120 -> (120-105)*4*10 = 600 */
    CHECK_NEAR(tracker_execute(&t, SIDE_SELL, 4, 120.0, 10.0, 1.0, 0.0), 600.0, 1e-9);
    CHECK(t.pos == 0);
    CHECK_NEAR(t.avg_ep, 0.0, 1e-12);
}

static void test_tracker_reverse() {
    PositionTracker t;
    tracker_init(&t);
    /* long 1 @100, then sell 3 @110: close 1 (+10*1) then open short 2 */
    tracker_execute(&t, SIDE_BUY, 1, 100.0, 1.0, 1.0, 0.0);
    CHECK_NEAR(tracker_execute(&t, SIDE_SELL, 3, 110.0, 1.0, 1.0, 0.0), 10.0, 1e-9);
    CHECK(t.pos == -2);
    CHECK_NEAR(t.avg_ep, 110.0, 1e-12);
}

static void test_metrics() {
    double eq[4];
    eq[0] = 100.0; eq[1] = 120.0; eq[2] = 90.0; eq[3] = 110.0;
    CHECK_NEAR(calc_mdd(eq, 4), -0.25, 1e-12);
    /* constant 1% daily return -> zero variance -> Sharpe defined as 0 */
    double flat[3];
    flat[0] = 100.0; flat[1] = 101.0; flat[2] = 102.01;
    CHECK_NEAR(calc_sharpe(flat, 3), 0.0, 1e-12);
    /* too few points */
    CHECK_NEAR(calc_mdd(eq, 0), 0.0, 1e-12);
    CHECK_NEAR(calc_sharpe(eq, 1), 0.0, 1e-12);
}

static void test_series_load() {
    char path[512];
    snprintf(path, sizeof(path), "%s/simple.csv", TEST_DATA_DIR);
    Series s;
    CHECK(s.load(path) == true);
    CHECK(s.size() == 4);
    CHECK(s[0].day == 20260105);
    CHECK_NEAR(s[0].close, 101.0, 1e-12);
    CHECK_NEAR(s[3].close, 104.0, 1e-12);
    /* missing file -> empty series */
    Series bad;
    CHECK(bad.load("no_such_file.csv") == false);
    CHECK(bad.size() == 0);
}

/* ------------------------------------------------------------------ */
/* Technical indicators                                                */
/* ------------------------------------------------------------------ */

/**
 * Build a 5-bar series: open=i, high=i+1, low=i-1, close=i.
 * True range is then 2 on every bar, which makes every expectation
 * hand-checkable.
 */
static void make_ta_series(Series* s) {
    std::vector<Bar> bars;
    int i;
    for (i = 1; i <= 5; i++) {
        Bar b;
        b.day = 20260100 + i;
        b.open = (double)i;
        b.high = (double)i + 1.0;
        b.low = (double)i - 1.0;
        b.close = (double)i;
        b.vol = 0.0;
        bars.push_back(b);
    }
    s->assign(bars);
}

static void test_ta() {
    Series s;
    std::vector<double> v;
    make_ta_series(&s);

    /* SMA(3) over 1..5 -> NaN, NaN, 2, 3, 4 */
    TA::sma(s, 3, v);
    CHECK(v.size() == 5);
    CHECK(v[0] != v[0]);
    CHECK(v[1] != v[1]);
    CHECK_NEAR(v[2], 2.0, 1e-12);
    CHECK_NEAR(v[3], 3.0, 1e-12);
    CHECK_NEAR(v[4], 4.0, 1e-12);

    /* EMA(3) seeded with the SMA -> 2, then 3, then 4 (alpha = 0.5) */
    TA::ema(s, 3, v);
    CHECK(v[1] != v[1]);
    CHECK_NEAR(v[2], 2.0, 1e-12);
    CHECK_NEAR(v[3], 3.0, 1e-12);
    CHECK_NEAR(v[4], 4.0, 1e-12);

    /* Rolling highest high / lowest low over 3 bars */
    TA::highest(s, 3, v);
    CHECK_NEAR(v[2], 4.0, 1e-12);
    CHECK_NEAR(v[4], 6.0, 1e-12);
    TA::lowest(s, 3, v);
    CHECK_NEAR(v[2], 0.0, 1e-12);
    CHECK_NEAR(v[4], 2.0, 1e-12);

    /* True range is 2 on every bar; ATR(2) stays at 2 as well */
    TA::true_range(s, v);
    CHECK_NEAR(v[0], 2.0, 1e-12);
    CHECK_NEAR(v[4], 2.0, 1e-12);
    TA::atr(s, 2, v);
    CHECK(v[0] != v[0]);
    CHECK_NEAR(v[1], 2.0, 1e-12);
    CHECK_NEAR(v[4], 2.0, 1e-12);

    /* SuperTrend: 4 hand-designed bars, period 2, multiplier 1.
       TR = 2,2,2,5 -> ATR(2) = 2,2,3.5
       trend = NaN, +1, +1, -1 ; line = NaN, 8, 9, 10.5 */
    {
        std::vector<Bar> st;
        const double hi[4]  = {10.0, 11.0, 12.0,  8.0};
        const double lo[4]  = { 8.0,  9.0, 10.0,  6.0};
        const double cl[4]  = { 9.0, 10.0, 11.0,  7.0};
        int k;
        for (k = 0; k < 4; k++) {
            Bar b;
            b.day = 20260200 + k;
            b.open = cl[k];
            b.high = hi[k];
            b.low = lo[k];
            b.close = cl[k];
            b.vol = 0.0;
            st.push_back(b);
        }
        s.assign(st);
        std::vector<double> tr_dir, tr_line;
        TA::supertrend(s, 2, 1.0, tr_dir, tr_line);
        CHECK(tr_dir[0] != tr_dir[0]);              /* NaN during warm-up */
        CHECK_NEAR(tr_dir[1], 1.0, 1e-12);
        CHECK_NEAR(tr_dir[2], 1.0, 1e-12);
        CHECK_NEAR(tr_dir[3], -1.0, 1e-12);
        CHECK_NEAR(tr_line[1], 8.0, 1e-12);
        CHECK_NEAR(tr_line[2], 9.0, 1e-12);
        CHECK_NEAR(tr_line[3], 10.5, 1e-12);
    }

    /* RSI(2) on an up-down series: closes 1,2,3,2,3 -> 100, 50, 75 */
    {
        std::vector<Bar> zig;
        const double closes[5] = {1.0, 2.0, 3.0, 2.0, 3.0};
        int k;
        for (k = 0; k < 5; k++) {
            Bar b;
            b.day = 20260100 + k;
            b.open = b.high = b.low = b.close = closes[k];
            b.vol = 0.0;
            zig.push_back(b);
        }
        s.assign(zig);
    }
    TA::rsi(s, 2, v);
    CHECK_NEAR(v[2], 100.0, 1e-9);
    CHECK_NEAR(v[3], 50.0, 1e-9);
    CHECK_NEAR(v[4], 75.0, 1e-9);
}

/* ------------------------------------------------------------------ */
/* Streaming indicators must match the batch ones bar by bar           */
/* ------------------------------------------------------------------ */

/** Deterministic 200-bar synthetic series for the equivalence test. */
static void make_long_series(Series* s) {
    std::vector<Bar> bars;
    unsigned seed = 7u;
    double px = 3000.0;
    int i;
    for (i = 0; i < 200; i++) {
        Bar b;
        seed = seed * 1103515245u + 12345u;
        const double u = ((seed >> 16) & 0x7fff) / 32767.0;
        const double close = px * (1.0 + (u - 0.5) * 0.02);
        b.day = 20260101 + i;
        b.open = px;
        b.high = (px > close ? px : close) * 1.003;
        b.low = (px < close ? px : close) * 0.997;
        b.close = close;
        b.vol = 0.0;
        bars.push_back(b);
        px = close;
    }
    s->assign(bars);
}

static void test_stream_matches_batch() {
    Series s;
    make_long_series(&s);
    const int n = s.size();

    {
        std::vector<double> batch;
        TA::sma(s, 20, batch);
        TA_SMA st(20);
        int i;
        double worst = 0.0;
        for (i = 0; i < n; i++) {
            st.update(s[i].close);
            if (st.ready()) {
                const double d = fabs(st.value() - batch[i]);
                if (d > worst) worst = d;
            }
        }
        CHECK_NEAR(worst, 0.0, 1e-9);
    }
    {
        std::vector<double> batch;
        TA::ema(s, 20, batch);
        TA_EMA st(20);
        int i;
        double worst = 0.0;
        for (i = 0; i < n; i++) {
            st.update(s[i].close);
            if (st.ready()) {
                const double d = fabs(st.value() - batch[i]);
                if (d > worst) worst = d;
            }
        }
        CHECK_NEAR(worst, 0.0, 1e-9);
    }
    {
        std::vector<double> batch;
        TA::atr(s, 14, batch);
        TA_ATR st(14);
        int i;
        double worst = 0.0;
        for (i = 0; i < n; i++) {
            st.update(s[i]);
            if (st.ready()) {
                const double d = fabs(st.value() - batch[i]);
                if (d > worst) worst = d;
            }
        }
        CHECK_NEAR(worst, 0.0, 1e-9);
    }
    {
        std::vector<double> batch;
        TA::rsi(s, 14, batch);
        TA_RSI st(14);
        int i;
        double worst = 0.0;
        for (i = 0; i < n; i++) {
            st.update(s[i].close);
            if (st.ready()) {
                const double d = fabs(st.value() - batch[i]);
                if (d > worst) worst = d;
            }
        }
        CHECK_NEAR(worst, 0.0, 1e-9);
    }
    {
        std::vector<double> hi, lo;
        TA::highest(s, 55, hi);
        TA::lowest(s, 55, lo);
        TA_Highest sh(55);
        TA_Lowest sl(55);
        int i;
        double worst = 0.0;
        for (i = 0; i < n; i++) {
            sh.update(s[i]);
            sl.update(s[i]);
            if (sh.ready()) {
                double d = fabs(sh.value() - hi[i]);
                if (d > worst) worst = d;
                d = fabs(sl.value() - lo[i]);
                if (d > worst) worst = d;
            }
        }
        CHECK_NEAR(worst, 0.0, 1e-9);
    }
    {
        std::vector<double> trend, line;
        TA::supertrend(s, 10, 3.0, trend, line);
        TA_SuperTrend st(10, 3.0, false);
        int i;
        int mismatches = 0;
        for (i = 0; i < n; i++) {
            st.update(s[i]);
            if (!st.ready()) continue;
            if (fabs(st.trend() - trend[i]) > 1e-12) mismatches++;
            if (fabs(st.line() - line[i]) > 1e-9) mismatches++;
        }
        CHECK(mismatches == 0);
    }
}

/* ------------------------------------------------------------------ */
/* Golden backtests                                                    */
/* ------------------------------------------------------------------ */

static void test_golden_buy_once_no_cost() {
    char path[512];
    snprintf(path, sizeof(path), "%s/simple.csv", TEST_DATA_DIR);
    Series s;
    CHECK(s.load(path));

    BuyOnce strat;
    StrategyCfg scfg;
    EngineCfg ecfg;
    ecfg.cap = 100000.0;
    ecfg.fee = 0.0;
    ecfg.slip = 0.0;
    ecfg.warmup = 0;
    ecfg.reinvest = 0.0;
    scfg.atr_period = 20;
    scfg.multiplier = 2.0;
    scfg.lev = 0.3;
    scfg.ct_val = 1.0;
    scfg.margin_ratio = 0.12;
    scfg.max_sz = 999999.0;
    scfg.lot_sz = 1;
    scfg.stop_loss_atr = 0.0;
    scfg.cooldown_bars = 0;
    strat.init(scfg);

    double eq[8];
    int pos[8];
    BtResult res;
    Engine eng(&strat);
    eng.run(s, ecfg, scfg, &res, eq, pos);

    /* Entry must fill at bar 2 open (102), exit at last close (104). */
    CHECK(eng.trade_count() == 2);
    CHECK(eng.trades()[0].day == 20260107);   /* bar index 2 -> day 20260107 */
    CHECK_NEAR(eng.trades()[0].price, 102.0, 1e-9);
    CHECK(eng.trades()[0].size == 1);
    CHECK_NEAR(eng.trades()[1].price, 104.0, 1e-9);
    CHECK_NEAR(res.equity_final, 100002.0, 1e-9);
    CHECK(res.trades == 2);
    CHECK(res.roundtrips == 1);
}

static void test_golden_buy_once_with_slip() {
    char path[512];
    snprintf(path, sizeof(path), "%s/simple.csv", TEST_DATA_DIR);
    Series s;
    CHECK(s.load(path));

    BuyOnce strat;
    StrategyCfg scfg;
    EngineCfg ecfg;
    ecfg.cap = 100000.0;
    ecfg.fee = 0.0;
    ecfg.slip = 0.001;      /* 10 bps each way */
    ecfg.warmup = 0;
    ecfg.reinvest = 0.0;
    scfg.ct_val = 1.0;
    scfg.margin_ratio = 0.12;
    scfg.max_sz = 999999.0;
    scfg.lot_sz = 1;
    strat.init(scfg);

    double eq[8];
    int pos[8];
    BtResult res;
    Engine eng(&strat);
    eng.run(s, ecfg, scfg, &res, eq, pos);

    /* buy at 102*(1.001)=102.102, sell at 104*(1-0.001)=103.896 */
    CHECK_NEAR(eng.trades()[0].price, 102.102, 1e-9);
    CHECK_NEAR(eng.trades()[1].price, 103.896, 1e-9);
    CHECK_NEAR(res.equity_final, 100000.0 + (103.896 - 102.102), 1e-9);
}

/* ------------------------------------------------------------------ */
/* Look-ahead / ordering checks                                        */
/* ------------------------------------------------------------------ */

static void test_no_lookahead() {
    char path[512];
    snprintf(path, sizeof(path), "%s/simple.csv", TEST_DATA_DIR);
    Series s;
    CHECK(s.load(path));

    Recorder rec;
    StrategyCfg scfg;
    EngineCfg ecfg;
    ecfg.cap = 100000.0;
    ecfg.fee = 0.0;
    ecfg.slip = 0.0;
    ecfg.warmup = 0;
    ecfg.reinvest = 0.0;
    scfg.ct_val = 1.0;
    scfg.margin_ratio = 0.12;
    scfg.max_sz = 999999.0;
    scfg.lot_sz = 1;
    rec.init(scfg);

    double eq[8];
    int pos[8];
    BtResult res;
    Engine eng(&rec);
    eng.run(s, ecfg, scfg, &res, eq, pos);

    /* Strategy only ever sees bars up to the current index, in order. */
    CHECK(rec.n_ == s.size() - 1);           /* loop starts at index 1 */
    CHECK(rec.seen_[0] == 20260106);
    CHECK(rec.seen_[rec.n_ - 1] == 20260108);
    /* equity never changes before the first fill */
    CHECK_NEAR(eq[1], 100000.0, 1e-9);
}

/* ------------------------------------------------------------------ */

int main() {
    test_position_size();
    test_tracker_roundtrip();
    test_tracker_reverse();
    test_metrics();
    test_series_load();
    test_ta();
    test_stream_matches_batch();
    test_golden_buy_once_no_cost();
    test_golden_buy_once_with_slip();
    test_no_lookahead();

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
