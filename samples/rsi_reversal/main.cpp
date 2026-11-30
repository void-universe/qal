/**
 * @file  rsi_reversal/main.cpp
 * @brief Sample: RSI(14) mean reversion, single instrument.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

class RsiReversal : public Strategy {
public:
    RsiReversal() : rsi_(14), seen_(0), prev_(0.0), has_prev_(false) {}

    void init(const StrategyCfg& cfg) {
        (void)cfg;
        rsi_.reset(14);
        seen_ = 0;
        prev_ = 0.0;
        has_prev_ = false;
    }

    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        const Series& s = market[0];
        while (seen_ < s.size()) {
            rsi_.update(s[seen_].close);
            seen_++;
        }
        (void)now;

        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;

        if (rsi_.ready()) {
            const double r = rsi_.value();
            const double rp = has_prev_ ? prev_ : r;
            prev_ = r;
            has_prev_ = true;

            if (rp <= 30.0 && r > 30.0) leg.dir = 1;
            else if (rp >= 70.0 && r < 70.0) leg.dir = -1;
            else if (r > 50.0) leg.dir = -1;
            else leg.dir = 1;
            leg.weight = 1.0;
        }
        out->legs.push_back(leg);
    }

private:
    TA_RSI rsi_;
    int seen_;
    double prev_;
    bool has_prev_;
};

int main(int argc, char** argv) {
    RsiReversal strat;
    return run_sample(&strat, argc, argv);
}
