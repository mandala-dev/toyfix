#include "multisampling.hpp"
#include <GLES3/gl3.h>
#include <algorithm>
#include <stdexcept>

struct Multisampling::Target {
    GLuint framebuffer = 0, buffers[2]{};
    int width = 0, height = 0, count = 0;

    void release() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(2, buffers);
        framebuffer = buffers[0] = buffers[1] = 0;
        count = 0;
    }
    ~Target() { release(); }

    bool allocate(int w, int h, int requested) {
        if (count == requested && width == w && height == h) return true;
        release();
        glGenFramebuffers(1, &framebuffer);
        glGenRenderbuffers(2, buffers);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        auto allocateBuffer = [&](int index, GLenum format) {
            glBindRenderbuffer(GL_RENDERBUFFER, buffers[index]);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, requested, format, w, h);
            GLint actual = 0;
            glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actual);
            return actual == requested && glGetError() == GL_NO_ERROR;
        };
        bool valid = allocateBuffer(0, GL_RGBA8) && allocateBuffer(1, GL_DEPTH24_STENCIL8);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers[0]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
        valid = valid && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!valid) {
            // Some implementations reject a count, others round it up.
            glGetError();
            release();
            return false;
        }
        width = w;
        height = h;
        count = requested;
        return true;
    }

    void resolve() {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};

Multisampling::Multisampling() {
    target = std::make_unique<Target>();
    auto supportedCounts = [](GLenum format) {
        GLint count = 0;
        glGetInternalformativ(GL_RENDERBUFFER, format, GL_NUM_SAMPLE_COUNTS, 1, &count);
        std::vector<GLint> values(count);
        if (count) glGetInternalformativ(GL_RENDERBUFFER, format, GL_SAMPLES, count, values.data());
        return values;
    };
    const auto color = supportedCounts(GL_RGBA8);
    const auto depth = supportedCounts(GL_DEPTH24_STENCIL8);
    for (int n : color) {
        if (n >= 2 && std::find(depth.begin(), depth.end(), n) != depth.end() && target->allocate(1, 1, n))
            counts.push_back(n);
    }
    std::sort(counts.begin(), counts.end());
    target->release();
}
Multisampling::~Multisampling() = default;

int Multisampling::select(int preferred) {
    const auto after = std::upper_bound(counts.begin(), counts.end(), std::max(0, preferred));
    samples = *std::prev(after);
    if (!samples && target) target->release();
    return samples;
}

Multisampling::Pass::Pass(const Multisampling& setting, int width, int height, bool picking)
    : target(!picking && setting.samples ? setting.target.get() : nullptr) {
    if (!target) return;
    if (!target->allocate(width, height, setting.samples))
        throw std::runtime_error("Cannot allocate the multisampled scene framebuffer");
    glBindFramebuffer(GL_FRAMEBUFFER, target->framebuffer);
}

void Multisampling::Pass::preparePostprocess() const {
    if (!target) return;
    target->resolve();
    // The postprocess copies the resolved window image, then draws over the scene.
    // Keep its original multisampled depth and stencil for editor outlines.
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target->framebuffer);
}

Multisampling::Pass::~Pass() {
    if (target) target->resolve();
}
