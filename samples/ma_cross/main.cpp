/**
 * @file  ma_cross/main.cpp
 * @brief Sample: SMA(20)/SMA(60) crossover, single instrument.
 */
#include "../sample_common.h"

#include "../../include/qal/ta_stream.h"

class MaCross : public Strategy {
public:
    MaCross() : fast_(20), slow_(60), seen_(0), want_(0) {}

    void init(const StrategyCfg& cfg) {
        (void)cfg;
        fast_.reset(20);
        slow_.reset(60);
        seen_ = 0;
        want_ = 0;
    }

    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        const Series& s = market[0];
        while (seen_ < s.size()) {
            fast_.update(s[seen_].close);
            slow_.update(s[seen_].close);
            seen_++;
        }
        (void)now;

        out->legs.clear();
        LegTarget leg;
        leg.id = 0;
        leg.dir = 0;
        leg.weight = 0.0;

        if (fast_.ready() && slow_.ready()) {
            const int want = (fast_.value() > slow_.value()) ? 1 : -1;
            leg.dir = want;
            leg.weight = 1.0;
            want_ = want;
        }
        (void)want_;
        out->legs.push_back(leg);
    }

private:
    TA_SMA fast_;
    TA_SMA slow_;
    int seen_;
    int want_;
};

int main(int argc, char** argv) {
    MaCross strat;
    return run_sample(&strat, argc, argv);
}
