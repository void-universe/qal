/**
 * @file  engine.h
 * @brief Backtest engine (mirrors BacktestEngine in core/engine.py).
 *
 * Per-bar sequence, identical to the Python engine:
 *   1. Fill the market orders queued on the previous bar at today's open.
 *   2. Check margin liquidation (long: low <= avg_ep*(1-margin+MMR)).
 *   3. Update indicators via Strategy::warmup_bar().
 *   4. Ask Strategy::on_bar() for new orders and queue them for the next bar.
 *   5. Record end-of-bar equity and position.
 */
#ifndef QAL_ENGINE_H
#define QAL_ENGINE_H

#include <vector>

#include "types.h"
#include "strategy.h"
#include "position.h"
#include "data.h"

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
 * @brief Runs a strategy over a bar series.
 *
 * The engine does not own the strategy; the caller must keep it alive.
 */
class Engine {
public:
    /**
     * @param[in] s Strategy instance (borrowed, not owned).
     */
    explicit Engine(Strategy* s);

    /** @brief Release the trade log. */
    ~Engine();

    /**
     * @brief Run the backtest.
     *
     * @param[in]  series   Bar series, at least 2 bars.
     * @param[in]  ecfg     Engine parameters.
     * @param[in]  scfg     Strategy parameters.
     * @param[out] res      Aggregate result.
     * @param[out] eq_curve Buffer of size >= series.size(), daily equity.
     * @param[out] pos_log  Buffer of size >= series.size(), daily position.
     */
    void run(const Series& series, const EngineCfg& ecfg, const StrategyCfg& scfg,
             BtResult* res, double* eq_curve, int* pos_log);

    /** @return Pointer to the first trade record (nullptr when none). */
    const TradeRec* trades() const { return trades_.empty() ? 0 : &trades_[0]; }

    /** @return Number of fills. */
    int trade_count() const { return (int)trades_.size(); }

private:
    Strategy* strategy_;              /**< Borrowed, not owned. */
    std::vector<TradeRec> trades_;    /**< Owned trade log. */

    /** @brief Copying disabled: trades_ would be double-freed. */
    Engine(const Engine&);
    Engine& operator=(const Engine&);

    /**
     * @brief Append one fill to the trade log.
     * @param[in] day   Trading day.
     * @param[in] idx   Bar index.
     * @param[in] side  +1 buy, -1 sell.
     * @param[in] size  Lots.
     * @param[in] px    Fill price.
     * @param[in] pnl   Realised P&L.
     */
    void add_trade(int day, int idx, int side, int size, double px, double pnl);
};

#endif /* QAL_ENGINE_H */
