#pragma once


#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <vector>


namespace gt::driver::details {


/**
 * @brief Local clock with a real-time safe read path.
 *
 * The std::chrono time zone database must not be used on the real-time path: time_zone::get_info() generates
 * and caches DST transitions lazily (libstdc++), i.e. it can allocate memory at any later point in time, for
 * example when the application runs into a time range that has not been requested before.
 *
 * Therefore the constructor expands the time zone once into an immutable table of UTC-offset / DST periods
 * (UTC instants 1970-01-01 ... 2100-01-01). GetLocalTime() only reads the clock, runs a binary search over that
 * read-only table and does integer calendar arithmetic: no allocation, no locks, no exceptions, bounded
 * execution time. It may be called concurrently from any number of threads.
 *
 * The time zone and its rules are frozen at construction. Create a new instance to pick up a changed system
 * time zone or an updated tz database.
 */
class LocalClock final {
    public:
        /**
         * @brief Construct a new local clock for the system time zone.
         * @note libstdc++ derives the system zone from /etc/localtime (then /etc/timezone), $TZ is not evaluated, and
         *       it falls back to UTC if nothing matches. Make sure the target provides /etc/localtime.
         * @throws std::runtime_error If the system time zone cannot be acquired or expanded.
         * @throws std::bad_alloc If memory for the period table cannot be allocated.
         */
        LocalClock() : LocalClock{AcquireSystemZone()} {}

        /**
         * @brief Construct a new local clock for an explicit time zone, e.g. from configuration or for unit tests.
         * @param[in] zone Time zone to use. It is only accessed during construction.
         * @throws std::runtime_error If the time zone cannot be expanded.
         * @throws std::bad_alloc If memory for the period table cannot be allocated.
         */
        explicit LocalClock(const std::chrono::time_zone& zone) : m_periods{BuildPeriods(zone)} {}

        /* Use default destructor */
        ~LocalClock() noexcept = default;

        /* Make this class non-copyable */
        LocalClock(const LocalClock&) = delete;
        LocalClock& operator=(const LocalClock&) = delete;
        LocalClock(LocalClock&&) = delete;
        LocalClock& operator=(LocalClock&&) = delete;

        /**
         * @brief Get the local time in a real-time safe manner.
         *
         * Cost: one clock_gettime(CLOCK_REALTIME) (vDSO, if the clocksource allows it), a binary search over a few
         * hundred entries and integer arithmetic. Reentrant, takes no locks, never allocates, never throws.
         *
         * @param[out] nanoseconds Nanoseconds after the second [0, 999999999].
         * @param[out] second Seconds after the minute [0, 59].
         * @param[out] minute Minutes after the hour [0, 59].
         * @param[out] hour Hours since midnight [0, 23].
         * @param[out] mday Day of the month [1, 31].
         * @param[out] month Month of the year [1, 12].
         * @param[out] year Full year according to ISO 8601, e.g. 2026.
         * @param[out] wday Week days according to ISO 8601 [1 (Mon), 7 (Sun)].
         * @param[out] yday Days of the year [1, 366].
         * @param[out] isdst Daylight Saving Time flag. 1 if DST is active, 0 otherwise.
         */
        void GetLocalTime(
            std::int32_t* const nanoseconds,
            std::int32_t* const second,
            std::int32_t* const minute,
            std::int32_t* const hour,
            std::int32_t* const mday,
            std::int32_t* const month,
            std::int32_t* const year,
            std::int32_t* const wday,
            std::int32_t* const yday,
            std::uint8_t* const isdst) const noexcept {

            // check for null-pointers
            if ((nanoseconds == nullptr) || (second == nullptr) || (minute == nullptr) ||
                (hour == nullptr) || (mday == nullptr) || (month == nullptr) ||
                (year == nullptr) || (wday == nullptr) || (yday == nullptr) ||
                (isdst == nullptr)) {
                return;
            }
            namespace chr = std::chrono;

            // capture current UTC wall-clock time (Linux: clock_gettime(CLOCK_REALTIME), served by the vDSO)
            const chr::sys_time<chr::nanoseconds> now_utc{chr::time_point_cast<chr::nanoseconds>(chr::system_clock::now())};

            // convert to broken-down local time
            const Fields local{ToLocalFields(now_utc)};

            // assign outputs
            *nanoseconds = local.nanoseconds;
            *second      = local.second;
            *minute      = local.minute;
            *hour        = local.hour;
            *mday        = local.mday;
            *month       = local.month;
            *year        = local.year;
            *wday        = local.wday;
            *yday        = local.yday;
            *isdst       = local.isdst;
        }

