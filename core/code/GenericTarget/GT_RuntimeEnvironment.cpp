#include <GenericTarget/GT_RuntimeEnvironment.hpp>
#include <GenericTarget/GT_Common.hpp>
#include <limits>
#include <stdexcept>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <format>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <execinfo.h>
#include <sched.h>
#include <SimulinkCodeGeneration/SimulinkInterface.hpp>


using namespace gt;


namespace {
void PinToPool(const ::pthread_t thread, const std::span<const std::int32_t> pool, const std::uint32_t slot) {
    if (pool.empty()){
        return;
    }
    const std::int32_t cpu = pool[slot % pool.size()];
    if ((cpu < 0) || (cpu >= CPU_SETSIZE)) {
        throw std::invalid_argument(std::format("Invalid CPU number {}", cpu));
    }
    ::cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(static_cast<std::size_t>(cpu), &set);
    const int errorCode = ::pthread_setaffinity_np(thread, sizeof(set), &set);
    if (errorCode != 0) {
        throw std::runtime_error(std::format("Failed to set thread affinity for CPU {} with error {}", cpu, errorCode));
    }
}
}


std::unique_ptr<App> RuntimeEnvironment::s_app{nullptr};


Semaphore& RuntimeEnvironment::GetTerminationSemaphore() {
    static Semaphore instance;
    return instance;
}

void RuntimeEnvironment::RequestStop() noexcept {
    GetTerminationSemaphore().Post();
}

void RuntimeEnvironment::PinToRealtimePool(const ::pthread_t thread) {
    static std::atomic<std::uint32_t> slotCounter{0};
    PinToPool(thread, SimulinkInterface::realtimeCpuPool, slotCounter.fetch_add(1, std::memory_order_relaxed));
}

void RuntimeEnvironment::PinToBackgroundPool(const ::pthread_t thread) {
    static std::atomic<std::uint32_t> slotCounter{0};
    PinToPool(thread, SimulinkInterface::backgroundCpuPool, slotCounter.fetch_add(1, std::memory_order_relaxed));
}

double RuntimeEnvironment::GetModelExecutionTime() noexcept {
    if (s_app == nullptr) {
        constexpr double kFallbackValue{0.0};
        return kFallbackValue;
    }
    return s_app->GetModelExecutionTime();
}

std::uint64_t RuntimeEnvironment::GetNumCPUOverloads() noexcept {
    if (s_app == nullptr) {
        constexpr std::uint64_t kFallbackValue{0U};
        return kFallbackValue;
    }
    return s_app->GetNumCPUOverloads();
}

std::uint64_t RuntimeEnvironment::GetNumLostTicks() noexcept {
    if (s_app == nullptr) {
        constexpr std::uint64_t kFallbackValue{0U};
        return kFallbackValue;
    }
    return s_app->GetNumLostTicks();
}

double RuntimeEnvironment::GetTaskExecutionTime(const std::int32_t taskID) noexcept {
    if (s_app == nullptr) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return s_app->GetTaskExecutionTime(taskID);
}

std::uint64_t RuntimeEnvironment::GetNumTaskOverloads(const std::int32_t taskID) noexcept {
    if (s_app == nullptr) {
        constexpr std::uint64_t kFallbackValue{0U};
        return kFallbackValue;
    }
    return s_app->GetNumTaskOverloads(taskID);
}

std::span<const std::string> RuntimeEnvironment::GetAppArguments() noexcept {
    if (s_app == nullptr) {
        return {};
    }
    return s_app->args;
}

int RuntimeEnvironment::Main(int argc, char** argv) {
    // real-time environment setup
    if (!SetupMemoryLocking()) {
        return exit_code::MemoryLockFailed;
    }
    if (!SetupSemaphore()) {
        return exit_code::SemaphoreInitFailed;
    }
    if (!SetupSignalHandlers()) {
        return exit_code::SignalHandlerFailed;
    }

    // ensure that the main thread is a non-realtime background thread
    try {
        PinToBackgroundPool(::pthread_self());
    } catch (const std::exception& e) {
        GENERIC_TARGET_PRINT_ERROR("{}", e.what());
        return exit_code::SchedParamFailed;
    }
    const sched_param param{};
    const int errorCode = ::pthread_setschedparam(::pthread_self(), SCHED_OTHER, &param);
    if (errorCode != 0) {
        GENERIC_TARGET_PRINT_ERROR("Failed to set scheduling policy SCHED_OTHER for main thread with error code {}", errorCode);
        return exit_code::SchedParamFailed;
    }

    // set file mode creation mask globally
    constexpr int kMaskUnrestricted{0000};
    static_cast<void>(::umask(kMaskUnrestricted));

    // start real-time application
    PrintHeader();
    try {
        s_app = std::make_unique<App>(argc, argv);
        s_app->Execute();
    } catch (const std::exception&) {
        if (s_app) {
            s_app->Shutdown();
            s_app.reset();
        }
        PrintFooter();
        return exit_code::AppStartupFailed;
    }

    // wait on termination signal
    GetTerminationSemaphore().Wait();
    GENERIC_TARGET_PRINT_INFO("The application is interrupted by a stop request.\n");

    // terminate real-time application
    s_app->Shutdown();
    s_app.reset();
    PrintFooter();
    return exit_code::Success;
}

