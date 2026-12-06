#pragma once

#include "scene.hpp"

enum class ClipKind { create, createMaterial, material, pose, skin, take };

struct ClipChoice {
    ClipKind kind;
    std::string name;
    int node;
    size_t skinIndex = 0;
};

std::vector<ClipChoice> selectionClips(const Scene& scene, const fs::path& sceneFile,
                                       const std::vector<int>& nodes);
std::string clipChoiceLabel(const Scene& scene, const ClipChoice& choice, bool multiple);
SkinPlacement skinClipRange(const Scene& scene, const ClipChoice& choice);
