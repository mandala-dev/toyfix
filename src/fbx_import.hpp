#pragma once

#include "scene.hpp"

bool isFbxFile(const fs::path& path);
std::vector<Object> importFbx(const fs::path& source, const fs::path& project,
                              fs::path& assets);
