English | [简体中文](README.zh-CN.md)

# QAL — Quant Abstract Layer

A small, dependency-free C++ backtest kernel for systematic futures trading.

QAL separates **what a strategy wants** (orders) from **how orders are executed**
(fill price, slippage, fees, position tracking, margin liquidation), so the
execution semantics live in one place and can be validated against a
hand-checkable simulation.

- **C++98 only** — no external dependencies, no STL beyond `std::vector`.
- **Deterministic** — same bars + same config gives the same equity, to the cent.
- **Fast** — ~5 ns of engine time per bar (see [docs/PERFORMANCE.md](docs/PERFORMANCE.md)).
- **No look-ahead by construction** — a strategy only sees the current bar, and
  every order fills at the *next* bar's open.
- Unit + golden tests pin the exact, hand-computed numbers.

## Quick start

```bash
git clone https://github.com/void-universe/qal.git
cd qal
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure     # 68 checks
```

Try a sample strategy on the bundled test data:

```bash
./build/qal_sample_ma tests/data/simple.csv
```

Visual Studio:

```bash
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
# open build-vs/qal.slnx -> projects: qal, qal_tests, qal_bench,
#                              qal_sample_ma, qal_sample_breakout, qal_sample_rsi, qal_sample_supertrend
```

> CMake writes project files at **configure** time. After adding a target,
> re-run the `cmake -S . -B build-vs ...` command, not just `cmake --build`.

## Minimal example

A strategy is asked once per bar and returns the **target book** for that bar.
This one buys when the close is above SMA(20) and sells below it — the simplest
useful rule, and the shape every sample in `samples/` follows:

```cpp
#include "qal/qal.h"
#include "qal/ta.h"

class SmaStrategy : public Strategy {
public:
    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        (void)now;
        const Series& s = market[0];          // single instrument
        std::vector<double> sma;
        TA::sma(s, 20, sma);                  // SMA(20), one value per bar
        const double last = sma.back();

        LegTarget leg;
        leg.id = 0;                           // universe index
        leg.weight = 1.0;                     // full risk budget
        if (last != last)                     // NaN: still warming up
            leg.dir = 0;
        else
            leg.dir = (s[s.size() - 1].close > last) ? +1 : -1;

        out->legs.assign(1, leg);
    }
};

int main() {
    Series series;
    if (!series.load("bars.csv")) return 1;

    StrategyCfg scfg = {20, 2.0, 0.3, 10.0, 0.12, 999999.0, 1, 0.0, 0};
    EngineCfg   ecfg = {100000.0, 0.00012, 0.00015, 21, 0.0};

    SmaStrategy strat;
    std::vector<double> eq(series.size() + 1);
    std::vector<int>    pos(series.size() + 1);
    BtResult res;

    Engine engine(&strat);
    engine.run(series, ecfg, scfg, &res, &eq[0], &pos[0]);

    printf("equity %.2f  sharpe %.3f  mdd %.2f%%\n",
           res.equity_final, res.sharpe, res.mdd * 100.0);
}
```

The driver sizes the position from the leg weight (`equity * (lev / margin) *
weight`), and fills any direction change at the **next bar's open ± slippage**.

## Minimal cross-section example

Multi-instrument books use `Portfolio`: the same `Strategy` is handed to it, and
`on_bar` receives the whole universe in `market` — return the target dir/weight
per instrument and the portfolio handles sizing, fills, fees and P&L:

```cpp
std::vector<Series> market;          // bars, indexed by universe id
std::vector<LegSpec> specs;          // contract specs per universe id

MomentumBook strat;                  // an ordinary Strategy (samples/cross_section)
Portfolio book(market, specs, ecfg);
PortfolioResult res;
book.run(&strat, 0.0, &res);         // 0 = vol targeting off
```

`on_bar` reads `market[k]` for instrument k and returns several
`LegTarget{id, dir, weight}` legs. Full runnable version:
[`samples/cross_section`](samples/cross_section).

## API at a glance

| Type | Purpose |
| ---- | ------- |
| `Bar` | one OHLC bar |
| `Order` | side, lots, market/limit |
| `Strategy` | `init()` + the single `on_bar(now, market, out)` hook |
| `Engine` | drives bars, fills orders, applies costs, liquidates |
| `Portfolio` | multi-instrument daily book driver (same `Strategy` interface) |
| `Series` | RAII bar container with a CSV loader |
| `TA` | batch indicators: SMA, EMA, ATR, RSI, channels, stdev, MACD, SuperTrend |
| `TA_SMA`, `TA_ATR`, … | streaming indicators — the ones strategies should use |
| `PositionTracker` | net position, weighted entry, realised PnL |
| `BtResult` | equity, CAGR, max drawdown, Sharpe, fees |

Strategies only ever see the current bar, and returned market orders fill at the
next bar's **open ± slippage** — that ordering is the whole no-look-ahead
guarantee.

Only market orders are filled (next open ± slippage); the `Order` limit fields
are reserved for a future execution model. `EngineCfg.warmup` skips signal
taking for the first N bars, but a strategy must still guard its own indicators
with `ready()`.

## Samples

Generic textbook rules, no proprietary logic. They all use the same single
`on_bar` shown above — the only difference is the rule inside it (streaming
indicators are fed with a `seen_` cursor, so nothing beyond the current bar can
leak into a decision):

| Binary | Rule |
| ------ | ---- |
| `qal_sample_ma` | SMA(20) / SMA(60) crossover |
| `qal_sample_breakout` | Donchian 55-bar channel breakout |
| `qal_sample_rsi` | RSI(14) oversold/overbought reversal |
| `qal_sample_supertrend` | SuperTrend (ATR 10, x3.0 — original study defaults) |
| `qal_sample_cross_section` | 20-bar momentum: long top 2 / short bottom 2 |

```bash
./build/qal_sample_breakout tests/data/simple.csv
```

## Documentation

- [docs/PERFORMANCE.md](docs/PERFORMANCE.md) — throughput, cache behaviour, profiling
- [docs/TA.md](docs/TA.md) — technical indicators
- [docs/GOLDEN_TEST.md](docs/GOLDEN_TEST.md) — the hand-computed golden scenario

Doxygen comments are used throughout; generate HTML with `doxygen Doxyfile`.

## License

MIT — see [LICENSE](LICENSE).
