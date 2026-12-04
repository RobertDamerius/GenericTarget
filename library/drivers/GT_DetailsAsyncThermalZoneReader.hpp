#pragma once


#if defined(GENERIC_TARGET_IMPLEMENTATION) || defined(__linux__)
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/types.h>
#include <unistd.h>

#include <GT_DetailsCompat.hpp>


namespace gt::driver::details {


/**
 * @brief This class reads the temperatures of the thermal zones asynchronously in a separate thread.
 *
 * The worker thread polls <thermalRoot>/thermal_zone<N>/temp with a constant interval and publishes the values in
 * lock-free atomics, so GetLatestData() never blocks and may be called from any number of real-time threads.
 *
 * The worker sleeps in a condition_variable_any wait that is bound to the stop token of its std::jthread. The
 * destructor therefore wakes it up immediately, no matter how long the polling interval is.
 */
class AsyncThermalZoneReader final {
    public:
        /**
         * @brief Construct an asynchronous thermal zone reader.
         * @param[in] maxNumThermalZones The maximum number of thermal zones to read.
         * @param[in] pollingInterval The interval in seconds at which to poll the thermal zones.
         * @param[in] thermalRoot Directory that contains the thermal_zone<N> directories. Only unit tests need to change it.
         */
        AsyncThermalZoneReader(const std::uint32_t maxNumThermalZones, const double pollingInterval, std::string thermalRoot = "/sys/class/thermal") : m_temperatures(maxNumThermalZones), m_thermalRoot{std::move(thermalRoot)} {
            for (auto& temperature : m_temperatures) {
                temperature.store(std::numeric_limits<double>::quiet_NaN(), std::memory_order_release);
            }
            constexpr double minInterval{0.01};
            constexpr double maxInterval{10.0};
            const double finalInterval = std::isfinite(pollingInterval) ? std::clamp(pollingInterval, minInterval, maxInterval) : minInterval;
            const auto interval = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(finalInterval));
            m_readThread = std::jthread{[this, interval](const std::stop_token stopToken) { ReadThread(stopToken, interval); }};

            #if defined(GENERIC_TARGET_IMPLEMENTATION)
            try {
                gt::RuntimeEnvironment::PinToBackgroundPool(m_readThread.native_handle());
                const sched_param param{};
                const int errorCode = ::pthread_setschedparam(m_readThread.native_handle(), SCHED_OTHER, &param);
                if (errorCode != 0) {
                    std::string msg = std::format(
                        "Failed to set scheduling policy SCHED_OTHER for background thread of AsyncThermalZoneReader with error code {}",
                        errorCode
                    );
                    #if defined(DEBUG)
                    GENERIC_TARGET_PRINT_ERROR("{}\n", msg);
                    #else
                    throw std::runtime_error(msg);
                    #endif
                }
            } catch (...) {
                m_readThread.request_stop();
                if (m_readThread.joinable()) {
                    m_readThread.join();
                }
                throw;
            }
            #endif
        }

        /**
         * @brief Destroy the asynchronous thermal zone reader.
         * @note The worker thread is woken up immediately. Only a sysfs read that is just in progress can delay the return.
         */
        ~AsyncThermalZoneReader() {
            m_readThread.request_stop();
            if (m_readThread.joinable()) {
                m_readThread.join();
            }
        }

        /* Make this class non-copyable */
        AsyncThermalZoneReader(const AsyncThermalZoneReader&) = delete;
        AsyncThermalZoneReader& operator=(const AsyncThermalZoneReader&) = delete;
        AsyncThermalZoneReader(AsyncThermalZoneReader&&) = delete;
        AsyncThermalZoneReader& operator=(AsyncThermalZoneReader&&) = delete;

