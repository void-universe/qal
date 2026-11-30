/**
 * @file  strategy.h
 * @brief The single strategy interface: one bar in, one target book out.
 *
 * A strategy is asked once per bar. For a single-instrument backtest the market
 * vector holds exactly one Series; for a cross-sectional book it holds many.
 * The market always contains bars up to and including @p now, so a strategy can
 * only ever see the past and the present.
 */
#ifndef QAL_STRATEGY_H
#define QAL_STRATEGY_H

#include <string>
#include <vector>

#include "data.h"
#include "types.h"

/** @brief Contract specification of one instrument. */
struct LegSpec {
    double ct_val;       /**< IN: contract multiplier */
    double margin_ratio; /**< IN: exchange margin ratio */
    int    lot_sz;       /**< IN: minimum lot step */
    double max_lots;     /**< IN: hard cap per instrument */
};

/** @brief Target exposure of one instrument on one bar. */
struct LegTarget {
    int    id;           /**< IN: universe index */
    int    dir;          /**< IN: +1 long, -1 short, 0 flat */
    double weight;       /**< IN: share of the risk budget (0 = not held) */
};

/** @brief Target book for one bar. */
struct BookTarget {
    int day;                            /**< OUT: filled by the driver */
    std::vector<LegTarget> legs;        /**< OUT: desired exposures */
};

/**
 * @brief Classic futures sizing helper.
 * @return lots = round(eq * (lev / margin) / (price * ct_val) / lot_sz) * lot_sz
 */
int position_size(double eq, double lev, double price, double ct_val,
                  double margin_ratio, double max_sz, int lot_sz);

/** @brief Abstract strategy: one bar in, one target book out. */
class Strategy {
public:
    virtual ~Strategy() {}

    /**
     * @brief Optional hook called once before the run starts.
     * @param[in] cfg Strategy parameters.
     */
    virtual void init(const StrategyCfg& cfg) { (void)cfg; }

    /**
     * @brief Produce the target book for the current bar.
     * @param[in]  now    Timestamp of the current bar (UTC ms).
     * @param[in]  market Universe-indexed bars up to and including @p now.
     * @param[out] out    Target book; the driver fills `out->day`.
     */
    virtual void on_bar(Timestamp now, const std::vector<Series>& market,
                        BookTarget* out) = 0;
};

#endif /* QAL_STRATEGY_H */
