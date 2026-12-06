#include "viewport_camera.hpp"
#include "skin.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
using Point = std::array<float, 3>;

Point transformPoint(const Matrix& matrix, const Point& point) {
    Point output{};
    for (int row = 0; row < 3; ++row) {
        output[row] = matrix[12 + row];
        for (int col = 0; col < 3; ++col)
            output[row] += matrix[col * 4 + row] * point[col];
    }
    return output;
}

Matrix translation(const Point& point) {
    Matrix result = identityMatrix;
    std::copy(point.begin(), point.end(), result.begin() + 12);
    return result;
}

struct Bounds {
    static constexpr float limit = std::numeric_limits<float>::infinity();
    Point low{limit, limit, limit};
    Point high{-limit, -limit, -limit};

    void add(const Point& point) {
        for (int i = 0; i < 3; ++i) {
            low[i] = std::min(low[i], point[i]);
            high[i] = std::max(high[i], point[i]);
        }
    }

    bool valid() const { return low[0] <= high[0]; }

    Point center() const {
        return {(low[0] + high[0]) * 0.5f, (low[1] + high[1]) * 0.5f,
                (low[2] + high[2]) * 0.5f};
    }

    float radius(const Point& center) const {
        Point extent;
        for (int i = 0; i < 3; ++i)
            extent[i] = std::max(std::abs(low[i] - center[i]), std::abs(high[i] - center[i]));
        return std::max(0.0001f, std::hypot(extent[0], extent[1], extent[2]));
    }
};

template<class Visit>
void visitMeshVertices(const Scene& scene, size_t node, const std::vector<Matrix>& world, int frame, Visit visit) {
    const auto& object = scene.objects[node];
    std::vector<Matrix> palette;
    if (object.skin) {
        palette = skinPalette(object, frame, scene.fps);
        applySkinControls(scene, node, world, palette);
    }
    for (const auto& batch : object.batches) {
        if (object.skin) {
            auto vertices = batch.vertices;
            deformSkin(*object.skin, palette, vertices);
            for (const auto& vertex : vertices) visit(vertex.position);
        } else {
            for (const auto& vertex : batch.vertices) visit(vertex.position);
        }
    }
}

Camera navigationBase(const Scene& scene, int frame, const std::vector<Matrix>* poses = nullptr) {
    const int node = scene.inspectionCameraNode();
    if (node < 0) return scene.cameras[frame];
    const Matrix world = poses ? poses->at(node) : scene.worldPoses(frame).at(node);
    return {inverseAffine(world), scene.objects[node].projectionAt(frame)};
}

Camera applyNavigation(Camera camera, const Navigation& nav, float aspectRatio);

void adjustClip(Matrix& projection, float distance, float radius, bool ortho) {
    const float near = std::max(0.000001f, std::min(distance, radius) * 0.001f);
    const float far = std::max(distance + 100 * radius, 100 * near);
    projection[10] = ortho ? -2 / (far - near) : -(far + near) / (far - near);
    projection[14] = ortho ? -(far + near) / (far - near) : -2 * far * near / (far - near);
}
}

bool focusView(const Scene& scene, int frame, int node, bool frameTarget, Navigation& nav,
               bool includeChildren, const Point* localPivot, bool preserveScale,
               const std::vector<std::pair<int, bool>>* selection, float aspect) {
    const auto world = scene.worldPoses(frame);
    Bounds local, bounds;
    std::vector<bool> inBranch(scene.objects.size()), inSelection(scene.objects.size());
    Point centroid{};
    if (selection) {
        for (const auto& [index, group] : *selection) {
            inSelection[index] = true;
            inBranch[index] = group;
            for (int axis = 0; axis < 3; ++axis)
                centroid[axis] += world[index][12 + axis] / static_cast<float>(selection->size());
        }
    }
    const bool ownGeometry = node >= 0 && !includeChildren && !scene.objects[node].batches.empty();
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const auto& object = scene.objects[i];
        const bool selected = static_cast<int>(i) == node;
        if (selection) {
            inBranch[i] = inBranch[i] || (object.parent >= 0 && inBranch[object.parent]);
            if (!inSelection[i] && !inBranch[i]) continue;
        } else {
            inBranch[i] = selected || (object.parent >= 0 && inBranch[object.parent]);
            if (node >= 0 && !(ownGeometry ? selected : inBranch[i])) continue;
        }
        visitMeshVertices(scene, i, world, frame, [&](const float* position) {
            const Point point{position[0], position[1], position[2]};
            bounds.add(transformPoint(world[i], point));
            if (selected) local.add(point);
        });
    }
    if (selection)
        for (const auto& entry : *selection) bounds.add(transformPoint(world[entry.first], Point{}));
    if (!bounds.valid() && node >= 0 &&
        (scene.objects[node].isCamera() || scene.objects[node].light)) {
        bounds.add(transformPoint(world[node], {-.2f, -.2f, -.4f}));
        bounds.add(transformPoint(world[node], {.2f, .2f, .2f}));
    }
    if (!bounds.valid()) return false;

    ViewFocus target{};
    target.framed = frameTarget;
    if (node < 0) {
        target.point = selection ? centroid : bounds.center();
        target.radius = bounds.radius(target.point);
    } else {
        target.node = scene.objects[node].name;
        target.point = transformPoint(world[node], localPivot ? *localPivot :
                                      local.valid() ? local.center() : Point{});
        target.radius = bounds.radius(target.point);
    }
    const auto apparentScale = [&](const Camera& camera) {
        const auto eye = transformPoint(camera.view, target.point);
        const auto& p = camera.projection;
        const float w = p[3] * eye[0] + p[7] * eye[1] + p[11] * eye[2] + p[15];
        return w > 0 ? std::abs(p[5]) / w : 0.0f;
    };
    const float oldScale = frameTarget && preserveScale ?
        apparentScale(applyNavigation(navigationBase(scene, frame), nav, aspect > 0 ? float(scene.width)/scene.height/aspect : 1)) : 0;
    nav.focus = target;
    if (frameTarget) {
        nav.x = nav.y = 0;
        nav.zoom = 1;
        if (oldScale > 0 && std::isfinite(oldScale)) {
            const float framedScale = apparentScale(applyNavigation(navigationBase(scene, frame), nav, aspect > 0 ? float(scene.width)/scene.height/aspect : 1));
            if (framedScale > 0 && std::isfinite(framedScale))
                nav.zoom = std::clamp(oldScale / framedScale, minPreviewZoom, maxPreviewZoom);
        }
    }
    return true;
}

