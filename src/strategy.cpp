/**
 * @file  strategy.cpp
 * @brief Shared Strategy implementation.
 */
#include "../include/qal/strategy.h"

#include <math.h>

/**
 * @brief Compute the number of lots (FUTURES convention).
 * @param[in] eq           Account equity.
 * @param[in] lev          Capital utilization.
 * @param[in] price        Entry price.
 * @param[in] ct_val       Contract multiplier.
 * @param[in] margin_ratio Exchange margin ratio.
 * @param[in] max_sz       Upper bound on lots.
 * @param[in] lot_sz       Minimum lot step.
 * @return Number of lots, rounded to @p lot_sz and capped at @p max_sz.
 */
int Strategy::position_size(double eq, double lev, double price, double ct_val,
                            double margin_ratio, double max_sz, int lot_sz) const {
    double leverage, raw, sz;
    if (price <= 0.0 || ct_val <= 0.0 || lot_sz <= 0 || margin_ratio <= 0.0) return 0;

    leverage = lev / margin_ratio;                 /* capital utilization -> notional leverage */
    raw = eq * leverage / (price * ct_val);        /* notional budget / notional per lot  */
    sz = floor(raw / (double)lot_sz + 0.5) * (double)lot_sz;

    if (sz < 0.0) sz = 0.0;
    if (sz > max_sz) sz = max_sz;
    return (int)sz;
}
