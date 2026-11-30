/**
 * @file  position.cpp
 * @brief Position tracking implementation (mirrors _PositionTracker.execute).
 */
#include "../include/qal/position.h"

#include <stdlib.h>

/**
 * @brief Reset the tracker to the flat state.
 * @param[out] t Tracker to initialise.
 */
void tracker_init(PositionTracker* t) {
    t->pos = 0;
    t->avg_ep = 0.0;
    t->avg_lev = 20.0;
}

/**
 * @brief Apply one fill and update the tracker in place.
 * @param[in,out] t        Position state, updated in place.
 * @param[in]     side     SIDE_BUY or SIDE_SELL.
 * @param[in]     size     Number of lots (> 0).
 * @param[in]     fill_px  Fill price, slippage already applied.
 * @param[in]     ct_val   Contract multiplier.
 * @param[in]     leverage Leverage for this fill (bookkeeping only).
 * @param[in]     fee      One-way fee rate.
 * @return Realised P&L of this fill, fees included.
 */
double tracker_execute(PositionTracker* t, int side, int size, double fill_px,
                       double ct_val, double leverage, double fee) {
    int delta = (side > 0) ? size : -size;
    double pnl = 0.0;

    if (t->pos == 0) {
        /* Flat -> open a new position; charge the opening fee. */
        t->pos = delta;
        t->avg_ep = fill_px;
        t->avg_lev = leverage;
        pnl -= (double)size * fill_px * ct_val * fee;
    } else if ((t->pos > 0 && delta > 0) || (t->pos < 0 && delta < 0)) {
        /* Same direction -> add; entry price is volume weighted. */
        int total = abs(t->pos) + size;
        t->avg_ep = (t->avg_ep * abs(t->pos) + fill_px * size) / (double)total;
        t->avg_lev = (t->avg_lev * abs(t->pos) + leverage * size) / (double)total;
        t->pos += delta;
        pnl -= (double)size * fill_px * ct_val * fee;
    } else {
        /* Opposite direction -> close first, then reverse with the remainder. */
        int close_qty = abs(t->pos) < size ? abs(t->pos) : size;
        if (t->pos > 0) pnl = (double)close_qty * ct_val * (fill_px - t->avg_ep);
        else            pnl = (double)close_qty * ct_val * (t->avg_ep - fill_px);
        pnl -= (double)close_qty * fill_px * ct_val * fee;

        if (size > abs(t->pos)) {
            int remain = size - abs(t->pos);
            t->pos = (side > 0) ? remain : -remain;
            t->avg_ep = fill_px;
            t->avg_lev = leverage;
            pnl -= (double)remain * fill_px * ct_val * fee;
        } else {
            t->pos += delta;
            if (t->pos == 0) t->avg_ep = 0.0;
        }
    }
    return pnl;
}