bool frameSceneExtents(const Scene& scene, int frame, Navigation& nav,
                       int width, int height, int bottomInset) {
    if (width <= 0 || height <= bottomInset) return false;
    const float aspect = static_cast<float>(width) / height;
    const auto world = scene.worldPoses(frame);
    std::vector<Point> points;
    Bounds worldBounds;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        visitMeshVertices(scene, i, world, frame, [&](const float* position) {
            const auto point = transformPoint(world[i], {position[0], position[1], position[2]});
            worldBounds.add(point);
            points.push_back(point);
        });
    }
    if (!worldBounds.valid()) return false;
    auto next = nav;
    const auto pivot = worldBounds.center();
    next.focus = ViewFocus{"", pivot, worldBounds.radius(pivot), true};
    next.x = next.y = 0;

    // Project the evaluated vertices using the same camera as the viewport.
    // A trial zoom fits when both screen spans fit inside the padded area.
    constexpr float padding = .94f;
    const float usableHeight = 1.0f - static_cast<float>(bottomInset) / height;
    const Camera base = navigationBase(scene, frame);
    auto projectBounds = [&](float zoom, Bounds& bounds) {
        next.zoom = zoom;
        const auto camera = applyNavigation(base, next, float(scene.width)/scene.height/aspect);
        const auto clip = compose(camera.projection, camera.view);
        const bool perspective = camera.projection[15] != 1;
        const float minimumW = perspective ? std::max(.000001f, next.focus->radius * .001f) : 0;
        for (const auto& point : points) {
            const float w = clip[3] * point[0] + clip[7] * point[1] + clip[11] * point[2] + clip[15];
            if (w <= minimumW) return false;
            auto projected = transformPoint(clip, point);
            bounds.add({projected[0] / w, projected[1] / w, 0});
            if (bounds.high[0] - bounds.low[0] > 2 * padding ||
                bounds.high[1] - bounds.low[1] > 2 * padding * usableHeight)
                return false;
        }
        return bounds.valid();
    };

    float low = minPreviewZoom, high = maxPreviewZoom;
    Bounds fitted;
    if (!projectBounds(low, fitted)) return false;
    for (int i = 0; i < 24; ++i) {
        const float zoom = std::sqrt(low * high);
        Bounds trial;
        if (projectBounds(zoom, trial)) {
            low = zoom;
            fitted = trial;
        } else {
            high = zoom;
        }
    }
    next.zoom = low;
    next.x = -(fitted.low[0] + fitted.high[0]) * .5f;
    next.y = (1.0f - usableHeight) - (fitted.low[1] + fitted.high[1]) * .5f;
    nav = std::move(next);
    return true;
}

bool orbitView(const Scene& scene, int frame, float yaw, float pitch, Navigation& nav) {
    if (!nav.focus && !focusView(scene, frame, -1, false, nav)) return false;
    nav.yaw = std::remainder(nav.yaw + yaw, 360.0f);
    if (pitch != 0) {
        const auto view = nav.viewOrientation.value_or(navigationBase(scene, frame).view);
        constexpr float degreesPerRadian = 57.2957795f;
        const float elevation = std::atan2(view[6], std::hypot(view[2], view[10])) * degreesPerRadian;
        nav.pitch = std::clamp(elevation + nav.pitch + pitch, -89.5f, 89.5f) - elevation;
    }
    return true;
}

