# QAL technical indicators

QAL offers two ways to compute indicators:

| API | Header | Use it for |
| --- | ------ | ---------- |
| **Streaming** (`TA_SMA`, `TA_EMA`, `TA_ATR`, `TA_RSI`, `TA_Highest`, `TA_Lowest`, `TA_SuperTrend`) | `qal/ta_stream.h` | strategies — state advances bar by bar, exactly like a live feed |
| **Batch** (`TA::sma`, `TA::ema`, ...) | `qal/ta.h` | offline research on a fixed series |

**Strategies should use the streaming classes.** Feed each new bar in the
single `on_bar(now, market, out)` hook (a `seen_` cursor over the `market`
series) and read the value in the same call — the indicator state then contains
nothing beyond the current bar:

```cpp
class MyStrategy : public Strategy {
public:
    MyStrategy() : seen_(0), fast_(20), slow_(60) {}

    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        (void)now;
        const Series& s = market[0];          // single instrument
        while (seen_ < s.size()) {            // feed only the new bars
            fast_.update(s[seen_].close);
            slow_.update(s[seen_].close);
            ++seen_;
        }
        if (!fast_.ready()) return;           // still warming up
        const double f = fast_.value();       // value as of THIS bar
        const double sl = slow_.value();
        LegTarget leg;
        leg.id = 0;
        leg.dir = (f > sl) ? +1 : -1;         // target book, not orders
        leg.weight = 1.0;
        out->legs.assign(1, leg);
    }

private:
    int seen_;
    TA_SMA fast_, slow_;
};
```

Every streaming class exposes:

- `update(x)` / `update(bar)` — feed one sample,
- `ready()` — enough history yet?
- `value()` / `trend()` / `line()` — the current value, `NaN` while warming up,
- `reset(period)` — re-arm for a new run.

Cost is O(1) per bar for SMA/EMA/ATR/RSI/SuperTrend and O(period) for the
channel scans.

> **Why not precompute?** A precomputed array is correct only if every value is
> causal, and that is easy to break by accident (a centered average, a
> `shift(-1)`, a normalisation over the whole sample). Building the indicator
> from the bars seen so far makes the causality structural instead of a promise.
> The batch functions remain useful for research, and the test suite checks that
> both paths agree bar by bar (`test_stream_matches_batch`).

## Batch API (research)

`TA::…` computes over a whole `Series` and returns one value per bar, with
`NaN` during the warm-up window so callers can simply skip it:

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
| SuperTrend | `TA::supertrend(series, period, multiplier, trend, line[, atr_sma])` | +1/-1 per bar, NaN while warming up |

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

## SuperTrend

`TA::supertrend` is a port of the well-known Pine v4 study (`study("Supertrend")`),
minus the plotting and `alertcondition` parts:

```
src   = (high + low) / 2
atr   = rma(true_range, period)       // Pine atr(); pass atr_sma=true for sma(tr)
up    = src - multiplier * atr        // ratchets up only
dn    = src + multiplier * atr        // ratchets down only
trend = +1 if it was -1 and close > previous dn
        -1 if it was +1 and close < previous up
        unchanged otherwise
```

```cpp
std::vector<double> trend, line;
TA::supertrend(series, 10, 3.0, trend, line);   // original study defaults

for (int i = 1; i < series.size(); ++i) {
    if (trend[i] != trend[i] || trend[i - 1] != trend[i - 1]) continue;  // NaN
    if (trend[i] != trend[i - 1]) { /* direction flip: buy or sell */ }
}
```

- `trend[i]` is `+1` (up) or `-1` (down); `line[i]` is the band currently being
  trailed (the up band while the trend is +1, the down band otherwise).
- A direction change is simply `trend[i] != trend[i - 1]`.
- `atr_sma = true` reproduces the study's `changeATR = false` branch
  (`atr2 = sma(tr, Periods)`).
- The indicator is causal: `line[i]` and `trend[i]` only use bars up to `i`, so
  feeding them into an engine keeps the no-look-ahead property.
