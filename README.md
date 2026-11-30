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
  ta.h         TA: SMA, EMA, ATR, RSI, channels, stdev, MACD
  engine.h     Engine, TradeRec, BtResult
  qal.h        umbrella header
src/           one .cpp per header
tests/         unit + golden tests (no external framework)
bench/         throughput benchmark (qal_bench)
samples/       three generic textbook strategies
```

## Technical indicators

`TA` computes indicators on a whole `Series` and returns one value per bar,
with `NaN` during the warm-up window so callers can simply skip it:

```cpp
Series series;
series.load("bars.csv");

std::vector<double> fast, slow;
TA::sma(series, 20, fast);      // NaN, NaN, ..., value, value
TA::sma(series, 60, slow);

for (int i = 0; i < series.size(); ++i) {
    if (fast[i] != fast[i] || slow[i] != slow[i]) continue;  // NaN
    // use fast[i] / slow[i]
}
```

| Indicator | Signature |
| --------- | --------- |
| Simple MA | `TA::sma(series, period, out)` |
| Exponential MA | `TA::ema(series, period, out)` |
| True range | `TA::true_range(series, out)` |
| Average true range (Wilder) | `TA::atr(series, period, out)` |
| RSI (Wilder) | `TA::rsi(series, period, out)` |
| Rolling highest high | `TA::highest(series, period, out)` |
| Rolling lowest low | `TA::lowest(series, period, out)` |
| Rolling std dev | `TA::stdev(series, period, out)` |
| MACD | `TA::macd(series, fast, slow, signal, macd, sig, hist)` |

## Samples

Three small, generic strategies live in `samples/`. They contain no proprietary
logic — just textbook rules — and show how to wire `TA` output into a strategy:

| Sample | Rule |
| ------ | ---- |
| `qal_sample_ma` | SMA(20) / SMA(60) crossover, long or short |
| `qal_sample_breakout` | Donchian 55-bar channel breakout, exit at the mid |
| `qal_sample_rsi` | RSI(14): long after leaving oversold, short after overbought |

```bash
./build/qal_sample_ma  bars.csv
./build/qal_sample_breakout bars.csv
./build/qal_sample_rsi bars.csv
```

Each prints one line:

```
bars=1200  trades=84  final_equity=1034210.55  cagr=12.80%  mdd=-9.40%  sharpe=1.21
```

## Performance

Measured with `qal_bench` (Release, MSVC 19.5, x64, 250,000 synthetic bars,
best of 5 runs):

| Strategy | Trades | Per bar | Throughput |
| -------- | ------ | ------- | ---------- |
| `null` (no orders, engine floor) | 0 | **3.65 ns** | 274 M bars/s |
| `hold` (buy once) | 64 | **4.04 ns** | 248 M bars/s |
| `ma120` (120-bar MA crossover) | 19,740 | **7.14 ns** | 140 M bars/s |
| `flip` (reverse every bar) | 192,780 | **8.18 ns** | 122 M bars/s |
| CSV load (`Series::load`) | — | 0.62 us | 1.6 M bars/s |

For scale: a 5-year daily backtest (1,200 bars) runs in **~8 microseconds**;
one million bars in **~7 ms**.

### Where the time goes

Differential profiling (each row adds one feature to the previous one):

| Component | Cost per bar |
| --------- | ------------ |
| Engine loop only (`null`): two virtual calls, equity/position writes | 3.65 ns |
| + simple strategy logic (`hold`) | +0.39 ns |
| + a real strategy (`ma120`, running-sum SMA + sizing) | +3.5 ns |
| + trade bookkeeping (`flip`, ~1 fill per bar) | +4.5 ns per fill |

So the engine floor is **3.65 ns/bar**, a typical trend strategy adds 3-4 ns,
and every executed fill costs a further ~4.5 ns (position tracking plus one
trade-log record). The strategy/engine split for `ma120` is 52 / 48 percent.

### Cache behaviour

Per bar the engine touches:

```
read   48 B   one Bar (open/high/low/close/day/vol) -> 1.33 bars per 64 B line
write  12 B   equity curve (8 B) + position log (4 B)
-----
total  60 B per bar
```

At ~7 ns/bar that is **~8.5 GB/s of read+write traffic**, close to the
single-core streaming bandwidth of a desktop CPU: the kernel is near the memory
roofline, and the remainder is split between memory traffic and the two virtual
calls per bar.

Two cache-friendly changes were measured and kept:

| Variant | hold (ns/bar) | flip (ns/bar) |
| ------- | ------------- | ------------- |
| baseline | 4.0 | 9.1 |
| + `trades_.reserve()` (avoids repeated reallocations) | 4.5 | 7.6 |
| + software prefetch (8 bars ahead) | 4.0 | 7.5 |
| both | 4.5 | 7.7 |

High-turnover strategies gain **~15%**; low-turnover runs are inside the timer
noise (~1 ms resolution per run).

A struct-of-arrays layout was also prototyped. **Pure field reads** get twice as
fast (AoS 48 B: 2.23 ns/bar vs SoA 32 B: 1.06 ns/bar over 4 M bars), but inside
the real engine a 32-byte `Bar` (prices only, `day` moved to a cold array)
improved the flip case only from 8.2 to 7.7 ns/bar (**~6%**), because the loop is
limited by the trade log and virtual dispatch rather than the bar stream. It also
removes `day` from the strategy-facing struct, so it was not adopted.

### Profiling notes

Kernel-level ETW sampling (`xperf -on PROC_THREAD+LOADER+PROFILE`) needs an
elevated shell; without it we use differential profiling (run the same engine
with features switched on/off, take the deltas), which needs no privileges and
gives the table above.

Run it yourself:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_bench 250000 5 --profile
```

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

Open `build-vs/qal.slnx` (or `.sln` with older generators). The solution holds one
project per target: `qal`, `qal_tests`, `qal_bench`, plus `ALL_BUILD`, `RUN_TESTS`
and `ZERO_CHECK`.

> CMake writes project files during the **configure** step. After adding a target,
> re-run the `cmake -S . -B build-vs ...` command (not just `cmake --build`), or the
> new target will not appear in the solution.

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
