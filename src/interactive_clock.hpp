#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <string>

class InteractiveStepClock {
    using Clock = std::chrono::steady_clock;
    Clock::time_point last = Clock::now();
    double remainder = 0;
    double speed;
public:
    explicit InteractiveStepClock(double speed = 1.0) : speed(speed) {}
    static constexpr int stepsPerSecond = 60;
    static constexpr double step = 1.0 / stepsPerSecond;
    void resume() { last = Clock::now(); }

    int steps(bool singleStep, bool active) {
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - last).count();
        last = now;
        if (singleStep) return 1;
        if (!active) {
            remainder = 0;
            return 0;
        }
        remainder += std::min(elapsed, .1) * speed;
        const int count = static_cast<int>(remainder / step);
        remainder -= count * step;
        return count;
    }
};

// Expirations are collected before dispatch. A handler can safely rearm its own name.
class InteractiveTimers {
    std::map<std::string, double> remaining;
public:
    void after(const std::string& name, double ms) { remaining[name] = ms; }
    void cancel(const std::string& name) { remaining.erase(name); }
    const auto& pending() const { return remaining; }

    std::set<std::string> advance(float seconds) {
        std::set<std::string> due;
        for (auto it = remaining.begin(); it != remaining.end();) {
            it->second -= seconds * 1000.0;
            if (it->second > 0) ++it;
            else {
                due.insert(it->first);
                it = remaining.erase(it);
            }
        }
        return due;
    }
};
