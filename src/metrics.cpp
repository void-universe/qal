/**
 * @file  metrics.cpp
 * @brief Performance metrics implementation.
 */
#include "../include/qal/metrics.h"

#include <math.h>

/**
 * @brief Maximum drawdown of an equity curve.
 * @param[in] eq Equity curve.
 * @param[in] n  Number of points.
 * @return Max drawdown as a negative fraction.
 */
double calc_mdd(const double* eq, int n) {
    double peak, worst;
    int i;
    if (n <= 0) return 0.0;
    peak = eq[0];
    worst = 0.0;
    for (i = 1; i < n; i++) {
        if (eq[i] > peak) peak = eq[i];
        if (peak > 0.0) {
            double dd = eq[i] / peak - 1.0;
            if (dd < worst) worst = dd;
        }
    }
    return worst;
}

/**
 * @brief Annualised Sharpe ratio of an equity curve.
 * @param[in] eq Equity curve.
 * @param[in] n  Number of points.
 * @return Sharpe ratio, 0 when the sample is too short.
 */
double calc_sharpe(const double* eq, int n) {
    double sum = 0.0, mean, var = 0.0, sd, scale;
    int i, m = 0;
    for (i = 1; i < n; i++) {
        if (eq[i - 1] <= 0.0) break;     /* stop at ruin, avoid division by zero */
        sum += eq[i] / eq[i - 1] - 1.0;
        m++;
    }
    if (m < 2) return 0.0;
    mean = sum / m;

    /* Two-pass variance: the one-pass sumsq/m - mean^2 form cancels to a
     * spurious positive value for (nearly) constant returns under -O3, which
     * then divides by ~0 and reports a huge Sharpe. */
    for (i = 1; i <= m; i++) {
        const double r = eq[i] / eq[i - 1] - 1.0 - mean;
        var += r * r;
    }
    var /= (double)m;
    if (!(var > 0.0)) return 0.0;
    sd = sqrt(var);
    scale = 1.0 + (mean < 0.0 ? -mean : mean);
    if (!(sd > 1e-12 * scale)) return 0.0;   /* numerically flat series */
    return mean / sd * sqrt(252.0);
}