bool RuntimeEnvironment::SetupMemoryLocking() {
    struct ::rlimit memoryLockLimit{};
    if (::getrlimit(RLIMIT_MEMLOCK, &memoryLockLimit) == -1) {
        GENERIC_TARGET_PRINT_ERROR("Failed to check RLIMIT_MEMLOCK: {}\n", std::strerror(errno));
        #if !defined(DEBUG)
        return false;
        #endif
    } else if ((memoryLockLimit.rlim_cur != RLIM_INFINITY) || (memoryLockLimit.rlim_max != RLIM_INFINITY)) {
        memoryLockLimit.rlim_cur = RLIM_INFINITY;
        memoryLockLimit.rlim_max = RLIM_INFINITY;
        if (::setrlimit(RLIMIT_MEMLOCK, &memoryLockLimit) == -1) {
            GENERIC_TARGET_PRINT_ERROR("Failed to raise RLIMIT_MEMLOCK to unlimited: {}\n", std::strerror(errno));
            #if !defined(DEBUG)
            return false;
            #endif
        }
    }

    if (::mlockall(MCL_CURRENT | MCL_FUTURE) == -1) { // lock memory pages to prevent swapping
        GENERIC_TARGET_PRINT_ERROR("Failed to setup memory locking: {}\n", std::strerror(errno));
        #if !defined(DEBUG)
        return false;
        #endif
    }
    return true;
}

bool RuntimeEnvironment::SetupSignalHandlers() {
    // preoload backtrace
    std::array<void*, 1U> dummy{};
    static_cast<void>(::backtrace(dummy.data(), static_cast<int>(dummy.size())));

    // crash handler
    struct ::sigaction action{};
    action.sa_handler = CrashHandler;
    if (::sigemptyset(&action.sa_mask) == -1) {
        GENERIC_TARGET_PRINT_ERROR("Failed to initialize signal set: {}\n", std::strerror(errno));
        return false;
    }
    action.sa_flags = SA_RESETHAND;
    constexpr int signals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE};
    for (int sig : signals) {
        if (::sigaction(sig, &action, nullptr) == -1) {
            GENERIC_TARGET_PRINT_ERROR("Failed to register crash handler for signal {}: {}\n", sig, std::strerror(errno));
            return false;
        }
    }

    // interrupt/termination handler
    struct ::sigaction actionIntTerm{};
    actionIntTerm.sa_handler = SignalHandler;
    if (::sigemptyset(&actionIntTerm.sa_mask) == -1) {
        GENERIC_TARGET_PRINT_ERROR("Failed to initialize signal set: {}\n", std::strerror(errno));
        return false;
    }
    if ((::sigaction(SIGINT, &actionIntTerm, nullptr) == -1) || (::sigaction(SIGTERM, &actionIntTerm, nullptr) == -1)) {
        GENERIC_TARGET_PRINT_ERROR("Failed to register SIGINT/SIGTERM handlers: {}\n", std::strerror(errno));
        return false;
    }
    return true;
}

bool RuntimeEnvironment::SetupSemaphore() {
    try {
        static_cast<void>(GetTerminationSemaphore());
    } catch (const std::exception& e) {
        GENERIC_TARGET_PRINT_ERROR("Failed to setup termination semaphore: {}\n", e.what());
        return false;
    }
    return true;
}

void RuntimeEnvironment::SignalHandler(const int signum) noexcept {
    RuntimeEnvironment::RequestStop();
    static_cast<void>(signum);
}

void RuntimeEnvironment::CrashHandler(const int signal) noexcept {
    constexpr std::string_view banner{"\n==========================================================================\n"};
    constexpr std::string_view vline{"\n==========================================================================\n\n"};
    constexpr std::string_view prefix{"CRASH DETECTED: "};
    std::string_view sigName{"UNKNOWN"};
    switch (signal) {
        case SIGSEGV:
            sigName = "SIGSEGV (Segmentation fault)";
            break;
        case SIGABRT:
            sigName = "SIGABRT (Aborted)";
            break;
        case SIGBUS:
            sigName = "SIGBUS (Bus error)";
            break;
        case SIGILL:
            sigName = "SIGILL (Illegal instruction)";
            break;
        case SIGFPE:
            sigName = "SIGFPE (Floating-point exception)";
            break;
        default:
            break;
    }
    ::ssize_t discarded;
    discarded = ::write(STDERR_FILENO, banner.data(), banner.size());
    discarded = ::write(STDERR_FILENO, prefix.data(), prefix.size());
    discarded = ::write(STDERR_FILENO, sigName.data(), sigName.size());
    discarded = ::write(STDERR_FILENO, vline.data(), vline.size());

    // Best-effort diagnostics only: preloading the unwinder does not make these calls
    // async-signal-safe. They may deadlock or fail in a corrupted process; use core dumps
    // for reliable post-mortem stack unwinding.
    constexpr int kBacktraceSize{64};
    void* frames[kBacktraceSize];
    const int frameCount = ::backtrace(frames, kBacktraceSize);
    if (frameCount > 0) {
        ::backtrace_symbols_fd(frames, frameCount, STDERR_FILENO);
    }
    discarded = ::write(STDERR_FILENO, banner.data(), banner.size());
    static_cast<void>(discarded);
    ::_Exit(128 + signal);
}

void RuntimeEnvironment::PrintHeader() {
    const std::chrono::system_clock::time_point utc_time = std::chrono::system_clock::now();
    GENERIC_TARGET_PRINT_RAW("==========================================================================\n[{:%Y-%m-%d %H:%M:%S} UTC] >>> TARGET START (PID: {})\n==========================================================================\n\n", utc_time, ::getpid());
}

void RuntimeEnvironment::PrintFooter() {
    const std::chrono::system_clock::time_point utc_time = std::chrono::system_clock::now();
    GENERIC_TARGET_PRINT_RAW("--------------------------------------------------------------------------\n[{:%Y-%m-%d %H:%M:%S} UTC] <<< TARGET STOP (PID: {})\n==========================================================================\n", utc_time, ::getpid());
}
