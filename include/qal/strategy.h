/**
 * @file  strategy.h
 * @brief Strategy base class (mirrors strategy/base.py in the Python stack).
 *
 * The engine calls a strategy once per bar:
 *   1. Strategy::warmup_bar() updates indicators (no orders).
 *   2. Strategy::on_bar() returns orders; the engine fills them at the next open.
 */
#ifndef QAL_STRATEGY_H
#define QAL_STRATEGY_H

#include "types.h"

/**
 * @brief Abstract strategy interface.
 */
class Strategy {
public:
    virtual ~Strategy() {}

    /**
     * @brief Initialise the strategy with its configuration.
     * @param[in] cfg Strategy parameters.
     */
    virtual void init(const StrategyCfg& cfg) = 0;

    /**
     * @brief Feed one bar into the indicator state.
     *
     * Called for every bar, including warm-up bars.
     *
     * @param[in] bar Bar to fold into the indicators.
     */
    virtual void warmup_bar(const Bar& bar) = 0;

    /**
     * @brief Produce orders for the current bar.
     *
     * The engine fills returned market orders at the next bar's open.
     *
     * @param[in]  bar        Current bar.
     * @param[in]  position   Current net position (positive = long, 0 = flat).
     * @param[in]  equity     Equity used for sizing (cap + pnl * reinvest).
     * @param[out] out        Buffer receiving the orders.
     * @param[in]  max_orders Capacity of @p out.
     * @return Number of orders written to @p out (0 = no action).
     */
    virtual int on_bar(const Bar& bar, int position, double equity,
                       Order* out, int max_orders) = 0;

    /**
     * @brief Compute the number of lots (mirrors qal.signal.compute_position_size).
     *
     * Formula (FUTURES): leverage = lev / margin_ratio;
     * raw = equity * leverage / (price * ct_val);
     * size = round(raw / lot_sz) * lot_sz.
     *
     * @param[in] eq           Account equity.
     * @param[in] lev          Capital utilization.
     * @param[in] price        Entry price.
     * @param[in] ct_val       Contract multiplier.
     * @param[in] margin_ratio Exchange margin ratio.
     * @param[in] max_sz       Upper bound on lots.
     * @param[in] lot_sz       Minimum lot step.
     * @return Number of lots, capped at @p max_sz.
     */
    int position_size(double eq, double lev, double price, double ct_val,
                      double margin_ratio, double max_sz, int lot_sz) const;
};

#endif /* QAL_STRATEGY_H */