namespace {
Camera applyNavigation(Camera camera, const Navigation& nav, float aspectRatio) {
    for (int col = 0; col < 4; ++col) camera.projection[4 * col] *= aspectRatio;
    float scale = nav.zoom;
    if (nav.focus) {
        const auto& focus = *nav.focus;
        const auto& pivot = focus.point;
        if (nav.viewOrientation) camera.view = *nav.viewOrientation;
        const auto eyePivot = transformPoint(camera.view, pivot);
        Point target = eyePivot;
        if (focus.framed) {
            auto& projection = camera.projection;
            const bool ortho = projection[15] == 1;
            const float narrow = std::max(std::abs(projection[0]), std::abs(projection[5]));
            const float distance = ortho ? 4 * focus.radius :
                1.15f * focus.radius * std::hypot(1.0f, narrow) / nav.zoom;
            target = {0, 0, -distance};
            if (ortho) {
                projection[12] = projection[13] = 0;
                scale = 0.85f * nav.zoom / (focus.radius * narrow);
            } else {
                projection[8] = projection[9] = 0;
                scale = 1;
            }
            adjustClip(projection, distance, focus.radius, ortho);
        }
        // Turntable yaw uses world up. Pitch uses the right axis of the yawed view.
        // Rotate around the focus in world space, then return it to its screen position.
        const auto center = translation({-pivot[0], -pivot[1], -pivot[2]});
        auto orientation = camera.view;
        orientation[12] = orientation[13] = orientation[14] = 0;
        const auto yawed = compose(orientation, axisRotation(1, nav.yaw));
        const auto tilted = compose(axisRotation(0, nav.pitch), yawed);
        camera.view = compose(translation(target), compose(tilted, center));
    }
    Matrix framing = translation({nav.x, nav.y, 0});
    framing[0] = framing[5] = scale;
    camera.projection = compose(framing, camera.projection);
    return camera;
}

} // namespace

Camera previewCamera(const Scene& scene, int frame, const Navigation& nav, float aspect,
                     const std::vector<Matrix>* poses) {
    return applyNavigation(navigationBase(scene, frame, poses),
                           scene.inspectionCameraNode() < 0 ? nav : Navigation{},
                           aspect > 0 ? float(scene.width)/scene.height/aspect : 1);
}

void applyCameraNavigation(Scene& scene, int frame, int index, const Navigation& nav, float aspect) {
    auto& node = scene.objects.at(index);
    const auto world = scene.worldPoses(frame);
    const Camera base{inverseAffine(world[index]), node.projectionAt(frame)};
    const float ratio = aspect > 0 ? float(scene.width)/scene.height/aspect : 1;
    auto result = applyNavigation(base, nav, ratio);
    if ((nav.x || nav.y) && nav.zoom == 1 && !nav.yaw && !nav.pitch &&
        !nav.viewOrientation && !(nav.focus && nav.focus->framed)) {
        // Truck along the camera plane. At the orbit pivot a pixel of drag
        // moves the subject by one pixel, also for orthographic cameras.
        Navigation pivot = nav;
        if (!pivot.focus) focusView(scene, frame, -1, false, pivot);
        const float depth = pivot.focus ? std::abs(transformPoint(base.view, pivot.focus->point)[2]) : 1;
        const float w = base.projection[15] == 1 ? 1 : std::max(depth, .01f);
        const Point pan{nav.x * w / (ratio * base.projection[0]), nav.y * w / base.projection[5], 0};
        result.view = compose(translation(pan), base.view);
    }
    if (result.view != base.view) {
        const auto parent = node.parent < 0 ? identityMatrix : world[node.parent];
        const auto delta = compose(inverseAffine(parent),
            compose(inverseAffine(result.view), compose(base.view, parent)));
        if (node.poses.empty()) node.poses.push_back(identityMatrix);
        for (auto& pose : node.poses) pose = compose(delta, pose);
    }
    if (nav.zoom == 1 && !(nav.focus && nav.focus->framed)) return;
    for (auto& projection : node.cameraProjections) {
        auto lens = applyNavigation({base.view, projection}, nav, ratio).projection;
        for (int col = 0; col < 4; ++col) lens[col*4] /= ratio;
        projection = lens;
    }
}

std::optional<std::pair<std::array<float, 3>, std::array<float, 3>>> previewRay(
    const Camera& camera, float ndcX, float ndcY) {
    const auto& p = camera.projection;
    const float a = p[0] - ndcX * p[3], b = p[4] - ndcX * p[7];
    const float c = p[1] - ndcY * p[3], d = p[5] - ndcY * p[7];
    const float det = a * d - b * c;
    if (std::abs(det) < 1e-8f) return std::nullopt;
    const auto inverseView = inverseAffine(camera.view);
    auto point = [&](float depth) {
        const float w = p[11] * depth + p[15];
        const float x = ndcX * w - p[8] * depth - p[12];
        const float y = ndcY * w - p[9] * depth - p[13];
        return transformPoint(inverseView, {(d * x - b * y) / det, (a * y - c * x) / det, depth});
    };
    return std::make_pair(point(-.01f), point(-1000.0f));
}
