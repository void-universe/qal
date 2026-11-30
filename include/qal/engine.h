/**
 * @file  engine.h
 * @brief Single-instrument backtest driver.
 *
 * `Engine` is the one-instrument case of the same `Strategy` interface that
 * `Portfolio` drives for a whole universe. The strategy returns a target book
 * each bar; the engine sizes the position from the target weight and fills the
 * change at the **next bar's open ± slippage**, exactly like the Python engine.
 */
#ifndef QAL_ENGINE_H
#define QAL_ENGINE_H

#include <vector>

#include "data.h"
#include "strategy.h"
#include "position.h"

/** @brief One executed fill. */
struct TradeRec {
    int    day;      /**< OUT: trading day YYYYMMDD */
    int    idx;      /**< OUT: index into the bar series */
    int    side;     /**< OUT: +1 buy, -1 sell */
    int    size;     /**< OUT: lots */
    double price;    /**< OUT: fill price, slippage included */
    double pnl;      /**< OUT: realised P&L of this fill, fees included */
};

/** @brief Aggregate backtest result. */
struct BtResult {
    int    bars;          /**< OUT: number of bars processed */
    int    trades;        /**< OUT: number of fills */
    int    roundtrips;    /**< OUT: number of closes */
    double equity_final;  /**< OUT: final equity */
    double cagr;          /**< OUT: annualised return */
    double mdd;           /**< OUT: max drawdown (negative) */
    double sharpe;        /**< OUT: annualised Sharpe */
    double total_fee;     /**< OUT: accumulated fees */
    double win_rate;      /**< OUT: not computed yet, always 0 */
    int    final_pos;     /**< OUT: position before the final liquidation */
};

/**
 * @brief Runs a `Strategy` over a single instrument.
 */
class Engine {
public:
    /** @param[in] s Strategy (borrowed, not owned). */
    explicit Engine(Strategy* s);

    ~Engine();

    /**
     * @brief Run the backtest.
     * @param[in]  series   Bars, at least 2.
     * @param[in]  ecfg     Engine parameters.
     * @param[in]  scfg     Strategy parameters (sizing leverage/margin).
     * @param[out] res      Aggregate result.
     * @param[out] eq_curve Daily equity, buffer size >= series.size().
     * @param[out] pos_log  Daily position, buffer size >= series.size().
     */
    void run(const Series& series, const EngineCfg& ecfg, const StrategyCfg& scfg,
             BtResult* res, double* eq_curve, int* pos_log);

    /** @return Pointer to the first trade record (nullptr when none). */
    const TradeRec* trades() const { return trades_.empty() ? 0 : &trades_[0]; }

    /** @return Number of fills. */
    int trade_count() const { return (int)trades_.size(); }

private:
    Strategy* strategy_;
    std::vector<TradeRec> trades_;

    Engine(const Engine&);
    Engine& operator=(const Engine&);

    void add_trade(int day, int idx, int side, int size, double px, double pnl);
};

#endif /* QAL_ENGINE_H */
