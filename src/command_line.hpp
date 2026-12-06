#pragma once

#include <filesystem>
#include <optional>
#include <string>

struct CommandLine {
    std::filesystem::path scene;
    std::optional<std::string> liveId;
    bool info = false, raw = false, interactive = false, mouseCamera = true, help = false;
};

CommandLine parseCommandLine(int argc, char** argv);
