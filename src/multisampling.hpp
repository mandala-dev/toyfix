#pragma once

#include <memory>
#include <vector>

class Multisampling {
    struct Target;
    std::unique_ptr<Target> target;
    std::vector<int> counts{0};
    int samples = 0;

public:
    Multisampling();
    ~Multisampling();
    const std::vector<int>& supported() const { return counts; }
    int select(int preferred);

    // Scope covers the 3D pass. Picking and the text HUD draw directly to the window.
    class Pass {
        Target* target;
    public:
        Pass(const Multisampling& setting, int width, int height, bool picking);
        Pass(const Pass&) = delete;
        ~Pass();
        void preparePostprocess() const;
    };
};
