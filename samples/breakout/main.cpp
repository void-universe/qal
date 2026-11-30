/**
 * @file  breakout/main.cpp
 * @brief Sample: Donchian channel breakout, single instrument.
 *
 * The channel is snapshotted before the current bar is folded in, so the
 * breakout threshold is the channel of the *previous* N bars.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

class Breakout : public Strategy {
public:
    Breakout() : hi_(55), lo_(55), seen_(0), prev_hi_(0.0), prev_lo_(0.0), has_prev_(false) {}

    void init(const StrategyCfg& cfg) {
        (void)cfg;
        hi_.reset(55);
        lo_.reset(55);
        seen_ = 0;
        prev_hi_ = 0.0;
        prev_lo_ = 0.0;
        has_prev_ = false;
    }

    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        const Series& s = market[0];
        while (seen_ < s.size()) {
            has_prev_ = hi_.ready() && lo_.ready();
            if (has_prev_) {
                prev_hi_ = hi_.value();
                prev_lo_ = lo_.value();
            }
            hi_.update(s[seen_]);
            lo_.update(s[seen_]);
            seen_++;
        }
        (void)now;

        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;

        if (has_prev_) {
            const double mid = (prev_hi_ + prev_lo_) / 2.0;
            const double close = s[s.size() - 1].close;
            if (close > prev_hi_) { leg.dir = 1; }
            else if (close < prev_lo_) { leg.dir = -1; }
            else if (close > mid) { leg.dir = 1; }
            else { leg.dir = -1; }
            leg.weight = 1.0;
        }
        out->legs.push_back(leg);
    }

private:
    TA_Highest hi_;
    TA_Lowest lo_;
    int seen_;
    double prev_hi_;
    double prev_lo_;
    bool has_prev_;
};

int main(int argc, char** argv) {
    Breakout strat;
    return run_sample(&strat, argc, argv);
}
