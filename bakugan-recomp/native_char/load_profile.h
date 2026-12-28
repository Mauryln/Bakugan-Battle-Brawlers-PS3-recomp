#pragma once
#include <chrono>
#include <cstdio>

namespace bakugan::native_char {
struct LoadProfile {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    double elapsed() const {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }
    void mark(const char *phase) {
        const auto now = Clock::now();
        if (enabled)
            std::fprintf(stderr, "TIME %s %.4f\n", phase,
                         std::chrono::duration<double, std::milli>(now - start).count());
        start = Clock::now();
    }
    static inline thread_local bool enabled = false;
};
}
