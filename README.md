# QAL — Quant Abstract Layer

A small, dependency-free C++ backtest kernel for systematic futures trading.

QAL separates **what a strategy wants** (orders) from **how orders are executed**
(fill price, slippage, fees, position tracking, margin liquidation). The whole
execution semantics live in one place, so a strategy can be validated against a
hand-checkable simulation.

- C++98 only — no external dependencies, no STL beyond `std::vector`.
- Deterministic: same bars + same config ⇒ same equity, to the last cent.
- **~5 ns per bar** of engine time (see [Performance](#performance)).
- Unit + golden tests that pin the exact, hand-computed numbers.

---

## Concepts

```
Bar          one OHLC bar
Order        what a strategy wants (side, lots, market/limit)
Strategy     init() / warmup_bar() / on_bar() -> orders
PositionTracker  net position, volume-weighted entry price, realised PnL
Engine       drives bars, fills orders, applies costs, liquidates on margin
```

A strategy is called once per bar:

1. `warmup_bar(bar)` — fold the bar into the indicator state. Called for **every**
   bar, including warm-up bars.
2. `on_bar(bar, position, equity, out, max_orders)` — return the orders you want.
   Returned market orders are filled by the engine at the **next bar's open**.

That ordering is the whole no-look-ahead guarantee: a strategy only ever sees
the current bar, and never gets to trade on the bar it just observed.

## Per-bar engine sequence

| Step | What happens |
| ---- | ------------ |
| 1 | Fill the market orders queued on the previous bar at today's open ± slippage |
| 2 | Margin liquidation check (`MMR = margin_ratio / 2`) |
| 3 | `warmup_bar(today)` — update indicators |
| 4 | `on_bar(today)` — collect orders (skipped during warm-up) |
| 5 | Record end-of-bar equity and position; stop at ruin (`equity <= 0`) |

Execution details, all mirrored from the Python reference implementation:

```
fill price   = next_open * (1 + slip)   for buys
             = next_open * (1 - slip)   for sells
fee          = turnover_notional * fee_rate   (charged on every fill)
liquidation  = long:  low  <= avg_ep * (1 - margin + MMR)
               short: high >= avg_ep * (1 + margin - MMR)
size         = round( equity * (lev / margin) / (price * ct_val) / lot_sz ) * lot_sz
```

## Layout

```
include/qal/
  types.h      Bar, Order, StrategyCfg, EngineCfg
  strategy.h   Strategy base class + position_size()
  position.h   PositionTracker
  exec.h       slippage and next-open fill price
  metrics.h    max drawdown, Sharpe
  data.h       Series (RAII bar container, CSV loader)
  engine.h     Engine, TradeRec, BtResult
  qal.h        umbrella header
src/           one .cpp per header
tests/         unit + golden tests (no external framework)
bench/         throughput benchmark (qal_bench)
```

## Performance

Measured with qal_bench (Release, MSVC 19.5, x64, 250,000 synthetic bars,
best of 5 runs, spread over 5 repeat runs):

| Operation | Throughput | Per bar |
| --------- | ---------- | ------- |
| CSV load (Series::load) | 1.6 M bars/s | 0.63 microsecond |
| Engine, hold strategy (almost no trading) | 245 M bars/s | **4.1 ns** |
| Engine, flip every bar (max turnover) | 125 M bars/s | **7.9 ns** |

For scale: a 5-year daily backtest (1,200 bars) runs in **~5 microseconds**;
one million bars in **~8 ms**.

### Cache behaviour

Per bar the engine touches:

`
read   48 B   one Bar (open/high/low/close/day/vol) -> 1.33 bars per 64 B line
write  12 B   equity curve (8 B) + position log (4 B)
-----
total  60 B per bar
`

At 7.9 ns/bar that is **~7.6 GB/s of read+write traffic**, i.e. close to the
single-core streaming bandwidth of a typical desktop CPU — the engine is near
the memory roofline, and the remaining cost is split between memory traffic and
the two virtual calls per bar.

Two cheap cache-friendly changes were measured and kept:

| Variant | hold (ns/bar) | flip (ns/bar) |
| ------- | ------------- | ------------- |
| baseline | 4.0 | 9.1 |
| + 	rades_.reserve() (avoids 18 reallocations / ~8 MB of copies) | 4.5 | 7.6 |
| + software prefetch (8 bars ahead) | 4.0 | 7.5 |
| both | 4.5 | 7.7 |

High-turnover strategies gain **~15%**; low-turnover runs are inside the noise
(the timer resolution is ~1 ms per run).

A struct-of-arrays layout was also prototyped. **Pure field reads** get twice as
fast (AoS 48 B: 2.23 ns/bar, SoA 32 B: 1.06 ns/bar on 4 M bars), but inside the
real engine a 32-byte Bar (prices only, day moved to a cold array) improved
the flip case only from 8.2 to 7.7 ns/bar (**~6%**), because the loop is limited
by the trade log and virtual dispatch rather than by the bar stream. It also
removes day from the strategy-facing Bar, so it was not adopted.

Run it yourself:

`ash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_bench 250000 5
`

## Build

Requires a C++ compiler and CMake ≥ 3.15.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Then run the test suite:

```bash
ctest --test-dir build --output-on-failure
# or directly:
./build/qal_tests
```

### Visual Studio

```bash
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
```

Open `build-vs/qal_futures.slnx` (or `.sln` with older generators).

## Minimal example

```cpp
#include "qal/qal.h"

int main() {
    Series series;
    if (!series.load("bars.csv")) return 1;

    StrategyCfg scfg = {20, 2.0, 0.3, 10.0, 0.12, 999999.0, 1, 0.0, 0};
    EngineCfg   ecfg = {100000.0, 0.00012, 0.00015, 21, 0.0};

    MyStrategy strat;            // your Strategy subclass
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

## Golden test

`tests/data/simple.csv` contains four hand-designed bars:

```
day        open high low  close
20260105   100  102  99   101
20260106   101  103  100  102
20260107   102  104  101  103
20260108   103  105  102  104
```

A toy strategy buys one lot as soon as it is flat. The engine queues the order
on bar 1 and fills it at bar 2's **open (102)**, then liquidates at the last
close (104). With `ct_val = 1` and no costs:

```
PnL    = (104 - 102) * 1 lot * 1 = 2
equity = 100000 + 2 = 100002
```

The test asserts this exact number, plus the fill prices, plus that the strategy
never sees a bar it should not. Adding slippage of 10 bps per side gives

```
entry 102 * 1.001 = 102.102
exit  104 * 0.999 = 103.896
equity = 100000 + (103.896 - 102.102) = 100001.794
```

Both are checked by `test_golden_buy_once_no_cost` and
`test_golden_buy_once_with_slip`.

## Documentation

Doxygen comments are used throughout. To build the HTML docs:

```bash
doxygen Doxyfile     # -> docs/html/index.html
```

## License

MIT — see `LICENSE`.
