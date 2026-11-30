/**
 * @file  ta.cpp
 * @brief Technical indicators implementation (C++98, no dependencies).
 */
#include "../include/qal/ta.h"

#include <math.h>
#include <limits>

namespace {
const double kNaN = std::numeric_limits<double>::quiet_NaN();
}

void TA::sma(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i;
    double sum = 0.0;
    out.assign(n, kNaN);
    if (period < 1) return;
    for (i = 0; i < n; i++) {
        sum += s[i].close;
        if (i >= period) sum -= s[i - period].close;
        if (i >= period - 1) out[i] = sum / (double)period;
    }
}

void TA::ema(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i;
    double seed = 0.0;
    double alpha;
    out.assign(n, kNaN);
    if (period < 1 || n < period) return;
    for (i = 0; i < period; i++) seed += s[i].close;
    seed /= (double)period;
    out[period - 1] = seed;
    alpha = 2.0 / (double)(period + 1);
    for (i = period; i < n; i++) {
        out[i] = out[i - 1] + alpha * (s[i].close - out[i - 1]);
    }
}

void TA::true_range(const Series& s, std::vector<double>& out) {
    const int n = s.size();
    int i;
    out.assign(n, kNaN);
    if (n < 1) return;
    out[0] = s[0].high - s[0].low;
    for (i = 1; i < n; i++) {
        double hl = s[i].high - s[i].low;
        double hc = fabs(s[i].high - s[i - 1].close);
        double lc = fabs(s[i].low - s[i - 1].close);
        double tr = hl;
        if (hc > tr) tr = hc;
        if (lc > tr) tr = lc;
        out[i] = tr;
    }
}

void TA::atr(const Series& s, int period, std::vector<double>& out) {
    std::vector<double> tr;
    const int n = s.size();
    int i;
    double sum = 0.0;
    true_range(s, tr);
    out.assign(n, kNaN);
    if (period < 1 || n < period) return;
    for (i = 0; i < period; i++) sum += tr[i];
    out[period - 1] = sum / (double)period;
    for (i = period; i < n; i++) {
        /* Wilder: atr = (atr*(p-1) + tr) / p */
        out[i] = (out[i - 1] * (double)(period - 1) + tr[i]) / (double)period;
    }
}

void TA::rsi(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i;
    double gain = 0.0, loss = 0.0;
    out.assign(n, kNaN);
    if (period < 1 || n < period + 1) return;

    for (i = 1; i <= period; i++) {
        double d = s[i].close - s[i - 1].close;
        if (d > 0.0) gain += d;
        else loss -= d;
    }
    gain /= (double)period;
    loss /= (double)period;
    out[period] = (loss == 0.0) ? 100.0 : (100.0 - 100.0 / (1.0 + gain / loss));

    for (i = period + 1; i < n; i++) {
        double d = s[i].close - s[i - 1].close;
        double g = (d > 0.0) ? d : 0.0;
        double l = (d < 0.0) ? -d : 0.0;
        gain = (gain * (double)(period - 1) + g) / (double)period;
        loss = (loss * (double)(period - 1) + l) / (double)period;
        out[i] = (loss == 0.0) ? 100.0 : (100.0 - 100.0 / (1.0 + gain / loss));
    }
}

void TA::highest(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i, j;
    out.assign(n, kNaN);
    if (period < 1) return;
    for (i = period - 1; i < n; i++) {
        double hi = s[i - period + 1].high;
        for (j = i - period + 2; j <= i; j++) {
            if (s[j].high > hi) hi = s[j].high;
        }
        out[i] = hi;
    }
}

void TA::lowest(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i, j;
    out.assign(n, kNaN);
    if (period < 1) return;
    for (i = period - 1; i < n; i++) {
        double lo = s[i - period + 1].low;
        for (j = i - period + 2; j <= i; j++) {
            if (s[j].low < lo) lo = s[j].low;
        }
        out[i] = lo;
    }
}

void TA::stdev(const Series& s, int period, std::vector<double>& out) {
    const int n = s.size();
    int i, j;
    out.assign(n, kNaN);
    if (period < 1) return;
    for (i = period - 1; i < n; i++) {
        double mean = 0.0, var = 0.0;
        for (j = i - period + 1; j <= i; j++) mean += s[j].close;
        mean /= (double)period;
        for (j = i - period + 1; j <= i; j++) {
            double d = s[j].close - mean;
            var += d * d;
        }
        out[i] = sqrt(var / (double)period);
    }
}

void TA::macd(const Series& s, int fast, int slow, int signal,
              std::vector<double>& macd,
              std::vector<double>& signal_,
              std::vector<double>& hist) {
    std::vector<double> fast_ema, slow_ema;
    std::vector<double> diff;
    std::vector<double> src;
    const int n = s.size();
    int i;

    ema(s, fast, fast_ema);
    ema(s, slow, slow_ema);
    macd.assign(n, kNaN);
    signal_.assign(n, kNaN);
    hist.assign(n, kNaN);

    for (i = 0; i < n; i++) {
        if (!(fast_ema[i] != fast_ema[i]) && !(slow_ema[i] != slow_ema[i])) {
            macd[i] = fast_ema[i] - slow_ema[i];
        }
    }

    /* EMA of the MACD line, computed on the non-NaN tail. */
    diff.assign(n, kNaN);
    for (i = 0; i < n; i++) diff[i] = macd[i];

    {
        int start = slow - 1;
        if (start < 0) start = 0;
        if (start + signal > n) return;
        double seed = 0.0;
        for (i = start; i < start + signal; i++) seed += diff[i];
        seed /= (double)signal;
        signal_[start + signal - 1] = seed;
        double alpha = 2.0 / (double)(signal + 1);
        for (i = start + signal; i < n; i++) {
            signal_[i] = signal_[i - 1] + alpha * (diff[i] - signal_[i - 1]);
        }
        for (i = 0; i < n; i++) {
            if (!(macd[i] != macd[i]) && !(signal_[i] != signal_[i]))
                hist[i] = macd[i] - signal_[i];
        }
    }
}
