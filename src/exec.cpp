/**
 * @file  exec.cpp
 * @brief Fill-price convention implementation.
 */
#include "../include/qal/exec.h"

/**
 * @brief One-way slippage rate.
 * @param[in] pid   Product code (reserved).
 * @param[in] price Reference price (reserved).
 * @return Slippage as a fraction.
 */
double slip_for(const char* pid, double price) {
    (void)pid;
    (void)price;
    return 0.00015;   /* matches core.exec.SLIP_BUY with SLIP_MODE = 'bp' */
}

/**
 * @brief Fill price of a market order.
 * @param[in] side      +1 buy, -1 sell.
 * @param[in] next_open Open price of the next bar.
 * @param[in] slip      One-way slippage rate.
 * @return Slipped fill price.
 */
double next_open_fill_px(int side, double next_open, double slip) {
    return (side > 0) ? next_open * (1.0 + slip) : next_open * (1.0 - slip);
}
