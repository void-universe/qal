# Cross-sectional momentum

Rank 8 synthetic instruments by 20-bar momentum, long the top 2 and short the bottom 2 with equal weights.


## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/qal_sample_cross_section  tests/data/simple.csv
```

## What it demonstrates

Shows the Portfolio driver: the strategy builds a BookTarget per day and the portfolio turns it into lots, fills and P&L. The instruments and bars are fake and deterministic on purpose.
