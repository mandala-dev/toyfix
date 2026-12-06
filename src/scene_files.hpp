#pragma once

#include "scene.hpp"
#include "physics_engine.hpp"

class Renderer;

fs::path assignmentsPath(const fs::path& scene, ProjectLanguage language);
void loadAssignments(Renderer& renderer, const fs::path& file, bool strict);
void saveSceneBundle(const Scene& scene, const fs::path& path,
                     const Scene::AnimationTracks& tracks, bool writeAnimation, bool writeRecording = false,
                     const fs::path& copyFrom = {});
struct ToyFixConfig {
    std::optional<PhysicsEngine> physicsEngine;

    static ToyFixConfig load(const fs::path& directory);
};
