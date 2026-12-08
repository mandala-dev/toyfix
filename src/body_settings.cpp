#include "body_settings.hpp"
#include <tuple>
#include <istream>
#include <ostream>
#include <stdexcept>

bool BodySettings::operator==(const BodySettings& o) const {
    return std::tie(body,shape,size,push,friction,restitution,density,localPush) ==
           std::tie(o.body,o.shape,o.size,o.push,o.friction,o.restitution,o.density,o.localPush);
}

void BodySettings::validate() const {
    auto range = [](float v, float low, float high) {
        if (!(v >= low && v <= high))
            throw std::runtime_error("Physics value outside its supported range");
    };
    if (body != "none" && body != "static" && body != "kinematic" && body != "dynamic" &&
        body != "switchable")
        throw std::runtime_error("Unknown physics body type");
    if (shape < Shape::box || shape > Shape::plane)
        throw std::runtime_error("Unknown collision shape");
    int dimensions = shape == Shape::box ? 3 : shape == Shape::sphere ? 1 : shape == Shape::plane ? 0 : 2;
    for (int i = 0; i < dimensions; ++i)
        range(size[i], .001f, 1000);
    if (push)
        for (float v : *push)
            range(v, -100, 100);
    if (friction)
        range(*friction, 0, 1);
    if (restitution)
        range(*restitution, 0, 1);
    if (density)
        range(*density, .001f, 1000);
}

void BodySettings::write(std::ostream &out) const {
    out << body << ' ' << int(shape);
    for (float v : size)
        out << ' ' << v;
    out << ' ' << bool(push);
    if (push)
        for (float v : *push)
            out << ' ' << v;
    out << ' ' << localPush;
    for (auto v : {friction, restitution, density}) {
        out << ' ' << bool(v);
        if (v)
            out << ' ' << *v;
    }
}

BodySettings BodySettings::read(std::istream &in) {
    BodySettings b;
    int shape;
    bool has;
    if (!(in >> b.body >> shape))
        throw std::runtime_error("Incomplete physics body");
    b.shape = Shape(shape);
    for (auto &v : b.size)
        in >> v;
    if (in >> has && has)
        for (auto &v : b.push.emplace())
            in >> v;
    in >> b.localPush;
    for (auto *property : {&b.friction, &b.restitution, &b.density})
        if (in >> has && has)
            in >> property->emplace();
    if (!in)
        throw std::runtime_error("Incomplete physics values");
    b.validate();
    return b;
}
