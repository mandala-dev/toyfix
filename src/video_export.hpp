#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#ifdef __ANDROID__
#include <future>
#endif
#include <memory>
#include <optional>
#include <string>

class VideoExport {
public:
    bool running() const;
    void start(const std::filesystem::path& scene, const std::filesystem::path& output);
    std::optional<std::string> poll();

private:
#ifdef __ANDROID__
    std::future<void> job;
#else
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process{nullptr, SDL_DestroyProcess};
    std::string errors;
#endif
};
