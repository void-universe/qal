/**
 * @file  supertrend/main.cpp
 * @brief Sample: SuperTrend trend following, single instrument.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

class SuperTrendSample : public Strategy {
public:
    SuperTrendSample() : st_(10, 3.0, false), seen_(0) {}

    void init(const StrategyCfg& cfg) {
        (void)cfg;
        st_.reset(10, 3.0, false);
        seen_ = 0;
    }

    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        const Series& s = market[0];
        while (seen_ < s.size()) {
            st_.update(s[seen_]);
            seen_++;
        }
        (void)now;

        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;
        if (st_.ready()) {
            leg.dir = (st_.trend() > 0.0) ? 1 : -1;
            leg.weight = 1.0;
        }
        out->legs.push_back(leg);
    }

private:
    TA_SuperTrend st_;
    int seen_;
};

int main(int argc, char** argv) {
    SuperTrendSample strat;
    return run_sample(&strat, argc, argv);
}
