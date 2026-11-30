# QAL golden test

`tests/data/simple.csv` holds four hand-designed bars:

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

Adding slippage of 10 bps per side gives:

```
entry 102 * 1.001 = 102.102
exit  104 * 0.999 = 103.896
equity = 100000 + (103.896 - 102.102) = 100001.794
```

## What the test pins down

| Check | Meaning |
| ----- | ------- |
| entry fill price is 102 (bar 2 open), not 101 (bar 1 close) | no look-ahead |
| exit fill price is 104 (last close) | end-of-series liquidation works |
| `trades == 2`, `roundtrips == 1` | bookkeeping matches the expectations |
| `equity == 100002` exactly | the whole accounting chain is consistent |
| slippage case equals `100001.794` | costs are applied on both sides |

The `Recorder` test additionally asserts that a strategy is only ever handed
bars in order, up to the current one.

## Why it matters

The golden numbers are computed by hand, not by the engine, so they catch
regressions in fill timing, fee application, slippage direction, position
averaging and the final liquidation — the places where a backtester silently
becomes optimistic.

Run it with:

```bash
ctest --test-dir build --output-on-failure
# or
./build/qal_tests
```
