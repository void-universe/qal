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

/** @brief One OHLC bar (daily bars in this engine). */
struct Bar {
    int    day;      /**< IN/OUT: trading day, e.g. 20261130 */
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
