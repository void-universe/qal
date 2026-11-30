/**
 * @file  ta_supertrend.cpp
 * @brief SuperTrend implementation (Pine v4 study ported to C++98).
 */
#include "../include/qal/ta.h"

#include <math.h>
#include <limits>

namespace {
const double kSNaN = std::numeric_limits<double>::quiet_NaN();
}

void TA::supertrend(const Series& s, int period, double multiplier,
                    std::vector<double>& trend,
                    std::vector<double>& line,
                    bool atr_sma) {
    const int n = s.size();
    std::vector<double> tr, a;
    int i, start;

    trend.assign(n, kSNaN);
    line.assign(n, kSNaN);
    if (period < 1 || n < period + 1) return;

    true_range(s, tr);

    if (atr_sma) {
        /* Pine: atr2 = sma(tr, Periods) */
        double sum = 0.0;
        a.assign(n, kSNaN);
        for (i = 0; i < period; i++) sum += tr[i];
        a[period - 1] = sum / (double)period;
        for (i = period; i < n; i++) {
            sum += tr[i] - tr[i - period];
            a[i] = sum / (double)period;
        }
    } else {
        /* Pine: atr(Periods) == rma(tr, Periods) == Wilder smoothing */
        atr(s, period, a);
    }

    start = period - 1;                       /* first bar with a full ATR */
    {
        const double src = (s[start].high + s[start].low) / 2.0;
        const double up = src - multiplier * a[start];
        const double dn = src + multiplier * a[start];
        trend[start] = 1.0;                   /* Pine initialises trend = 1 */
        line[start] = up;
        /* Remember the initial bands for the next iteration via the loop below. */
        double prev_up = up;
        double prev_dn = dn;
        double prev_trend = 1.0;

        for (i = start + 1; i < n; i++) {
            const double src_i = (s[i].high + s[i].low) / 2.0;
            const double raw_up = src_i - multiplier * a[i];
            const double raw_dn = src_i + multiplier * a[i];
            double up_i, dn_i, tr_i;
            const double prev_close = s[i - 1].close;

            /* up := close[1] > up1 ? max(up, up1) : up */
            up_i = (prev_close > prev_up)
                       ? ((raw_up > prev_up) ? raw_up : prev_up)
                       : raw_up;
            /* dn := close[1] < dn1 ? min(dn, dn1) : dn */
            dn_i = (prev_close < prev_dn)
                       ? ((raw_dn < prev_dn) ? raw_dn : prev_dn)
                       : raw_dn;

            /* trend := trend == -1 and close > dn1 ? 1
                      : trend == 1 and close < up1 ? -1 : trend */
            tr_i = prev_trend;
            if (prev_trend == -1.0 && s[i].close > prev_dn) tr_i = 1.0;
            else if (prev_trend == 1.0 && s[i].close < prev_up) tr_i = -1.0;

            trend[i] = tr_i;
            line[i] = (tr_i == 1.0) ? up_i : dn_i;

            prev_up = up_i;
            prev_dn = dn_i;
            prev_trend = tr_i;
        }
    }
}
