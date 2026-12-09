#pragma once

#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_video.h>
#include <filesystem>
#include <iosfwd>
#include <optional>

struct ProjectSettings {
    std::optional<double> physicsSpeed; // Unset inherits the interaction file.
    bool vertexSnap = false;
    int msaaSamples = 4;
    std::optional<SDL_Rect> bounds;
    std::filesystem::path postprocessShader, projectText; // Absolute in memory, relative on disk.

    void read(std::istream& in, const std::filesystem::path& directory);
    void write(std::ostream& out, const std::filesystem::path& directory) const;
    void captureWindow(SDL_Window* window);
    bool hasWindowChange(const std::optional<SDL_Rect>& previous) const;
    void restoreWindow(SDL_Window* window) const;
};
