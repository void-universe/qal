/**
 * @file  exec.h
 * @brief Fill-price convention (mirrors core/exec.py).
 *
 * Backtest convention: the signal is generated on the close of bar t and the
 * fill happens at the OPEN of bar t+1, adjusted by slippage.
 */
#ifndef QAL_EXEC_H
#define QAL_EXEC_H

/**
 * @brief One-way slippage rate.
 * @param[in] pid   Product code (reserved).
 * @param[in] price Reference price (reserved, used for tick-based slippage).
 * @return Slippage as a fraction (currently 0.00015 = 1.5 bp).
 */
double slip_for(const char* pid, double price);

/**
 * @brief Fill price of a market order.
 * @param[in] side      +1 buy, -1 sell.
 * @param[in] next_open Open price of the next bar.
 * @param[in] slip      One-way slippage rate.
 * @return next_open * (1 + slip) when buying, next_open * (1 - slip) when selling.
 */
double next_open_fill_px(int side, double next_open, double slip);

#endif /* QAL_EXEC_H */
