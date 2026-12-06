#pragma once
#include "scene.hpp"
#include <string_view>

inline constexpr std::array<std::string_view, 5> primitiveNames{"Plane","Box","Cylinder","Torus","Disc"};
Object makePrimitive(const Scene& scene, std::string_view kind, int parent, const std::array<float,3>& size);
