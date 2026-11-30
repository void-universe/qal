# Donchian channel breakout

Long when the close breaks the prior 55-bar high, short on the prior 55-bar low, exit at the mid channel.


## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_sample_breakout  tests/data/simple.csv
```

## What it demonstrates

Shows how to snapshot an indicator before updating it, so the threshold used by on_bar() is the channel of the *previous* bars.
