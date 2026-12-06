#pragma once

#include "material.hpp"

inline std::filesystem::path projectMaterialsPath(std::filesystem::path scene) { return scene += ".mat"; }

inline std::filesystem::path projectImagesPath(std::filesystem::path scene) { return scene += ".images"; }
ImageCatalog loadProjectImages(const std::filesystem::path& file);
void writeProjectImages(const ImageCatalog& images, const std::filesystem::path& file);

void loadProjectMaterials(Materials& materials, const std::filesystem::path& file);
void writeProjectMaterials(const Materials& materials, const std::filesystem::path& file);
