/**
 * @file  portfolio.h
 * @brief Multi-instrument, daily-rebalanced book driver.
 *
 * `Engine` backtests a single price series; `Portfolio` runs many instruments at
 * once. Both drive the same `Strategy` interface: the strategy returns a target
 * book per bar, and the driver turns that into lots, fills and P&L.
 */
#ifndef QAL_PORTFOLIO_H
#define QAL_PORTFOLIO_H

#include <string>
#include <vector>

#include "data.h"
#include "strategy.h"

/** @brief Result of a portfolio run. */
struct PortfolioResult {
    int    days;            /**< OUT: days processed */
    double equity_final;    /**< OUT: final book equity */
    double mdd;             /**< OUT: max drawdown (negative) */
    double sharpe;          /**< OUT: annualised Sharpe */
    double total_fees;      /**< OUT: accumulated fees */
    int    roundtrips;      /**< OUT: number of fully closed legs */
};

/**
 * @brief Runs a `Strategy` over a universe of instruments.
 */
class Portfolio {
public:
    /**
     * @param[in] market Instrument bars, indexed by universe id.
     * @param[in] specs  Contract specs, indexed by universe id.
     * @param[in] cfg    Fill/fee/slippage/capital settings.
     */
    Portfolio(const std::vector<Series>& market,
              const std::vector<LegSpec>& specs,
              const EngineCfg& cfg);

    ~Portfolio();

    /**
     * @brief Run the strategy over the universe.
     * @param[in]  strat      Strategy queried once per bar.
     * @param[in]  target_vol Desired annualised book volatility (0 = off).
     * @param[out] res        Aggregate result.
     */
    void run(Strategy* strat, double target_vol, PortfolioResult* res);

    /** @brief Human-readable names, for reporting only. */
    void set_names(const std::vector<std::string>& names) { names_ = names; }

    /** @return Daily **returns** of the book (fraction, one per processed day). */
    const std::vector<double>& daily_pnl() const { return daily_pnl_; }

private:
    Portfolio(const Portfolio&);
    Portfolio& operator=(const Portfolio&);

    struct Impl;
    Impl* impl_;                       /**< Opaque state, defined in the .cpp. */
    std::vector<double> daily_pnl_;
    std::vector<std::string> names_;
};

#endif /* QAL_PORTFOLIO_H */
