/**
 * @file  data.h
 * @brief Bar container with RAII ownership.
 */
#ifndef QAL_DATA_H
#define QAL_DATA_H

#include <vector>

#include "types.h"

/**
 * @brief Owns a series of bars; frees them automatically on destruction.
 *
 * Copying is disabled so that two objects can never own the same buffer.
 *
 * Example:
 * @code
 *   Series s;
 *   if (!s.load("bars.csv")) return 1;
 *   for (int i = 0; i < s.size(); ++i) use(s[i].close);
 * @endcode
 */
class Series {
public:
    /** @brief Construct an empty series. */
    Series();

    /**
     * @brief Construct and load from a CSV file.
     * @param[in] path CSV path (day,open,high,low,close; header optional).
     */
    explicit Series(const char* path);

    /** @brief Release the bars (owned by std::vector). */
    ~Series();

    /**
     * @brief Load bars from a CSV file.
     * @param[in] path CSV path (day,open,high,low,close; header optional).
     * @return true on success; on failure the series stays empty.
     */
    bool load(const char* path);

    /**
     * @brief Replace the contents from an in-memory vector (copies the bars).
     * @param[in] bars Bars to copy; their days are kept alongside.
     */
    void assign(const std::vector<Bar>& bars);

    /** @brief Drop every bar (keeps the object usable). */
    void clear() { bars_.clear(); }

    /**
     * @brief Append one bar, as it arrives from the market.
     * @param[in] bar Bar to append.
     */
    void push_back(const Bar& bar) { bars_.push_back(bar); }

    /** @return Trading day of the last bar (0 when empty). */
    int last_day() const { return bars_.empty() ? 0 : bars_.back().day; }

    /** @return true when the series holds a bar for @p day. */
    bool has(int day) const;

    /** @return Timestamp of the last bar (0 when empty). */
    Timestamp last_ts() const { return bars_.empty() ? 0 : bars_.back().ts; }

    /** @return true when the series holds a bar at timestamp @p ts. */
    bool has_ts(Timestamp ts) const;

    /** @return Number of bars. */
    int size() const { return (int)bars_.size(); }

    /**
     * @brief Read-only access to one bar.
     * @param[in] i Index, caller guarantees 0 <= i < size().
     * @return The bar at index @p i.
     */
    const Bar& operator[](int i) const { return bars_[i]; }

    /** @return Pointer to the first bar (nullptr when empty). */
    const Bar* data() const { return bars_.empty() ? 0 : &bars_[0]; }

private:
    std::vector<Bar> bars_;   /**< Owned storage. */
};

#endif /* QAL_DATA_H */
