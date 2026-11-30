/**
 * @file  metrics.h
 * @brief Performance metrics computed from an equity curve.
 */
#ifndef QAL_METRICS_H
#define QAL_METRICS_H

/**
 * @brief Maximum drawdown.
 * @param[in] eq Equity curve.
 * @param[in] n  Number of points (>= 1).
 * @return Max drawdown as a negative fraction (-0.165 = -16.5%).
 */
double calc_mdd(const double* eq, int n);

/**
 * @brief Annualised Sharpe ratio.
 * @param[in] eq Equity curve.
 * @param[in] n  Number of points (>= 2).
 * @return Mean/std of daily returns times sqrt(252); 0 when sample is too short.
 */
double calc_sharpe(const double* eq, int n);

#endif /* QAL_METRICS_H */
