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

```cpp
#include "qal/qal.h"

class MyStrategy : public Strategy {
public:
    void init(const StrategyCfg&) {}
    void warmup_bar(const Bar&) {}

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (position != 0 || max_orders < 1) return 0;
        out[0].side = SIDE_BUY;
        out[0].offset = OFFSET_OPEN;
        out[0].size = 1;
        out[0].type = TYPE_MARKET;
        out[0].price = 0.0;
        out[0].lever = 1.0;
        return 1;
    }
};

int main() {
    Series series;
    if (!series.load("bars.csv")) return 1;

    StrategyCfg scfg = {20, 2.0, 0.3, 10.0, 0.12, 999999.0, 1, 0.0, 0};
    EngineCfg   ecfg = {100000.0, 0.00012, 0.00015, 21, 0.0};

    MyStrategy strat;
    strat.init(scfg);

    std::vector<double> eq(series.size() + 1);
    std::vector<int>    pos(series.size() + 1);
    BtResult res;

    Engine engine(&strat);
    engine.run(series, ecfg, scfg, &res, &eq[0], &pos[0]);

    printf("equity %.2f  sharpe %.3f  mdd %.2f%%\n",
           res.equity_final, res.sharpe, res.mdd * 100.0);
}
```

## Minimal cross-sectional example

Single-series strategies use `Engine`; books of many instruments use
`Portfolio`. You supply, for each day, the target direction and weight of every
instrument — the portfolio handles sizing, fills, fees and the aggregated P&L:

```cpp
std::map<std::string, Series> market;          // "P0" .. "P7" -> bars
std::map<std::string, LegSpec> specs;          // ct_val, margin, lot_sz, max_lots
std::vector<BookTarget> books;

for (int d = 20; d < n; d++) {                 // 20-bar momentum
    std::vector<std::pair<double, std::string> > rank;
    for (int k = 0; k < prods; k++)
        rank.push_back(std::make_pair(
            market[names[k]][d].close / market[names[k]][d - 20].close - 1.0,
            names[k]));
    std::sort(rank.begin(), rank.end());

    BookTarget book;
    book.day = day[d];
    for (int k = 0; k < prods; k++) {
        LegTarget leg;
        leg.prod   = names[k];
        leg.dir    = 0;
        leg.weight = 0.0;
        book.legs.push_back(leg);
    }
    book.legs[index_of(rank.back().second)].dir   = +1;   // long the best
    book.legs[index_of(rank.back().second)].weight = 1.0;
    book.legs[index_of(rank.front().second)].dir   = -1;  // short the worst
    book.legs[index_of(rank.front().second)].weight = 1.0;
    books.push_back(book);
}

Portfolio book(books, market, specs, ecfg);
PortfolioResult res;
book.run(0.0, &res);        // 0 = no volatility targeting
```

A complete, runnable version (8 synthetic instruments, deterministic bars) is in
[`samples/cross_section`](samples/cross_section).

## API at a glance

| Type | Purpose |
| ---- | ------- |
| `Bar` | one OHLC bar |
| `Order` | side, lots, market/limit |
| `Strategy` | `init()` / `warmup_bar()` / `on_bar()` |
| `Engine` | drives bars, fills orders, applies costs, liquidates |
| `Series` | RAII bar container with a CSV loader |
| `TA` | batch indicators: SMA, EMA, ATR, RSI, channels, stdev, MACD, SuperTrend |
| `TA_SMA`, `TA_ATR`, … | streaming indicators — the ones strategies should use |
| `PositionTracker` | net position, weighted entry, realised PnL |
| `BtResult` | equity, CAGR, max drawdown, Sharpe, fees |

Strategies only ever see the current bar, and returned market orders fill at the
next bar's **open ± slippage** — that ordering is the whole no-look-ahead
guarantee.

## Samples

Generic textbook rules, no proprietary logic. Each one appends the bar in
`warmup_bar()` and advances its streaming indicators, so nothing beyond the
current bar can leak into a decision:

```cpp
void warmup_bar(const Bar& bar) {
    series_.push_back(bar);
    fast_.update(bar.close);
}
int on_bar(const Bar& bar, ...) {
    if (!fast_.ready()) return 0;
    const double ma = fast_.value();   // value as of this bar
    ...
}
```

| Binary | Rule |
| ------ | ---- |
| `qal_sample_ma` | SMA(20) / SMA(60) crossover |
| `qal_sample_breakout` | Donchian 55-bar channel breakout |
| `qal_sample_rsi` | RSI(14) oversold/overbought reversal |
| `qal_sample_supertrend` | SuperTrend (ATR 10, x3.0 — original study defaults) |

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
