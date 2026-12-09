#pragma once
#include "project_input.hpp"

#include "gl_shaders.hpp"
#include "scene.hpp"
#define STBI_NO_STDIO
#include "../third_party/stb_image.h"
#include <fstream>
#include <iterator>
#include <limits>

struct Texture {
    GLuint id = 0;
    int width = 0;
    int height = 0;
};

inline void uploadImage(Texture& result, const fs::path& path, bool flip, bool meshOrientation) {
    ProjectInput in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open image: " + path.u8string());
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), {});
    if (bytes.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
        throw std::runtime_error("Shader channel file is too large: " + path.u8string());
    GLint limit;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    if (bytes.empty() || !stbi_info_from_memory(bytes.data(),static_cast<int>(bytes.size()),&result.width,&result.height,nullptr) ||
        result.width>limit || result.height>limit) throw std::runtime_error("Invalid or oversized image: "+path.u8string());
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                              &result.width, &result.height, nullptr, STBI_rgb_alpha),
        stbi_image_free);
    if (!pixels) throw std::runtime_error("Cannot decode image: " + path.u8string());
    if (flip && !(meshOrientation && bytes.size()>=2 && bytes[0]=='P' && bytes[1]=='6')) {
        const size_t stride = static_cast<size_t>(result.width) * 4;
        for (int row = 0; row < result.height / 2; ++row) {
            auto* first = pixels.get() + row * stride;
            std::swap_ranges(first, first + stride, pixels.get() + (result.height - row - 1) * stride);
        }
    }
    glGenTextures(1, &result.id);
    glBindTexture(GL_TEXTURE_2D, result.id);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, result.width, result.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1,&result.id);
        result.id=0;
        throw std::runtime_error("Cannot upload image: " + path.u8string());
    }
}
