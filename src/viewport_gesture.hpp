#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <SDL3/SDL_touch.h>


// Track a whole contact sequence so lifting one finger after a pinch cannot
// turn the remaining contact into a tap or an orbit.
class ViewportGesture {
public:
#ifdef __ANDROID__
    static constexpr bool hasSampleBoundary = true;
#else
    static constexpr bool hasSampleBoundary = false;
#endif
    using Contact = std::pair<SDL_TouchID, SDL_FingerID>;
    struct Point { float x, y; };
    struct Motion {
        Point from, to;
        float scale;
        bool orbit;
    };

    bool empty() const { return points.empty(); }
    bool tapPending() const { return tap; }
    bool captured() const { return capture; }

    void down(Contact id, Point point, bool inViewport, bool allowTap = true) {
        if (empty()) {
            capture = inViewport;
            origin = point;
            tap = allowTap;
            multiple = false;
        } else {
            multiple = true;
            tap = false;
        }
        points[id] = point;
        resetPair();
    }

    std::optional<Motion> move(Contact id, Point point, float tapSlop, Uint64 now) {
        auto it = points.find(id);
        if (it == points.end()) return {};
        const auto previous = std::exchange(it->second, point);
        if (!capture) return {};
        if (!multiple) {
            if (std::hypot(point.x - origin.x, point.y - origin.y) > tapSlop) tap = false;
            return Motion{previous, point, 1, true};
        }
        if (points.size() != 2) return {};
        if (!changed) firstChange = now;
        changed |= it == points.begin() ? 1 : 2;
        return !hasSampleBoundary && changed == 3 ? flushPair(now) : std::nullopt;
    }

    // SDL reports fingers separately. Apply a complete pair together. If one finger
    // stays still, wait briefly for its partner before applying the lone update.
    static constexpr int pairWaitMs = 16;
    bool pendingPair() const { return !hasSampleBoundary && changed != 0; }

    std::optional<Motion> flushPair(Uint64 now, bool sampleComplete = false) {
        if (!changed) return {};
        if (!sampleComplete && (hasSampleBoundary || (changed != 3 && now - firstChange < pairWaitMs))) return {};
        changed = 0;
        const Point a = points.begin()->second, b = points.rbegin()->second;
        const Point center = midpoint(a, b);
        const float span = distance(a, b);
        // Allow both fingertips to drift during translation. Only the part
        // of a stretch beyond that tolerance is applied, so zoom starts smoothly.
        const float next = std::clamp(filteredSpan, std::max(1.f, span - spanSlop), span + spanSlop);
        const float scale = next / filteredSpan;
        filteredSpan = next;
        const auto previous = std::exchange(lastCenter, center);
        if (scale == 1 && previous.x == center.x && previous.y == center.y) return {};
        return Motion{previous, center, scale, false};
    }

    bool up(Contact id) {
        if (!points.erase(id)) return false;
        resetPair();
        const bool picked = capture && tap;
        if (empty()) capture = false;
        return picked;
    }

private:
    static Point midpoint(Point a, Point b) { return {(a.x+b.x)*.5f, (a.y+b.y)*.5f}; }
    std::map<Contact, Point> points;
    static float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }
    void resetPair() {
        changed = 0;
        if (points.size() != 2) return;
        const Point a = points.begin()->second, b = points.rbegin()->second;
        lastCenter = midpoint(a, b);
        filteredSpan = std::max(1.f, distance(a, b));
        spanSlop = std::clamp(filteredSpan * .10f, 10.f, 24.f);
    }

    unsigned changed = 0;
    Uint64 firstChange = 0;
    float filteredSpan = 1, spanSlop = 10;
    Point lastCenter{}, origin{};
    bool capture = false, tap = false, multiple = false;
};
