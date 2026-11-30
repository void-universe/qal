# SuperTrend

Long while the SuperTrend direction is up, short while it is down (ATR 10, multiplier 3.0 — the original study defaults).


## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_sample_supertrend  tests/data/simple.csv
```

## What it demonstrates

Shows TA_SuperTrend, the streaming version of the classic study: the trend used in on_bar() is the value as of the current bar.
