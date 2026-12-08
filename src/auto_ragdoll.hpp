#pragma once
#include "skin.hpp"

struct RagdollPart {
    size_t bone;
    int parent;
    float radius, height, swing, twist;
    std::array<float, 3> anchor;
    Matrix rest, inverseRest;
};

struct GeneratedRagdoll {
    std::vector<RagdollPart> parts;
    std::vector<size_t> owners;
};
GeneratedRagdoll fitRagdoll(const Object &object);
