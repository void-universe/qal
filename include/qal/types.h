/**
 * @file  types.h
 * @brief Basic data types shared by the QAL backtest framework.
 *
 * @note Unit conventions used throughout the engine:
 *       - price : quote units per lot unit
 *       - mult  : quote units per price point (notional = price * mult)
 *       - margin_ratio : fraction (0.12 = 12%)
 *       - fee / slip   : fraction (0.00015 = 1.5 bp)
 */
#ifndef QAL_TYPES_H
#define QAL_TYPES_H


/**
 * @brief UTC timestamp in milliseconds, monotonic (int64).
 *
 * Dates, minutes and ticks share the same type: a daily bar simply carries the
 * timestamp of its session end, so comparisons and Series::has() work for any
 * bar frequency.
 */
#if defined(_MSC_VER)
typedef __int64 Timestamp;
#else
typedef long long Timestamp;
#endif

/** @brief Convert a YYYYMMDD date to its UTC-millisecond timestamp. */
inline Timestamp ts_from_day(int yyyymmdd) {
    /* days since epoch via a civil-date formula (proleptic Gregorian) */
    const int y = yyyymmdd / 10000;
    const int m = (yyyymmdd / 100) % 100;
    const int d = yyyymmdd % 100;
    const int a = (14 - m) / 12;
    const int yy = y + 4800 - a;
    const int mm = m + 12 * a - 3;
    const long jdn = d + (153 * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
    return (Timestamp)(jdn - 2440588L) * 86400000LL;
}

/** @brief Date (YYYYMMDD) of a UTC-millisecond timestamp. */
inline int day_of(Timestamp ts) {
    const long jdn = (long)(ts / 86400000LL) + 2440588L;
    const long a = jdn + 32044L;
    const long b = (4 * a + 3) / 146097L;
    const long c = a - (146097L * b) / 4;
    const long d = (4 * c + 3) / 1461L;
    const long e = c - (1461L * d) / 4;
    const long m = (5 * e + 2) / 153L;
    const int day = (int)(e - (153L * m + 2) / 5 + 1);
    const int month = (int)(m + 3 - 12 * (m / 10));
    const int year = (int)(100L * b + d - 4800 + m / 10);
    return year * 10000 + month * 100 + day;
}

/** @brief One OHLC bar (daily bars in this engine). */
struct Bar {
    int    day;      /**< IN/OUT: trading day, e.g. 20261130 (derived from ts) */
    Timestamp ts;    /**< IN/OUT: UTC milliseconds; primary key for any frequency */
    double open;     /**< IN/OUT: open price */
    double high;     /**< IN/OUT: high price */
    double low;      /**< IN/OUT: low price */
    double close;    /**< IN/OUT: close price (used by signals) */
    double vol;      /**< IN/OUT: volume (unused for now) */
};

/** @brief Order side. */
enum OrderSide {
    SIDE_BUY  =  1,  /**< buy / open long / close short */
    SIDE_SELL = -1   /**< sell / open short / close long */
};

/** @brief Open/close flag of an order. */
enum OrderOffset {
    OFFSET_OPEN  = 0,  /**< open a new position */
    OFFSET_CLOSE = 1,  /**< close an existing position */
    OFFSET_AUTO  = 2   /**< let the engine decide */
};

/** @brief Order type (only market orders are executed for now). */
enum OrderType {
    TYPE_MARKET = 0,  /**< filled at next bar open +/- slip */
    TYPE_LIMIT  = 1   /**< reserved, not executed yet */
};

/**
 * @brief An order emitted by Strategy::on_bar().
 *
 * Orders are executed by the engine at the OPEN of the next bar.
 */
struct Order {
    int    side;     /**< IN: SIDE_BUY or SIDE_SELL */
    int    offset;   /**< IN: OFFSET_OPEN / OFFSET_CLOSE / OFFSET_AUTO */
    int    size;     /**< IN: number of lots, must be > 0 */
    int    type;     /**< IN: TYPE_MARKET (limit not supported yet) */
    double price;    /**< IN: limit price (ignored for market orders) */
    double lever;    /**< IN: leverage recorded with the fill */
};

/** @brief Strategy configuration (mirrors the Python config dict). */
struct StrategyCfg {
    int    atr_period;    /**< IN: ATR lookback (SuperTrend default 20) */
    double multiplier;    /**< IN: ATR multiplier (default 2.0) */
    double lev;           /**< IN: capital utilization (0.3 = 30%) */
    double ct_val;        /**< IN: contract multiplier (notional = price * ct_val) */
    double margin_ratio;  /**< IN: exchange margin ratio (0.12) */
    double max_sz;        /**< IN: max lots per order */
    int    lot_sz;        /**< IN: minimum lot step (1 = integer lots) */
    double stop_loss_atr; /**< IN: ATR stop multiple (0 = disabled) */
    int    cooldown_bars; /**< IN: bars to wait after an exit (0 = disabled) */
};

/** @brief Engine configuration (mirrors BacktestEngine.run engine_cfg). */
struct EngineCfg {
    double cap;       /**< IN: initial capital */
    double fee;       /**< IN: one-way fee rate (rb: 0.00012) */
    double slip;      /**< IN: one-way slippage rate (default 0.00015) */
    int    warmup;    /**< IN: bars used only for indicator warm-up */
    double reinvest;  /**< IN: profit reinvestment ratio (0 = fixed capital) */
};

#endif /* QAL_TYPES_H */
