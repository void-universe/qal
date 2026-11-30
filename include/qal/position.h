/**
 * @file  position.h
 * @brief Position tracking (mirrors _PositionTracker in core/engine.py).
 *
 * Tracks the net position and the volume-weighted entry price, and returns
 * the realised P&L (fees included) of every fill.
 */
#ifndef QAL_POSITION_H
#define QAL_POSITION_H

/** @brief Net position, weighted entry price and average leverage. */
struct PositionTracker {
    int    pos;       /**< OUT: net position, positive = long, 0 = flat */
    double avg_ep;    /**< OUT: volume-weighted entry price (0 when flat) */
    double avg_lev;   /**< OUT: volume-weighted leverage (bookkeeping only) */
};

/**
 * @brief Reset the tracker to the flat state.
 * @param[out] t Tracker to initialise (pos = 0, avg_ep = 0, avg_lev = 20).
 */
void tracker_init(PositionTracker* t);

/**
 * @brief Apply one fill and update the tracker in place.
 *
 * Handles opening, adding, reducing and reversing exactly as the Python
 * implementation does.
 *
 * @param[in,out] t        Position state, updated in place.
 * @param[in]     side     SIDE_BUY or SIDE_SELL.
 * @param[in]     size     Number of lots (> 0).
 * @param[in]     fill_px  Fill price, slippage already applied.
 * @param[in]     ct_val   Contract multiplier.
 * @param[in]     leverage Leverage for this fill (bookkeeping only).
 * @param[in]     fee      One-way fee rate.
 * @return Realised P&L of this fill, fees included (negative = loss).
 */
double tracker_execute(PositionTracker* t, int side, int size, double fill_px,
                       double ct_val, double leverage, double fee);

#endif /* QAL_POSITION_H */
