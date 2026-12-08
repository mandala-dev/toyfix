#pragma once

#include <GLES3/gl3.h>
#include <algorithm>

// Retain the completed viewport and HUD across swaps. A resize only needs a
// one-to-one copy of the overlapping pixels until the final layout is known.
class ResizeFrame {
    GLuint framebuffer = 0, color = 0;
    int width = 0, height = 0;
    bool complete = false;

public:
    ResizeFrame() = default;
    ResizeFrame(const ResizeFrame&) = delete;
    ResizeFrame& operator=(const ResizeFrame&) = delete;
    ~ResizeFrame() {
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteRenderbuffers(1, &color);
    }

    void capture(int w, int h) {
        if (w != width || h != height) {
            if (!framebuffer) glGenFramebuffers(1, &framebuffer);
            if (!color) glGenRenderbuffers(1, &color);
            glBindRenderbuffer(GL_RENDERBUFFER, color);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
            GLint allocatedWidth = 0, allocatedHeight = 0;
            glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &allocatedWidth);
            glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &allocatedHeight);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
            glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
            complete = allocatedWidth == w && allocatedHeight == h &&
                       glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            width = w;
            height = h;
        } else if (complete) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        }
        if (complete)
            glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    }

    void draw(int w, int h) const {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (!complete) return;
        const int right = std::min(w, width), rows = std::min(h, height);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glBlitFramebuffer(0, height - rows, right, height, 0, h - rows, right, h,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
};
