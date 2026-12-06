#pragma once

#include <bitgui/timeline.hpp>
#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using bitgui::TimelineScale;
using bitgui::TimelineView;
using bitgui::timelineHeight;
using bitgui::keyTrackHeight;
using bitgui::frameRulerOffset;
using bitgui::playheadSnapPixels;
using bitgui::keyTrackRowAt;
using bitgui::timelineStackHeight;
using bitgui::keyTrackBottom;
using bitgui::keyTrackCenter;
using bitgui::createTimelineMoveCursor;
using bitgui::timelineInset;
using bitgui::frameRulerHeight;

using KeySelection = std::set<std::pair<int, int>>;

struct MaterialKeySelection {
    std::string material;
    int frame, row;
};

enum class TimelineKeyKind { pose, material, cameraCut };

struct KeyDrag {
    int node, frame, mouseX;
    TimelineKeyKind kind = TimelineKeyKind::pose;
    std::string material;
    int offset = 0;
    bool moved = false, valid = true;
    std::optional<int> snap;
};

inline int renderMarkerX(const TimelineScale& scale, const RenderRange& range, bool end) {
    return bitgui::renderMarkerX(scale, range.first, range.last, end);
}
void drawTimeline(const TimelineScale& scale, int width, int bar, int start,
                  bool playing, bitgui::Canvas& canvas,
                  const RenderRange& range, const std::map<int, std::string>& cuts,
                  const std::optional<KeyDrag>& drag, bool movie);
void drawKeyTracks(const Scene& scene, bitgui::Canvas& canvas, const std::vector<int>& tracks,
                   const std::vector<std::string>& materialRows, const KeySelection& selection, const std::optional<KeyDrag>& drag,
                   const std::optional<MaterialKeySelection>& materialSelection, int width, int bar, const TimelineScale& scale, int scroll, int active, bool poseMode);
bool canMovePoseKeys(const Scene& scene, const KeySelection& keys, int offset, int last);
bool updateTimelineKeyDrag(KeyDrag& drag, int x, const TimelineScale& scale, int bar,
                           const Scene& scene, const std::vector<int>& tracks,
                           const std::vector<std::string>& materialRows, int trackScroll,
                           const KeySelection& selectedKeys);

enum class StripSource { pose, material, placed, skin };
struct TimelineStrip {
    StripSource source;
    int index;
    std::string name;
    int first, last;
    std::string target;
    std::string label() const { return target.empty() ? name : name+" / "+target; }
};
std::vector<TimelineStrip> timelineStrips(const Scene& scene);
