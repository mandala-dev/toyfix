#pragma once

#include "scene.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <random>
#include <stdexcept>

inline std::string jsonString(const std::string& text) {
    constexpr char hex[] = "0123456789abcdef";
    std::string output = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            output += '\\';
            output += static_cast<char>(c);
        } else if (c < 32) {
            output += "\\u00";
            output += hex[c >> 4];
            output += hex[c & 15];
        } else {
            output += static_cast<char>(c);
        }
    }
    return output + '"';
}

inline bool validWindowId(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

inline std::string newWindowId() {
    constexpr char hex[] = "0123456789abcdef";
    std::random_device random;
    std::string id;
    for (int i = 0; i < 32; ++i) id += hex[random() & 15];
    return id;
}

// Each window has its own local mailbox. Commands are executed on the SDL
// thread, and each client publishes requests with unique names.
class AppControl {
public:
    AppControl() = default;
    const fs::path& mailbox() const { return directory; }

    void start(const fs::path& root, const std::string& id) {
        if (!validWindowId(id)) throw std::runtime_error("Invalid ToyFix window ID");
        fs::create_directories(root);
        auto candidate = root / fs::u8path(id);
        if (!fs::create_directory(candidate))
            throw std::runtime_error("ToyFix window ID already exists");
        directory = std::move(candidate);
    }

    ~AppControl() {
        if (directory.empty()) return;
        std::error_code ignored;
        fs::remove_all(directory, ignored);
    }

    AppControl(const AppControl&) = delete;
    AppControl& operator=(const AppControl&) = delete;

    template<class Snapshot>
    void publish(Snapshot&& snapshot) const {
        if (directory.empty()) return;
        const auto now = std::chrono::steady_clock::now();
        if (now < nextHeartbeat) return;
        nextHeartbeat = now + std::chrono::seconds(1);
        write("state.json", snapshot());
    }

    template<class Handler>
    void poll(Handler&& handle) const {
        if (directory.empty()) return;
        std::error_code ignored;
        for (const auto& entry : fs::directory_iterator(directory, ignored)) {
            const auto name = entry.path().filename().u8string();
            if (name.compare(0, 8, "request-") != 0) continue;
            const auto id = name.substr(8);
            if (!validWindowId(id)) continue;
            std::ifstream input(entry.path(), std::ios::binary);
            if (!input) continue;
            std::string command, argument;
            std::getline(input, command);
            if (command=="eval_project") {
                argument.assign(std::istreambuf_iterator<char>(input),{});
                if(!argument.empty() && argument.back()=='\n') argument.pop_back();
            } else std::getline(input, argument);
            input.close();
            if (!fs::remove(entry.path(), ignored)) continue;

            std::string response;
            try {
                response = "{\"result\":" + handle(command, argument) + "}";
            } catch (const std::exception& error) {
                response = "{\"error\":" + jsonString(error.what()) + "}";
            }
            write("reply-" + id, response);
            break;
        }
    }

private:
    fs::path directory;
    mutable std::chrono::steady_clock::time_point nextHeartbeat{};

    void write(const std::string& name, const std::string& data) const {
        const auto temporary = directory / (name + ".tmp");
        std::ofstream output(temporary, std::ios::binary);
        output << data;
        output.close();
        if (!output) return;
        std::error_code ignored;
        fs::rename(temporary, directory / name, ignored);
    }
};
