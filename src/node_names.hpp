#pragma once

#include <SDL3/SDL_stdinc.h>
#include <string>
#include <string_view>

inline bool forbiddenNodeNameCharacter(Uint32 c) {
    return c <= 0x20 || (c >= 0x7f && c <= 0x85) || c == 0xa0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
           c == 0x202f || c == 0x205f || c == 0x3000;
}

inline bool validNewNodeName(std::string_view name) {
    if (name.empty()) return false;
    const char* text = name.data();
    size_t size = name.size();
    while (size)
        if (forbiddenNodeNameCharacter(SDL_StepUTF8(&text, &size))) return false;
    return true;
}

inline std::string importedNodeName(std::string_view name) {
    const char* text = name.data();
    size_t size = name.size();
    std::string result;
    while (size) {
        const char* start = text;
        if (forbiddenNodeNameCharacter(SDL_StepUTF8(&text, &size))) result += '_';
        else result.append(start, text);
    }
    return result.empty() ? "Node" : result;
}
