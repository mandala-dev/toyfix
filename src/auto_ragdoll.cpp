#include "auto_ragdoll.hpp"
#include "mesh_edit.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
using V = std::array<float, 3>;
V difference(V a, V b) {
    for (int i = 0; i < 3; ++i)
        a[i] -= b[i];
    return a;
}
float dot(V a, V b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float length(V a) { return std::sqrt(dot(a, a)); }
V unit(V a) {
    float n = length(a);
    if (n < 1.e-9f)
        return {0, 1, 0};
    for (float &v : a)
        v /= n;
    return a;
}
V cross(V a, V b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
} // namespace
GeneratedRagdoll fitRagdoll(const Object &obj) {
    if (!obj.skin || obj.skin->skeleton.empty())
        throw std::runtime_error("Import a skinned FBX to supply the bind skeleton");
    const auto &skin = *obj.skin;
    const auto &bones = skin.skeleton;
    std::vector<std::vector<V>> points(bones.size());
    std::vector<std::vector<size_t>> children(bones.size());
    std::vector<size_t> order;
    for (size_t i = 0; i < bones.size(); ++i) {
        if (bones[i].parent < 0)
            order.push_back(i);
        else
            children.at(bones[i].parent).push_back(i);
    }
    auto mesh = meshPoints(obj);
    if (mesh.empty())
        throw std::runtime_error("Ragdoll mesh has no vertices");
    V lo = mesh.begin()->second, hi = lo;
    for (auto &[id, p] : mesh) {
        auto it = skin.weights.find(id);
        if (it == skin.weights.end() || it->second.empty())
            continue;
        auto w = std::max_element(it->second.begin(), it->second.end(),
                                  [](auto a, auto b) { return a.weight < b.weight; });
        points.at(w->bone).push_back(p);
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], p[k]);
            hi[k] = std::max(hi[k], p[k]);
        }
    }
    const float span = length(difference(hi, lo));
    if (!(span > 1.e-5f))
        throw std::runtime_error("Rig has no weighted volume");
    // Some exporters omit a non-deforming armature root from the skin clusters.
    // Start with the largest weighted subtree and join the other roots to it.
    const auto roots = order;
    for (size_t i = 0; i < order.size(); ++i) {
        const auto &c = children[order[i]];
        order.insert(order.end(), c.begin(), c.end());
    }
    if (order.size() != bones.size())
        throw std::runtime_error("Invalid bone hierarchy");
    std::vector<size_t> weights(bones.size());
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        weights[*it] += points[*it].size();
        if (bones[*it].parent >= 0)
            weights[bones[*it].parent] += weights[*it];
    }
    const auto root = *std::max_element(roots.begin(), roots.end(),
                                        [&](size_t a, size_t b) { return weights[a] < weights[b]; });
    order = {root};
    for (size_t i = 0; i < order.size(); ++i) {
        const auto &c = children[order[i]];
        order.insert(order.end(), c.begin(), c.end());
    }
    const auto primary = order;
    size_t next = order.size();
    for (auto i : roots)
        if (i != root)
            order.push_back(i);
    for (; next < order.size(); ++next) {
        const auto &c = children[order[next]];
        order.insert(order.end(), c.begin(), c.end());
    }
    GeneratedRagdoll rig;
    rig.owners.resize(bones.size());
    std::vector<std::vector<V>> groups;
    for (auto i : order) {
        const auto &b = bones[i];
        int parent = b.parent < 0 ? -1 : int(rig.owners[b.parent]);
        if (parent < 0 && i != root) {
            auto nearest = std::min_element(primary.begin(), primary.end(), [&](size_t a, size_t c) {
                return length(difference(bones[a].pivot, b.pivot)) <
                       length(difference(bones[c].pivot, b.pivot));
            });
            parent = int(rig.owners[*nearest]);
        }
        float extent = 0;
        for (auto p : points[i])
            extent = std::max(extent, length(difference(p, b.pivot)));
        bool separate =
            parent < 0 || b.mode == 1 || (b.mode == 0 && points[i].size() >= 3 && extent > span * .055f);
        if (separate) {
            rig.owners[i] = rig.parts.size();
            rig.parts.push_back({i, parent, 0, 0, .8f, .55f, b.pivot, identityMatrix, identityMatrix});
            groups.emplace_back();
        } else
            rig.owners[i] = size_t(parent);
        auto &dst = groups[rig.owners[i]];
        dst.insert(dst.end(), points[i].begin(), points[i].end());
    }
    for (size_t i = 0; i < rig.parts.size(); ++i) {
        auto &part = rig.parts[i];
        const auto &pts = groups[i];
        V center = part.anchor;
        if (!pts.empty()) {
            center = {};
            for (auto p : pts)
                for (int k = 0; k < 3; ++k)
                    center[k] += p[k] / float(pts.size());
        }
        // Fit the long axis to the weighted geometry, including merged
        // finger/helper bones.
        V axis = unit(difference(center, part.anchor));
        float covariance[3][3]{};
        for (auto p : pts) {
            auto d = difference(p, center);
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b)
                    covariance[a][b] += d[a] * d[b];
        }
        int longest = 0;
        for (int a = 1; a < 3; ++a)
            if (covariance[a][a] > covariance[longest][longest])
                longest = a;
        axis[longest] += axis[longest] < 0 ? -1.f : 1.f;
        for (int n = 0; n < 10; ++n) {
            V v{};
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    v[r] += covariance[r][c] * axis[c];
            axis = unit(v);
        }
        std::vector<float> along, radial;
        for (auto p : pts) {
            auto d = difference(p, center);
            float t = dot(d, axis);
            along.push_back(t);
            radial.push_back(std::sqrt(std::max(0.f, dot(d, d) - t * t)));
        }
        std::sort(along.begin(), along.end());
        std::sort(radial.begin(), radial.end());
        float low = 0, high = 0;
        if (!along.empty()) {
            low = along[along.size() / 20];
            high = along[along.size() - 1 - along.size() / 20];
        }
        part.radius = std::max(span * .009f, radial.empty() ? 0.f : radial[(radial.size() - 1) * 8 / 10]);
        part.height = std::max(0.f, high - low - 2 * part.radius);
        auto x = unit(cross(std::abs(axis[1]) < .9f ? V{0, 1, 0} : V{1, 0, 0}, axis)), z = cross(x, axis);
        for (int k = 0; k < 3; ++k) {
            part.rest[k] = x[k];
            part.rest[4 + k] = axis[k];
            part.rest[8 + k] = z[k];
            part.rest[12 + k] = center[k] + axis[k] * (low + high) * .5f;
        }
        part.inverseRest = inverseAffine(part.rest);
    }
    return rig;
}
