#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

class VideoExport {
public:
    bool running() const { return process != nullptr; }
    void start(const std::filesystem::path& scene, const std::filesystem::path& output);
    std::optional<std::string> poll();

private:
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process{nullptr, SDL_DestroyProcess};
    std::string errors;
};
