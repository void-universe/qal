/**
 * @file  sample_common.h
 * @brief Shared boilerplate for the sample strategies.
 *
 * Every sample has the same shape:
 *   load a CSV -> build the configs -> run the engine -> print the metrics.
 */
#ifndef QAL_SAMPLE_COMMON_H
#define QAL_SAMPLE_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "../include/qal/qal.h"

/** @brief Default strategy config (10% margin, 1x capital utilization). */
inline StrategyCfg sample_strategy_cfg() {
    StrategyCfg c;
    c.atr_period = 20;
    c.multiplier = 2.0;
    c.lev = 0.3;
    c.ct_val = 10.0;
    c.margin_ratio = 0.12;
    c.max_sz = 999999.0;
    c.lot_sz = 1;
    c.stop_loss_atr = 0.0;
    c.cooldown_bars = 0;
    return c;
}

/** @brief Default engine config. */
inline EngineCfg sample_engine_cfg() {
    EngineCfg e;
    e.cap = 1000000.0;
    e.fee = 0.0001;
    e.slip = 0.00015;
    e.warmup = 0;
    e.reinvest = 0.0;
    return e;
}

/**
 * @brief Load the CSV named on the command line, run @p strat and print metrics.
 * @param[in] strat Strategy instance.
 * @param[in] argc  argc from main.
 * @param[in] argv  argv from main; argv[1] is the CSV path.
 * @return 0 on success, 2 on usage error.
 */
inline int run_sample(Strategy* strat, int argc, char** argv) {
    if (argc < 2) {
        printf("usage: %s bars.csv\n", argv[0]);
        return 2;
    }

    Series series;
    if (!series.load(argv[1])) {
        printf("cannot read %s\n", argv[1]);
        return 2;
    }

    StrategyCfg scfg = sample_strategy_cfg();
    EngineCfg ecfg = sample_engine_cfg();

    const int n = series.size();
    std::vector<double> eq(n + 1, 0.0);
    std::vector<int> pos(n + 1, 0);

    strat->init(scfg);
    Engine engine(strat);
    BtResult res;
    engine.run(series, ecfg, scfg, &res, &eq[0], &pos[0]);

    printf("%s  bars=%d  trades=%d  final_equity=%.2f  cagr=%.2f%%  mdd=%.2f%%  sharpe=%.2f\n",
           argv[0], res.bars, res.trades, res.equity_final,
           res.cagr * 100.0, res.mdd * 100.0, res.sharpe);
    return 0;
}

#endif /* QAL_SAMPLE_COMMON_H */
