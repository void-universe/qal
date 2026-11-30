# QAL golden test

`tests/data/simple.csv` holds four hand-designed bars:

```
day        open high low  close
20260105   100  102  99   101
20260106   101  103  100  102
20260107   102  104  101  103
20260108   103  105  102  104
```

A toy strategy always targets a long position. It queues the target on bar 1,
the engine fills it at bar 2's **open (102)**, then liquidates at the last close
(104). Sizing uses `lots = equity * (lev / margin) / (price * ct_val)`; with
`cap = 1020`, `lev = 1`, `margin = 1`, `ct_val = 1` that is 10 lots:

```
lots   = 1020 / 102                     = 10
PnL    = (104 - 102) * 10 lots * 1      = 20
equity = 1020 + 20                      = 1040
```

Adding slippage of 10 bps per side gives:

```
entry 102 * 1.001 = 102.102
exit  104 * 0.999 = 103.896
equity = 1020 + 10 * (103.896 - 102.102) = 1037.94
```

## What the test pins down

| Check | Meaning |
| ----- | ------- |
| entry fill price is 102 (bar 2 open), not 101 (bar 1 close) | no look-ahead |
| exit fill price is 104 (last close) | end-of-series liquidation works |
| `trades == 2`, `roundtrips == 1` | bookkeeping matches the expectations |
| `equity == 1040` exactly | the whole accounting chain is consistent |
| slippage case equals `1037.94` | costs are applied on both sides |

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