        /**
         * @brief Get the latest temperatures of the thermal zones.
         * @param[out] temperatures Pointer to an array where the latest read temperatures will be stored.
         * @param[in] numZones The number of thermal zones to read.
         */
        void GetLatestData(double* temperatures, const std::uint32_t numZones) const noexcept {
            if (temperatures == nullptr) {
                return;
            }
            for (std::uint32_t i{0U}; i < numZones; ++i) {
                if (i < m_temperatures.size()) {
                    temperatures[i] = m_temperatures[i].load(std::memory_order_acquire);
                } else {
                    temperatures[i] = std::numeric_limits<double>::quiet_NaN();
                }
            }
        }

    private:
        static_assert(std::atomic<double>::is_always_lock_free, "std::atomic<double> must always be lock-free");

        std::vector<std::atomic<double>> m_temperatures;   // The latest read temperatures of the thermal zones.
        const std::string m_thermalRoot;                   // Directory that contains the thermal_zone<N> directories.
        std::jthread m_readThread;                         // Thread that reads the thermal zones. Keep it the last member: it is stopped and joined first when the object is destroyed.

        /**
         * @brief Read the temperature from an open thermal zone file.
         * @param[in] file File descriptor of the temp file, or -1 if the zone is not available.
         * @return The temperature in degree Celsius, or NaN if it could not be read.
         */
        static double ReadTemperature(const int file) noexcept {
            constexpr double kToDegree{0.001};
            constexpr double kInvalid{std::numeric_limits<double>::quiet_NaN()};
            if (file < 0) {
                return kInvalid;
            }
            char buffer[32U];
            ::ssize_t length{};
            do {
                // Always read from offset 0: sysfs generates the value anew then, so the file can stay open.
                length = ::pread(file, buffer, sizeof(buffer), 0);
            } while ((length < 0) && (errno == EINTR));
            if (length <= 0) {
                return kInvalid;
            }
            std::int32_t milliDegree{0};
            const std::from_chars_result result{std::from_chars(buffer, buffer + length, milliDegree)};
            return (result.ec == std::errc{}) ? (static_cast<double>(milliDegree) * kToDegree) : kInvalid;
        }

        /**
         * @brief The thread function that reads the thermal zones and updates the latest read temperatures.
         * @param[in] stopToken Stop token of the worker thread, a stop request ends the thread immediately.
         * @param[in] interval The interval at which to poll the thermal zones.
         */
        void ReadThread(const std::stop_token stopToken, const std::chrono::steady_clock::duration interval) {
            // open the temperature file of every zone, this thread owns the descriptors (-1: zone not available)
            std::vector<int> files(m_temperatures.size(), -1);
            for (std::size_t i{0U}; i < files.size(); ++i) {
                const std::string path{m_thermalRoot + "/thermal_zone" + std::to_string(i) + "/temp"};
                files[i] = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
            }

            // The mutex only exists because a condition variable needs one. Nobody else locks it, it is never contended.
            std::mutex waitMutex;
            std::condition_variable_any wakeUp;
            std::unique_lock<std::mutex> waitLock{waitMutex};

            auto nextPoll = std::chrono::steady_clock::now();
            while (!stopToken.stop_requested()) {
                // a stop request is also honoured between two zones, so a slow sensor delays it by one read at most
                for (std::size_t i{0U}; (i < files.size()) && !stopToken.stop_requested(); ++i) {
                    m_temperatures[i].store(ReadTemperature(files[i]), std::memory_order_release);
                }

                // Advance the deadline instead of sleeping a fixed time after the reads: the polling period stays constant.
                // If the reads took longer than the interval, skip the missed polls instead of catching up in a burst.
                nextPoll += interval;
                const auto now = std::chrono::steady_clock::now();
                if (nextPoll <= now) {
                    nextPoll = now + interval;
                }

                // Sleep until the next poll. A stop request wakes this wait up immediately, then the loop ends.
                wakeUp.wait_until(waitLock, stopToken, nextPoll, [] { return false; });
            }

            for (const int file : files) {
                if (file >= 0) {
                    ::close(file);
                }
            }
        }
};


} /* namespace: gt::driver::details */


#endif /* defined(GENERIC_TARGET_IMPLEMENTATION) || defined(__linux__) */
