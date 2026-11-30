# RSI mean reversion

RSI(14): buy after it leaves oversold (>30), sell after it leaves overbought (<70), exit when it returns to 50.


## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_sample_rsi_reversal  tests/data/simple.csv
```

## What it demonstrates

Shows a streaming oscillator (TA_RSI) plus the previous value, which is what most cross-over style rules need.
