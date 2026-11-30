/**
 * @file  data.cpp
 * @brief Bar container implementation (RAII).
 */
#include "../include/qal/data.h"

#include <stdio.h>

/** @brief Construct an empty series. */
Series::Series() {}

/**
 * @brief Construct and load from a CSV file.
 * @param[in] path CSV path.
 */
Series::Series(const char* path) {
    load(path);
}

/**
 * @brief Replace the contents from an in-memory vector.
 * @param[in] bars Bars to copy (days are derived from their day field).
 */
void Series::assign(const std::vector<Bar>& bars) {
    bars_ = bars;
}

/** @brief Release the bars (handled by std::vector). */
Series::~Series() {
}

/**
 * @brief Load bars from a CSV file.
 * @param[in] path CSV path (day,open,high,low,close; header optional).
 * @return true on success.
 */
bool Series::load(const char* path) {
    FILE* f = fopen(path, "r");
    char line[512];
    if (!f) return false;
    bars_.clear();
    while (fgets(line, sizeof(line), f)) {
        int day;
        double o, h, l, c;
        Bar b;
        /* Header or malformed rows are skipped (sscanf needs 5 fields). */
        if (sscanf(line, "%d,%lf,%lf,%lf,%lf", &day, &o, &h, &l, &c) != 5) continue;
        b.day = day;
        b.ts = ts_from_day(day);
        b.open = o;
        b.high = h;
        b.low = l;
        b.close = c;
        b.vol = 0.0;
        bars_.push_back(b);
    }
    fclose(f);
    return !bars_.empty();
}

bool Series::has(int day) const {
    int i;
    for (i = (int)bars_.size() - 1; i >= 0; --i) {
        if (bars_[i].day == day) return true;
        if (bars_[i].day < day) break;
    }
    return false;
}

bool Series::has_ts(Timestamp ts) const {
    int i;
    for (i = (int)bars_.size() - 1; i >= 0; --i) {
        if (bars_[i].ts == ts) return true;
        if (bars_[i].ts < ts) break;
    }
    return false;
}