    private:
        /* One period of constant UTC offset and DST state. It lasts from `begin` until the begin of the next period. */
        struct Period {
            std::chrono::sys_seconds begin;
            std::chrono::seconds offset;
            bool isdst;
        };

        /* Broken-down local time, value ranges see GetLocalTime(). */
        struct Fields {
            std::int32_t nanoseconds;
            std::int32_t second;
            std::int32_t minute;
            std::int32_t hour;
            std::int32_t mday;
            std::int32_t month;
            std::int32_t year;
            std::int32_t wday;
            std::int32_t yday;
            std::uint8_t isdst;
        };

        /* The table covers the UTC instants [1970-01-01, 2100-01-01). The last period is used for later instants. */
        static constexpr int kFirstYear{1970};
        static constexpr int kLastYear{2100};

        /* Acquire the system time zone. Constructor only, not real-time safe. */
        static const std::chrono::time_zone& AcquireSystemZone() {
            const std::chrono::time_zone* const zone{std::chrono::current_zone()};
            if (zone == nullptr) {
                throw std::runtime_error("Failed to acquire system time zone");
            }
            return *zone;
        }

        /* Expand the time zone into a table of periods. Constructor only, not real-time safe. */
        static std::vector<Period> BuildPeriods(const std::chrono::time_zone& zone) {
            namespace chr = std::chrono;

            const chr::sys_seconds table_end{chr::sys_days{chr::year{kLastYear} / chr::January / 1}};

            std::vector<Period> periods;
            chr::sys_seconds cursor{chr::sys_days{chr::year{kFirstYear} / chr::January / 1}};
            for (;;) {
                const chr::sys_info info{zone.get_info(cursor)};

                // the first period is extended to the beginning of time, so that every instant maps to a period
                const chr::sys_seconds begin{periods.empty() ? chr::sys_seconds::min() : cursor};
                // save != 0 matches tm_isdst, including zones with negative DST
                periods.push_back(Period{begin, info.offset, info.save != chr::minutes{0}});

                if (info.end >= table_end) {
                    break;
                }
                if (info.end <= cursor) {
                    throw std::runtime_error("Time zone database returned a non-advancing period");
                }
                cursor = info.end;   // end is exclusive, so the next period begins exactly here
            }
            return periods;
        }

        /* Convert a UTC instant to broken-down local time. Pure function of the immutable table. */
        Fields ToLocalFields(const std::chrono::sys_time<std::chrono::nanoseconds>& now_utc) const noexcept {
            namespace chr = std::chrono;

            // find the period containing now_utc, i.e. the last one starting at or before it.
            // The first period starts at sys_seconds::min(), so there is always a match.
            const chr::sys_seconds now_sec{chr::floor<chr::seconds>(now_utc)};
            const auto after{std::upper_bound(m_periods.cbegin(), m_periods.cend(), now_sec, [](const chr::sys_seconds t, const Period& p) noexcept { return t < p.begin; })};
            const Period& period{*std::prev(after)};

            // shift UTC time_point by local offset into local_time and floor to local midnight
            const chr::local_time<chr::nanoseconds> now_local{now_utc.time_since_epoch() + period.offset};
            const chr::local_days today_local{chr::floor<chr::days>(now_local)};

            // extract local time-of-day components
            const chr::hh_mm_ss<chr::nanoseconds> tod{now_local - today_local};

            // extract local calendar date components
            const chr::year_month_day ymd{today_local};
            const chr::weekday wd{today_local};
            const chr::local_days jan_first{ymd.year() / chr::January / 1};

            return Fields{
                static_cast<std::int32_t>(tod.subseconds().count()),
                static_cast<std::int32_t>(tod.seconds().count()),
                static_cast<std::int32_t>(tod.minutes().count()),
                static_cast<std::int32_t>(tod.hours().count()),
                static_cast<std::int32_t>(static_cast<unsigned int>(ymd.day())),
                static_cast<std::int32_t>(static_cast<unsigned int>(ymd.month())),
                static_cast<std::int32_t>(static_cast<int>(ymd.year())),
                static_cast<std::int32_t>(wd.iso_encoding()),
                static_cast<std::int32_t>((today_local - jan_first).count()) + 1,
                static_cast<std::uint8_t>(period.isdst ? 1U : 0U)
            };
        }

        const std::vector<Period> m_periods;   // Immutable after construction, read concurrently without synchronization.
};


} /* namespace: gt::driver::details */
