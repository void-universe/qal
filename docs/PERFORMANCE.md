# QAL performance

Measured with `qal_bench` (Release, MSVC 19.5, x64, 250,000 synthetic bars,
best of 5 runs):

| Strategy | Trades | Per bar | Throughput |
| -------- | ------ | ------- | ---------- |
| `null` (no orders, engine floor) | 0 | **3.65 ns** | 274 M bars/s |
| `hold` (buy once) | 64 | **4.04 ns** | 248 M bars/s |
| `ma120` (120-bar MA crossover) | 19,740 | **7.14 ns** | 140 M bars/s |
| `flip` (reverse every bar) | 192,780 | **8.18 ns** | 122 M bars/s |
| CSV load (`Series::load`) | — | 0.62 µs | 1.6 M bars/s |

For scale: a 5-year daily backtest (1,200 bars) runs in **~8 microseconds**;
one million bars in **~7 ms**.

## Where the time goes

Differential profiling (each row adds one feature to the previous one):

| Component | Cost per bar |
| --------- | ------------ |
| Engine loop only (`null`): two virtual calls, equity/position writes | 3.65 ns |
| + simple strategy logic (`hold`) | +0.39 ns |
| + a real strategy (`ma120`, running-sum SMA + sizing) | +3.5 ns |
| + trade bookkeeping (`flip`, ~1 fill per bar) | +4.5 ns per fill |

The engine floor is **3.65 ns/bar**, a typical trend strategy adds 3-4 ns, and
every executed fill costs a further ~4.5 ns (position tracking plus one
trade-log record). The strategy/engine split for `ma120` is 52 / 48 percent.

## Cache behaviour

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

## Profiling notes

Kernel-level ETW sampling (`xperf -on PROC_THREAD+LOADER+PROFILE`) needs an
elevated shell; without it we use differential profiling (run the same engine
with features switched on/off and take the deltas), which needs no privileges
and produces the table above.

## Reproducing

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/qal_bench 250000 5 --profile
```
