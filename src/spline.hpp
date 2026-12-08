#pragma once
#include "scene.hpp"

using SplinePoint = std::array<float, 3>;
// Direct empty children, in scene order, are the editable control points.
bool isSplinePoint(const Scene &scene, int node);
std::vector<SplinePoint> splinePath(const Scene &scene, int spline, const std::vector<Matrix> &world);

struct SplineBake {
    AnimationClip clip;
    std::vector<Matrix> previewOffsets;
};
SplineBake sampleSplineBake(const Scene &scene, int spline, int target, RenderRange range, bool location,
                            bool rotation);
