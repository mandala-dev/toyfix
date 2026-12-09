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
    // Starting motion uses world units/s and radians/s. Push is a separate click action.
    std::optional<Vector> velocity, angularVelocity, push;
    std::optional<float> friction, restitution, density;
    float effectiveFriction() const { return friction.value_or(.65f); }
    float effectiveRestitution() const { return restitution.value_or(.12f); }
    float effectiveDensity() const { return density.value_or(1.f); }
    std::optional<bool> sensorOverride; // Unset inherits the interaction file, including for older scenes.
    bool isSensor() const { return sensorOverride.value_or(false); }
    bool supportsSensor() const { return body != "none" && body != "switchable" && shape != Shape::plane; }
    bool localPush = false;
    bool startsKinematic() const { return body == "kinematic" || body == "switchable"; }
    bool operator==(const BodySettings& other) const;
    void validate() const;
    void write(std::ostream &out) const;
    static BodySettings read(std::istream &in);
};
