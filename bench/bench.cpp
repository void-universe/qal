/**
 * @file  bench.cpp
 * @brief Throughput benchmark for the QAL engine.
 *
 * Generates a synthetic bar series, then measures:
 *   1. CSV loading (Series::load)
 *   2. Engine throughput with a "hold" strategy     (minimum turnover)
 *   3. Engine throughput with a "flip" strategy     (maximum turnover, worst case)
 *   4. Engine throughput with a 120-bar MA strategy (typical trend strategy)
 *   5. Phase split: strategy cost vs engine overhead
 *
 * Usage: qal_bench [bars] [repeats] [--profile]
 *        defaults: 250000 bars, 3 repeats
 */
#include "../include/qal/qal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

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
/* Synthetic data                                                      */
/* ------------------------------------------------------------------ */

static double next_price(double px, unsigned* seed) {
    *seed = (*seed) * 1103515245u + 12345u;
    double u = ((*seed >> 16) & 0x7fff) / 32767.0;
    double step = (u - 0.5) * 0.01;
    return px * (1.0 + step);
}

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
        int day = 20000101 + i;
        fprintf(f, "%d,%.4f,%.4f,%.4f,%.4f\n", day, o, h, l, c);
        px = c;
    }
    fclose(f);
    return n;
}

/* ------------------------------------------------------------------ */
/* Strategies                                                          */
/* ------------------------------------------------------------------ */

/** @brief Does nothing: measures the bare engine loop cost. */
class Null : public Strategy {
public:
    void on_bar(Timestamp, const std::vector<Series>&, BookTarget* out) {
        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;
        out->legs.push_back(leg);
    }
};

/** @brief Buy once and hold: near-zero turnover. */
class Hold : public Strategy {
public:
    void on_bar(Timestamp, const std::vector<Series>&, BookTarget* out) {
        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 1;
        leg.weight = 1.0;
        out->legs.push_back(leg);
    }
};

/** @brief Flip every bar: maximum turnover, worst case for the engine. */
class Flip : public Strategy {
public:
    Flip() : n_(0) {}
    void on_bar(Timestamp, const std::vector<Series>&, BookTarget* out) {
        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = (n_++ % 2 == 0) ? 1 : -1;
        leg.weight = 1.0;
        out->legs.push_back(leg);
    }
    int n_;
};

/** @brief 120-bar moving-average crossover (running sum, O(1) per bar). */
class MA120 : public Strategy {
public:
    MA120() : sum_(0.0), n_(0), head_(0), seen_(0) {}

    void on_bar(Timestamp, const std::vector<Series>& market, BookTarget* out) {
        const Series& s = market[0];
        while (seen_ < s.size()) {
            const double c = s[seen_].close;
            if (n_ < 120) {
                buf_[n_++] = c;
                sum_ += c;
            } else {
                sum_ -= buf_[head_];
                buf_[head_] = c;
                sum_ += c;
                head_ = (head_ + 1) % 120;
            }
            seen_++;
        }
        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;
        if (n_ >= 120) {
            const double ma = sum_ / 120.0;
            const double close = s[s.size() - 1].close;
            leg.dir = (close > ma) ? 1 : -1;
            leg.weight = 1.0;
        }
        out->legs.push_back(leg);
    }

private:
    double buf_[120];
    double sum_;
    int n_;
    int head_;
    int seen_;
};

/* ------------------------------------------------------------------ */

static void run_case(const Series& s, Strategy* strat, const char* name,
                     int repeats, const EngineCfg& ecfg, const StrategyCfg& scfg) {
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
    printf("%-10s bars=%d  trades=%d  time=%.4fs  %.0f bars/s  %.2f ns/bar\n",
           name, res.bars, res.trades, best,
           (double)res.bars / best, best * 1e9 / (double)res.bars);
    printf("           equity=%.2f  mdd=%.2f%%  sharpe=%.3f\n",
           res.equity_final, res.mdd * 100.0, res.sharpe);
}

/** @brief Cost of the strategy callbacks alone (no engine bookkeeping). */
static double strategy_only_cost(const Series& s, Strategy* strat,
                                 const StrategyCfg& scfg, int repeats) {
    int r, i;
    double best = 1e9;
    std::vector<Series> market(1);
    Series acc;
    for (r = 0; r < repeats; r++) {
        double t0, t1;
        strat->init(scfg);
        acc.clear();
        t0 = now_sec();
        for (i = 0; i < s.size(); i++) {
            acc.push_back(s[i]);
            market[0] = acc;
            BookTarget book;
            strat->on_bar(s[i].ts, market, &book);
        }
        t1 = now_sec();
        if (t1 - t0 < best) best = t1 - t0;
    }
    return best;
}

int main(int argc, char** argv) {
    int n = 250000;
    int repeats = 3;
    int profile = 0;
    const char* path = "bench_bars.csv";
    double t0, t1;
    EngineCfg ecfg;
    StrategyCfg scfg;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--profile") == 0) profile = 1;
        else if (atoi(argv[i]) > 0) {
            if (n == 250000 && argv[i][0] >= '1' && argv[i][0] <= '9' && strlen(argv[i]) > 3) n = atoi(argv[i]);
            else repeats = atoi(argv[i]);
        }
    }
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
           series.size(), t1 - t0, (double)series.size() / (t1 - t0),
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
        Null nul;
        run_case(series, &nul, "null", repeats, ecfg, scfg);
    }
    {
        Hold hold;
        run_case(series, &hold, "hold", repeats, ecfg, scfg);
    }
    {
        Flip flip;
        run_case(series, &flip, "flip", repeats, ecfg, scfg);
    }
    {
        /* Low leverage so the random walk does not ruin the account early,
           which keeps all 250k bars in the measurement. */
        StrategyCfg cfg_ma = scfg;
        cfg_ma.lev = 0.02;
        MA120 ma;
        run_case(series, &ma, "ma120", repeats, ecfg, cfg_ma);
    }

    if (profile) {
        StrategyCfg cfg_ma = scfg;
        cfg_ma.lev = 0.02;
        MA120 ma;
        double strat_cost = strategy_only_cost(series, &ma, cfg_ma, repeats);
        printf("\nphase split (ma120, %d bars):\n", series.size());
        printf("  strategy callbacks only : %.4fs  %.2f ns/bar\n",
               strat_cost, strat_cost * 1e9 / (double)series.size());
    }

    remove(path);
    return 0;
}
