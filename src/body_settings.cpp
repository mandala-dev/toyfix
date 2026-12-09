#include "body_settings.hpp"
#include <tuple>
#include <istream>
#include <ostream>
#include <stdexcept>

bool BodySettings::operator==(const BodySettings& o) const {
    return std::tie(body,shape,size,sensorOverride,velocity,angularVelocity,push,friction,restitution,density,localPush) ==
           std::tie(o.body,o.shape,o.size,o.sensorOverride,o.velocity,o.angularVelocity,o.push,o.friction,o.restitution,o.density,o.localPush);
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
    for (const auto* motion : {&push, &velocity, &angularVelocity})
        if (*motion)
            for (float v : **motion) range(v, -100, 100);
    if (body != "dynamic" && (velocity || angularVelocity))
        throw std::runtime_error("Starting motion requires a dynamic body");
    if (isSensor() && !supportsSensor()) throw std::runtime_error("Sensors require a finite, non-switchable body");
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
    if (sensorOverride) out << " @sensor " << *sensorOverride;
    if (velocity || angularVelocity) {
        out << " @motion";
        for (const auto* vector : {&velocity, &angularVelocity}) {
            out << ' ' << vector->has_value();
            if (*vector) for (float v : **vector) out << ' ' << v;
        }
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
    // Older records end here. Only consume the optional tagged fields, never the next row.
    bool readMotion = false;
    while (in >> std::ws && !in.eof() && in.peek() == '@') {
        std::string tag;
        in >> tag;
        if (tag == "@sensor" && !b.sensorOverride) {
            if (!(in >> b.sensorOverride.emplace())) throw std::runtime_error("Invalid sensor value");
            continue;
        }
        if (tag != "@motion" || readMotion) throw std::runtime_error("Invalid body setting: " + tag);
        readMotion = true;
        for (auto* vector : {&b.velocity, &b.angularVelocity}) {
            if (!(in >> has)) throw std::runtime_error("Incomplete starting motion");
            if (has) for (float& v : vector->emplace())
                if (!(in >> v)) throw std::runtime_error("Incomplete starting motion vector");
        }
    }
    b.validate();
    return b;
}
