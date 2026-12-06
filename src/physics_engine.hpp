#pragma once

#include <optional>
#include <string_view>

enum class PhysicsEngine { qu3e, bullet3, reactphysics3d };

inline std::optional<PhysicsEngine> parsePhysicsEngine(std::string_view value) {
    if (value == "qu3e") return PhysicsEngine::qu3e;
    if (value == "bullet3") return PhysicsEngine::bullet3;
    if (value == "reactphysics3d") return PhysicsEngine::reactphysics3d;
    return std::nullopt;
}

inline const char* physicsEngineName(PhysicsEngine engine) {
    switch (engine) {
    case PhysicsEngine::qu3e: return "qu3e";
    case PhysicsEngine::bullet3: return "bullet3";
    case PhysicsEngine::reactphysics3d: return "reactphysics3d";
    }
    return "";
}
