/**
 * @file  bench.cpp
 * @brief Throughput benchmark for the QAL engine.
 *
 * Generates a synthetic bar series, then measures:
 *   1. CSV loading (Series::load)
 *   2. Engine throughput with a "hold" strategy   (minimum turnover)
 *   3. Engine throughput with a "flip" strategy   (maximum turnover, worst case)
 *
 * Usage: qal_bench [bars] [repeats]
 *        defaults: 250000 bars, 3 repeats
 */
#include "../include/qal/qal.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <vector>

/* ------------------------------------------------------------------ */

/** @brief Deterministic pseudo-random price walk. */
static double next_price(double px, unsigned* seed) {
    *seed = (*seed) * 1103515245u + 12345u;
    double u = ((*seed >> 16) & 0x7fff) / 32767.0;   /* [0,1] */
    double step = (u - 0.5) * 0.01;                  /* +-0.5% */
    return px * (1.0 + step);
}

/** @brief Write a synthetic CSV; returns number of bars written. */
static int gen_csv(const char* path, int n, double start_px) {
    FILE* f = fopen(path, "w");
    unsigned seed = 12345u;
    double px = start_px;
    int i;
    if (!f) return 0;
    fprintf(f, "day,open,high,low,close\n");
    for (i = 0; i < n; i++) {
        double o = px;
        double c = next_price(px, &seed);
        double h = (o > c ? o : c) * 1.002;
        double l = (o < c ? o : c) * 0.998;
        int day = 20000101 + i;      /* not a real calendar, only an id */
        fprintf(f, "%d,%.4f,%.4f,%.4f,%.4f\n", day, o, h, l, c);
        px = c;
    }
    fclose(f);
    return n;
}

#ifdef _WIN32
#include <windows.h>
static double now_sec() {
    static LARGE_INTEGER freq;
    static int init = 0;
    LARGE_INTEGER now;
    if (!init) { QueryPerformanceFrequency(&freq); init = 1; }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
}
#else
#include <time.h>
static double now_sec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
#endif

/* ------------------------------------------------------------------ */
/* Strategies                                                          */
/* ------------------------------------------------------------------ */

/** @brief Buy once and hold: near-zero turnover. */
class Hold : public Strategy {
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

/** @brief Flip every bar: maximum turnover, worst case for the engine. */
class Flip : public Strategy {
public:
    Flip() : n_(0) {}
    void init(const StrategyCfg&) {}
    void warmup_bar(const Bar&) {}
    int on_bar(const Bar&, int position, double, Order* out, int) {
        out[0].size = 1;
        out[0].offset = OFFSET_AUTO;
        out[0].type = TYPE_MARKET;
        out[0].price = 0.0;
        out[0].lever = 1.0;
        out[0].side = (n_++ % 2 == 0) ? SIDE_BUY : SIDE_SELL;
        return 1;
    }
    int n_;
};

/* ------------------------------------------------------------------ */

static void run_case(const Series& s, Strategy* strat, const char* name,
                     int repeats, EngineCfg ecfg, StrategyCfg scfg) {
    BtResult res;
    std::vector<double> eq(s.size() + 1, 0.0);
    std::vector<int>    pos(s.size() + 1, 0);
    int r;
    double t0, t1, best = 1e9;
    Engine eng(strat);

    strat->init(scfg);
    for (r = 0; r < repeats; r++) {
        t0 = now_sec();
        eng.run(s, ecfg, scfg, &res, &eq[0], &pos[0]);
        t1 = now_sec();
        if (t1 - t0 < best) best = t1 - t0;
    }
    printf("%-10s bars=%d  trades=%d  time=%.4fs  %.0f bars/s  %.1f ns/bar\n",
           name, res.bars, res.trades, best,
           (double)res.bars / best, best * 1e9 / (double)res.bars);
    printf("           equity=%.2f  mdd=%.2f%%  sharpe=%.3f\n",
           res.equity_final, res.mdd * 100.0, res.sharpe);
}

int main(int argc, char** argv) {
    int n = (argc > 1) ? atoi(argv[1]) : 250000;
    int repeats = (argc > 2) ? atoi(argv[2]) : 3;
    const char* path = "bench_bars.csv";
    double t0, t1;
    EngineCfg ecfg;
    StrategyCfg scfg;

    if (n > 400000) n = 400000;

    printf("QAL benchmark: %d bars, %d repeats\n", n, repeats);

    t0 = now_sec();
    if (!gen_csv(path, n, 3000.0)) {
        printf("cannot write %s\n", path);
        return 1;
    }
    t1 = now_sec();
    printf("gen      %d bars  %.4fs\n", n, t1 - t0);

    Series series;
    t0 = now_sec();
    if (!series.load(path)) {
        printf("cannot load %s\n", path);
        return 1;
    }
    t1 = now_sec();
    printf("load     bars=%d  %.4fs  %.0f bars/s  (%.1f MB file)\n",
           series.size(), t1 - t0,
           (double)series.size() / (t1 - t0),
           (double)n * 40.0 / 1e6);

    ecfg.cap = 1000000.0;
    ecfg.fee = 0.0001;
    ecfg.slip = 0.00015;
    ecfg.warmup = 0;
    ecfg.reinvest = 0.0;

    scfg.atr_period = 20;
    scfg.multiplier = 2.0;
    scfg.lev = 0.3;
    scfg.ct_val = 10.0;
    scfg.margin_ratio = 0.12;
    scfg.max_sz = 999999.0;
    scfg.lot_sz = 1;
    scfg.stop_loss_atr = 0.0;
    scfg.cooldown_bars = 0;

    {
        Hold hold;
        run_case(series, &hold, "hold", repeats, ecfg, scfg);
    }
    {
        Flip flip;
        run_case(series, &flip, "flip", repeats, ecfg, scfg);
    }

    remove(path);
    return 0;
}
