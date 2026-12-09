#pragma once
#include <array>
#include <iosfwd>
#include <optional>
#include <string>

struct BodySettings {
    using Vector = std::array<float, 3>;
    enum class Shape { box, sphere, capsule, cylinder, plane };
    std::string body;
    Shape shape = Shape::box;
    Vector size{};
    std::optional<Vector> push;
    std::optional<float> friction, restitution, density;
    float effectiveFriction() const { return friction.value_or(.65f); }
    float effectiveRestitution() const { return restitution.value_or(.12f); }
    float effectiveDensity() const { return density.value_or(1.f); }
    bool localPush = false;
    bool startsKinematic() const { return body == "kinematic" || body == "switchable"; }
    bool operator==(const BodySettings& other) const;
    void validate() const;
    void write(std::ostream &out) const;
    static BodySettings read(std::istream &in);
};
