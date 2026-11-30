/**
 * @file  portfolio.h
 * @brief Multi-instrument, daily-rebalanced book driver.
 *
 * `Engine` backtests a single price series. `Portfolio` runs many instruments
 * at once: the caller supplies, for each day, the target exposure of every
 * instrument, and the portfolio turns that into lots, tracks the positions and
 * reports the combined equity curve.
 *
 * The book composition is entirely the caller's business; this layer only
 * provides the mechanics (sizing, fills, fees, margin headroom, aggregate
 * statistics).
 */
#ifndef QAL_PORTFOLIO_H
#define QAL_PORTFOLIO_H

#include <map>
#include <string>
#include <vector>

#include "data.h"
#include "position.h"

/** @brief Target exposure of one instrument on one day. */
struct LegTarget {
    std::string prod;    /**< IN: instrument key, must match a Series */
    int    dir;          /**< IN: +1 long, -1 short, 0 flat */
    double weight;       /**< IN: share of the book (0 = not held) */
};

/** @brief One day's desired book. */
struct BookTarget {
    int day;                            /**< IN: trading day YYYYMMDD */
    std::vector<LegTarget> legs;        /**< IN: desired exposures */
};

/** @brief Contract specification of one instrument. */
struct LegSpec {
    double ct_val;       /**< IN: contract multiplier */
    double margin_ratio; /**< IN: exchange margin ratio */
    int    lot_sz;       /**< IN: minimum lot step */
    double max_lots;     /**< IN: hard cap per instrument */
};

/**
 * @brief A portfolio strategy: asked once per day for its target book.
 *
 * The market map already contains every bar up to and including @p today, so
 * the strategy simply reads the tail of each Series. A product that did not
 * trade today keeps its last bar, which `Series::has(today)` reports.
 */
class BookStrategy {
public:
    virtual ~BookStrategy() {}
    /**
     * @brief Produce the target book for the current day.
     * @param[in]  today  Current trading day (YYYYMMDD).
     * @param[in]  market Instrument key -> bars up to today.
     * @param[out] out    Target book; `out->day` is filled by the portfolio.
     */
    virtual void on_bar(int today, const std::map<std::string, Series>& market,
                        BookTarget* out) = 0;
};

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
 * @brief Runs a caller-supplied book day by day.
 *
 * Per day the portfolio marks the book to the close, converts each target into
 * lots from the book equity scaled by the leg weight, and trades the delta
 * through the same fill, fee and slippage rules as `Engine`.
 *
 * Volatility targeting is a generic overlay: when enabled, the realised
 * volatility of the book is compared with `target_vol` and the whole book's
 * exposure is scaled by `target_vol / realised_vol` (clamped).
 */
class Portfolio {
public:
    struct Impl;                      /**< Opaque state, defined in the .cpp. */

    /**
     * @param[in] schedules Daily books, ascending by day.
     * @param[in] series    Market data per instrument key.
     * @param[in] specs     Contract specifications per instrument key.
     * @param[in] cfg       Fill/fee/slippage/capital settings.
     */
    Portfolio(const std::vector<BookTarget>& schedules,
              const std::map<std::string, Series>& series,
              const std::map<std::string, LegSpec>& specs,
              const EngineCfg& cfg);

    ~Portfolio();

    /**
     * @brief Run precomputed books.
     * @param[in]  target_vol Desired annualised book volatility (0 = off).
     * @param[out] res        Aggregate result.
     */
    void run(double target_vol, PortfolioResult* res);

    /**
     * @brief Run a strategy that produces the book day by day.
     * @param[in]  strat      Called once per day with a MarketView.
     * @param[in]  target_vol Desired annualised book volatility (0 = off).
     * @param[out] res        Aggregate result.
     */
    void run(BookStrategy* strat, double target_vol, PortfolioResult* res);

    /** @return Daily PnL of the book (one value per processed day). */
    const std::vector<double>& daily_pnl() const { return daily_pnl_; }

private:
    Portfolio(const Portfolio&);
    Portfolio& operator=(const Portfolio&);

    Impl* impl_;                       /**< Pimpl: keeps state details out of the header. */
    std::vector<double> daily_pnl_;
};

#endif /* QAL_PORTFOLIO_H */
