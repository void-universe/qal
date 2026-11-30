# QAL technical indicators

`TA` computes indicators on a whole `Series` and returns one value per bar,
with `NaN` during the warm-up window so callers can simply skip it.

```cpp
#include "qal/ta.h"

Series series;
series.load("bars.csv");

std::vector<double> fast, slow;
TA::sma(series, 20, fast);      // NaN, NaN, ..., value, value
TA::sma(series, 60, slow);

for (int i = 0; i < series.size(); ++i) {
    if (fast[i] != fast[i] || slow[i] != slow[i]) continue;   // NaN check
    // use fast[i] / slow[i]
}
```

## Indicators

| Indicator | Signature | Notes |
| --------- | --------- | ----- |
| Simple MA | `TA::sma(series, period, out)` | O(n) running sum |
| Exponential MA | `TA::ema(series, period, out)` | seeded with the first SMA |
| True range | `TA::true_range(series, out)` | `max(h-l, |h-pc|, |l-pc|)` |
| Average true range | `TA::atr(series, period, out)` | Wilder smoothing |
| RSI | `TA::rsi(series, period, out)` | Wilder smoothing, 0..100 |
| Rolling highest high | `TA::highest(series, period, out)` | O(n*period) |
| Rolling lowest low | `TA::lowest(series, period, out)` | O(n*period) |
| Rolling std dev | `TA::stdev(series, period, out)` | population sigma |
| MACD | `TA::macd(series, fast, slow, signal, macd, sig, hist)` | EMA(12) - EMA(26) |

## Conventions

- Every function writes `series.size()` values, so `out[i]` always belongs to
  `series[i]`. No shifting, no trimming.
- Warm-up values are `NaN`; `NaN != NaN` is the cheapest portable test in C++98.
- The functions are static and pure: they only read the series and write `out`.
- `TA::highest` / `TA::lowest` are plain O(n·period) scans (simple and exact);
  swap in a deque if a period above a few hundred becomes common.

## Building a series in memory

```cpp
std::vector<Bar> bars = ...;   // one Bar per day
Series s;
s.assign(bars);
```

This is how the tests build their hand-checkable fixtures.
