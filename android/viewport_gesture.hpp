#pragma once

#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <SDL3/SDL_touch.h>

// Track a whole contact sequence so lifting one finger after a pinch cannot
// turn the remaining contact into a tap or an orbit.
class ViewportGesture {
public:
    using Contact = std::pair<SDL_TouchID, SDL_FingerID>;
    struct Point { float x, y; };
    struct Motion {
        Point from, to;
        float scale;
        bool orbit;
    };

    bool empty() const { return points.empty(); }
    bool captured() const { return capture; }

    void down(Contact id, Point point, bool inViewport) {
        if (empty()) {
            capture = inViewport;
            origin = point;
            tap = true;
            multiple = false;
        } else {
            multiple = true;
            tap = false;
        }
        points[id] = point;
    }

    std::optional<Motion> move(Contact id, Point point, float tapSlop) {
        auto it = points.find(id);
        if (it == points.end()) return {};
        const auto previous = std::exchange(it->second, point);
        if (!capture) return {};
        if (!multiple) {
            if (std::hypot(point.x - origin.x, point.y - origin.y) > tapSlop) tap = false;
            return Motion{previous, point, 1, true};
        }
        if (points.size() != 2) return {};
        const auto other = (it == points.begin() ? points.rbegin()->second : points.begin()->second);
        const float before = std::hypot(previous.x - other.x, previous.y - other.y);
        const float after = std::hypot(point.x - other.x, point.y - other.y);
        return Motion{midpoint(previous, other), midpoint(point, other),
                      before >= 1 && after >= 1 ? after / before : 1, false};
    }

    bool up(Contact id) {
        if (!points.erase(id)) return false;
        const bool picked = capture && tap;
        if (empty()) capture = false;
        return picked;
    }

private:
    static Point midpoint(Point a, Point b) { return {(a.x+b.x)*.5f, (a.y+b.y)*.5f}; }
    std::map<Contact, Point> points;
    Point origin{};
    bool capture = false, tap = false, multiple = false;
};
