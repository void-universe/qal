# Moving-average crossover

Long while SMA(20) > SMA(60), short while SMA(20) < SMA(60).


## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_sample_ma_cross  tests/data/simple.csv
```

## What it demonstrates

Shows two streaming indicators (TA_SMA) advanced bar by bar; warmup_bar() appends the bar to the strategy's own Series.
