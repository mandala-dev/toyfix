#include "video_export.hpp"

#include <stdexcept>

bool VideoExport::running() const { return process != nullptr; }

void VideoExport::start(const std::filesystem::path& scene, const std::filesystem::path& output) {
    if (running()) throw std::runtime_error("An animation export is already running");
    const char* base = SDL_GetBasePath();
    if (!base) throw std::runtime_error(SDL_GetError());
    const auto folder = std::filesystem::u8path(base);
#ifdef _WIN32
    const char* python = "pythonw.exe";
    const auto executable = (folder / "toyfix.exe").u8string();
#else
    const char* python = "python3";
    const auto executable = (folder / "toyfix").u8string();
#endif
    const auto helper = (folder / "render_video.py").u8string();
    const auto input = scene.u8string(), destination = output.u8string();
    const char* args[] = {python, helper.c_str(), executable.c_str(), input.c_str(), destination.c_str(), nullptr};
    const auto props = SDL_CreateProperties();
    if (!props) throw std::runtime_error(SDL_GetError());
    if (SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args) &&
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL) &&
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL) &&
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_APP))
        process.reset(SDL_CreateProcessWithProperties(props));
    SDL_DestroyProperties(props);
    if (!process) throw std::runtime_error(std::string("Could not launch Python for export: ") + SDL_GetError());
    errors.clear();
}

std::optional<std::string> VideoExport::poll() {
    if (!process) return std::nullopt;
    auto drain = [&] {
        auto* io = static_cast<SDL_IOStream*>(SDL_GetPointerProperty(
            SDL_GetProcessProperties(process.get()), SDL_PROP_PROCESS_STDERR_POINTER, nullptr));
        if (!io) return;
        char bytes[512];
        while (const auto count = SDL_ReadIO(io, bytes, sizeof(bytes))) {
            errors.append(bytes, count);
            if (errors.size() > 4096) errors.erase(0, errors.size() - 4096);
        }
    };
    drain();
    int result = 0;
    if (!SDL_WaitProcess(process.get(), false, &result)) return std::nullopt;
    drain();
    process.reset();
    if (result == 0) return "Animation exported";
    const auto end = errors.find_last_not_of("\r\n");
    if (end == std::string::npos) return "Animation export failed";
    const auto start = errors.find_last_of("\r\n", end);
    return errors.substr(start == std::string::npos ? 0 : start + 1,
                         start == std::string::npos ? end + 1 : end - start);
}
