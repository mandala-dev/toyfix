#include "interactive_ragdoll.hpp"
#include "interactive_physics.hpp"

#include <btBulletDynamicsCommon.h>
#include <LinearMath/btTransformUtil.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>

namespace {
constexpr int tickRate = 60;
constexpr float timestep = 1.f / tickRate;
constexpr int durationTicks = tickRate * 4;

btVector3 column(const Matrix& m, int c) {
    return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]};
}

btTransform rigidTransform(const Matrix& m) {
    const auto tangent = column(m, 0);
    const auto upright = column(m, 1);
    const auto normal = tangent.cross(upright);
    if (tangent.length2() < 1e-8f || normal.length2() < 1e-8f)
        throw std::runtime_error("Ragdoll encountered a degenerate transform");
    const auto x = tangent.normalized();
    const auto z = normal.normalized();
    const auto y = z.cross(x);
    return btTransform(btMatrix3x3(x.x(), y.x(), z.x(), x.y(), y.y(), z.y(), x.z(), y.z(), z.z()), column(m, 3));
}

Matrix matrix(const btTransform& transform) {
    Matrix out;
    transform.getOpenGLMatrix(out.data());
    return out;
}
}

struct InteractiveRagdoll::State {
    struct Part {
        size_t bone;
        int parent;
        float radius, height, swing, twist;
        std::array<float, 3> anchor;
        Matrix rest, inverseRest;
    };

    struct Simulation {
        struct Actor {
            std::unique_ptr<btCollisionShape> shape;
            std::unique_ptr<btRigidBody> body;
        };

        btDefaultCollisionConfiguration configuration;
        btCollisionDispatcher dispatcher{&configuration};
        btDbvtBroadphase broadphase;
        btSequentialImpulseConstraintSolver solver;
        btDiscreteDynamicsWorld world{&dispatcher, &broadphase, &solver, &configuration};
        std::vector<Actor> actors;
        std::vector<std::unique_ptr<btConeTwistConstraint>> joints;

        Simulation() {
            world.setGravity({0, -9.8f, 0});
            world.getSolverInfo().m_numIterations = 24;
        }

        ~Simulation() {
            for (const auto& joint : joints)
                if (joint) world.removeConstraint(joint.get());
            for (const auto& actor : actors) world.removeRigidBody(actor.body.get());
        }

        btRigidBody& add(std::unique_ptr<btCollisionShape> shape, const btTransform& transform,
                         float mass, float friction) {
            btVector3 inertia(0, 0, 0);
            if (mass) shape->calculateLocalInertia(mass, inertia);
            btRigidBody::btRigidBodyConstructionInfo info(mass, nullptr, shape.get(), inertia);
            info.m_startWorldTransform = transform;
            info.m_friction = friction;
            info.m_linearDamping = .08f;
            info.m_angularDamping = .35f;
            auto body = std::make_unique<btRigidBody>(info);
            actors.push_back({std::move(shape), std::move(body)});
            auto& added = *actors.back().body;
            world.addRigidBody(&added);
            return added;
        }
    };

    struct Floor {
        size_t node;
        bool breakawaySurface;
        std::array<float, 3> size;
        float friction;
    };

    struct Breakaway {
        std::string surface;
        float impulse;
        std::vector<size_t> joints;
    };
    std::optional<Breakaway> breakaway;
    std::optional<std::array<float, 2>> breakawayVelocity;
    btVector3 launch{0, 0, 0};
    std::optional<std::pair<size_t, btVector3>> torque;
    const btRigidBody* impactFloor = nullptr;
    size_t detached = 0;

    using Clock = std::chrono::steady_clock;
    const Scene& scene;
    SkinPoseOverride display;
    std::vector<Part> parts;
    std::vector<size_t> owners;
    std::vector<Floor> floors;
    std::unique_ptr<Simulation> simulation;
    std::vector<btRigidBody*> bodies;
    std::vector<Matrix> followerOffsets;
    Matrix toMesh;
    std::vector<std::vector<Matrix>> captures;
    bool record = false;
    int ticks = 0;
    int firstFrame = 0;
    Clock::time_point last;
    double accumulated = 0;

    State(const Scene& scene, size_t node) : scene(scene), display{node, {}} {}

    bool hardLanding() {
        if (!impactFloor || detached) return false;
        auto& dispatcher = simulation->dispatcher;
        for (int i = 0; i < dispatcher.getNumManifolds(); ++i) {
            const auto* contact = dispatcher.getManifoldByIndexInternal(i);
            if (contact->getBody0() != impactFloor && contact->getBody1() != impactFloor) continue;
            for (int j = 0; j < contact->getNumContacts(); ++j)
                if (contact->getContactPoint(j).getAppliedImpulse() >= breakaway->impulse) return true;
        }
        return false;
    }

    void detachJoints() {
        const auto center = bodies.front()->getWorldTransform().getOrigin();
        for (size_t part : breakaway->joints) {
            auto& joint = simulation->joints[part - 1];
            simulation->world.removeConstraint(joint.get());
            joint.reset();
            auto& body = *bodies[part];
            body.activate();
            if (breakawayVelocity) {
                auto radial = body.getWorldTransform().getOrigin() - center;
                radial.setY(0);
                if (radial.length2() > SIMD_EPSILON * SIMD_EPSILON) radial.normalize();
                else radial.setZero();
                const auto [outward, upward] = *breakawayVelocity;
                body.setLinearVelocity(body.getLinearVelocity() + radial * outward + btVector3(0, upward, 0));
            }
            ++detached;
        }
    }

    void sample() {
        std::vector<Matrix> driverPose(parts.size());
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto world = matrix(bodies[i]->getWorldTransform());
            driverPose[i] = compose(compose(toMesh, world), parts[i].inverseRest);
        }
        for (size_t bone = 0; bone < owners.size(); ++bone)
            display.palette[bone] = compose(driverPose[owners[bone]], followerOffsets[bone]);
        if (record) captures.push_back(display.palette);
    }
};

InteractiveRagdoll::InteractiveRagdoll(std::unique_ptr<State> state) : state(std::move(state)) {}
InteractiveRagdoll::~InteractiveRagdoll() = default;

std::unique_ptr<InteractiveRagdoll> InteractiveRagdoll::load(
    const Scene& scene, const fs::path& path, const std::map<std::string, PhysicsCollider>& colliders, bool record) {
    if (!fs::exists(path)) return {};
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    auto fail = [&] { throw std::runtime_error("Invalid ragdoll binding: " + path.filename().u8string()); };
    std::string magic, name;
    int version;
    size_t bones, parts;
    if (!(input >> magic >> version >> std::quoted(name) >> bones >> parts) || magic != "RAGDOLL" ||
        version != 1 || bones < 1 || bones > 512 || parts < 1 || parts > bones) fail();
    const auto target = std::find_if(scene.objects.begin(), scene.objects.end(), [&](const Object& object) {
        return object.matchesSidecarName(name) && object.skin && object.skin->bones == bones;
    });
    if (target == scene.objects.end()) fail();
    auto state = std::make_unique<State>(scene, static_cast<size_t>(target - scene.objects.begin()));
    state->record = record;
    std::vector<bool> used(bones);
    for (size_t i = 0; i < parts; ++i) {
        State::Part part;
        if (!(input >> part.bone >> part.parent >> part.radius >> part.height >> part.swing >> part.twist) ||
            part.bone >= bones || used[part.bone] ||
            (i ? part.parent < 0 || static_cast<size_t>(part.parent) >= i : part.parent != -1) ||
            !(part.radius >= .001f && part.radius <= 2 && part.height >= 0 && part.height <= 4 &&
              part.swing > 0 && part.swing <= 3 && part.twist > 0 && part.twist <= 3)) fail();
        used[part.bone] = true;
        for (auto& value : part.anchor)
            if (!(input >> value) || !std::isfinite(value)) fail();
        for (auto& value : part.rest)
            if (!(input >> value) || !std::isfinite(value)) fail();
        part.rest = matrix(rigidTransform(part.rest));
        part.inverseRest = inverseAffine(part.rest);
        state->parts.push_back(part);
    }
    state->owners.resize(bones);
    for (auto& owner : state->owners)
        if (!(input >> owner) || owner >= parts) fail();
    bool hasLaunch = false;
    std::string option;
    while (input >> option) {
        if (option == "launch" && !hasLaunch) {
            std::array<float, 3> velocity;
            for (auto& value : velocity)
                if (!(input >> value) || !std::isfinite(value) || std::abs(value) > 20) fail();
            state->launch = {velocity[0], velocity[1], velocity[2]};
            hasLaunch = true;
        } else if (option == "torque_bone" && !state->torque) {
            size_t bone;
            std::array<float, 3> impulse;
            if (!(input >> bone) || bone >= bones || !used[bone]) fail();
            for (auto& value : impulse)
                if (!(input >> value) || !std::isfinite(value)) fail();
            state->torque.emplace(state->owners[bone], btVector3(impulse[0], impulse[1], impulse[2]));
        } else if (option == "breakaway_velocity" && !state->breakawayVelocity) {
            std::array<float, 2> velocity;
            for (auto& value : velocity)
                if (!(input >> value) || !std::isfinite(value) || std::abs(value) > 20) fail();
            state->breakawayVelocity = velocity;
        } else if (option == "breakaway" && !state->breakaway) {
            State::Breakaway rules;
            size_t count;
            if (!(input >> std::quoted(rules.surface) >> rules.impulse >> count) ||
                rules.surface.empty() || !(rules.impulse > 0 && rules.impulse <= 1000) ||
                count < 1 || count >= parts) fail();
            for (size_t i = 0; i < count; ++i) {
                size_t part;
                if (!(input >> part) || part < 1 || part >= parts ||
                    std::find(rules.joints.begin(), rules.joints.end(), part) != rules.joints.end()) fail();
                rules.joints.push_back(part);
            }
            state->breakaway = std::move(rules);
        } else fail();
    }
    if (!input.eof() || input.bad() || (state->breakawayVelocity && !state->breakaway)) fail();
    for (size_t i = 0; i < parts; ++i)
        if (state->owners[state->parts[i].bone] != i) fail();
    for (const auto& entry : colliders) {
        const auto& node = entry.first;
        const auto& collider = entry.second;
        if (collider.body != "static" || collider.shape != PhysicsCollider::Shape::box ||
            collider.sensor || collider.extraBox)
            throw std::runtime_error("The ragdoll scene requires single static box colliders");
        const auto found = std::find_if(scene.objects.begin(), scene.objects.end(),
            [&](const Object& object) { return object.matchesSidecarName(node); });
        if (found == scene.objects.end()) fail();
        const bool breakawaySurface = state->breakaway && state->breakaway->surface == node;
        state->floors.push_back({static_cast<size_t>(found - scene.objects.begin()), breakawaySurface,
                                 collider.size, collider.friction.value_or(.65f)});
    }
    if (state->floors.empty()) throw std::runtime_error("The ragdoll scene needs a static floor collider");
    if (state->breakaway && std::none_of(state->floors.begin(), state->floors.end(),
            [](const State::Floor& floor) { return floor.breakawaySurface; })) fail();
    return std::unique_ptr<InteractiveRagdoll>(new InteractiveRagdoll(std::move(state)));
}

bool InteractiveRagdoll::trigger(size_t node, int frame, bool playing) {
    auto& s = *state;
    if (node != s.display.node || s.simulation) return false;
    const auto& object = s.scene.objects[node];
    const auto pose = skinPalette(object, frame, s.scene.fps);
    const int prior = playing && frame > 0 ? frame - 1 : frame;
    const auto previous = skinPalette(object, prior, s.scene.fps);
    const auto world = s.scene.worldPoses(frame);
    const auto lastWorld = s.scene.worldPoses(prior);
    const auto toWorld = world[node];
    auto simulation = std::make_unique<State::Simulation>();
    const btRigidBody* impactFloor = nullptr;
    for (const auto& floor : s.floors) {
        const auto& size = floor.size;
        const auto& body = simulation->add(std::make_unique<btBoxShape>(btVector3(size[0], size[1], size[2]) * .5f),
                        rigidTransform(world[floor.node]), 0, floor.friction);
        if (floor.breakawaySurface) impactFloor = &body;
    }
    std::vector<btRigidBody*> bodies;
    for (const auto& part : s.parts) {
        const auto transform = rigidTransform(compose(compose(toWorld, pose[part.bone]), part.rest));
        const auto past = rigidTransform(compose(compose(lastWorld[node], previous[part.bone]), part.rest));
        const float mass = std::max(.2f, 1400.f * part.radius * part.radius * (part.height + part.radius));
        auto& body = simulation->add(std::make_unique<btCapsuleShape>(part.radius, part.height),
                                     transform, mass, .7f);
        body.setCcdMotionThreshold(part.radius * .5f);
        body.setCcdSweptSphereRadius(part.radius * .75f);
        btVector3 linear, angular;
        btTransformUtil::calculateVelocity(past, transform, 1.0f / static_cast<float>(s.scene.fps), linear, angular);
        body.setLinearVelocity(linear + s.launch);
        body.setAngularVelocity(angular);
        if (part.parent >= 0) {
            const auto bone = rigidTransform(compose(toWorld, pose[part.bone]));
            const auto point = bone * btVector3(part.anchor[0], part.anchor[1], part.anchor[2]);
            const btMatrix3x3 jointBasis = transform.getBasis() *
                btMatrix3x3(btQuaternion(btVector3(0, 0, 1), SIMD_HALF_PI));
            const btTransform jointWorld(jointBasis, point);
            auto& parent = *bodies[part.parent];
            auto joint = std::make_unique<btConeTwistConstraint>(parent, body,
                parent.getWorldTransform().inverse() * jointWorld, transform.inverse() * jointWorld);
            joint->setLimit(part.swing, part.swing, part.twist, .85f);
            simulation->joints.push_back(std::move(joint));
            simulation->world.addConstraint(simulation->joints.back().get(), true);
        }
        bodies.push_back(&body);
    }
    s.followerOffsets.resize(s.owners.size());
    for (size_t i = 0; i < s.owners.size(); ++i)
        s.followerOffsets[i] = compose(inverseAffine(pose[s.parts[s.owners[i]].bone]), pose[i]);
    if (s.torque) bodies[s.torque->first]->applyTorqueImpulse(s.torque->second);
    s.firstFrame = frame;
    s.bodies = std::move(bodies);
    s.toMesh = inverseAffine(toWorld);
    s.display.palette = pose;
    if (s.record) s.captures.push_back(pose);
    s.simulation = std::move(simulation);
    s.impactFloor = impactFloor;
    s.last = State::Clock::now();
    return true;
}

void InteractiveRagdoll::resumeClock() { state->last = State::Clock::now(); }

bool InteractiveRagdoll::tick() {
    auto& s = *state;
    if (!active()) return false;
    const auto now = State::Clock::now();
    s.accumulated += std::min(.10, std::chrono::duration<double>(now - s.last).count());
    s.last = now;
    bool changed = false;
    while (s.accumulated >= timestep && active()) {
        s.simulation->world.stepSimulation(timestep, 0);
        if (s.hardLanding()) s.detachJoints();
        s.sample();
        ++s.ticks;
        s.accumulated -= timestep;
        changed = true;
    }
    return changed;
}

const std::string& InteractiveRagdoll::nodeName() const { return state->scene.objects[state->display.node].name; }

bool InteractiveRagdoll::active() const {
    return state->simulation && state->ticks < durationTicks;
}

bool InteractiveRagdoll::recording() const { return state->record; }

size_t InteractiveRagdoll::detachedParts() const { return state->detached; }

const SkinPoseOverride* InteractiveRagdoll::pose() const {
    return state->simulation ? &state->display : nullptr;
}

std::optional<InteractiveRagdoll::Bake> InteractiveRagdoll::bake() const {
    const auto& s = *state;
    if (s.captures.size() < 2) return std::nullopt;
    const auto& object = s.scene.objects[s.display.node];
    const auto frameCount = static_cast<int>(s.scene.cameras.size());
    const size_t samples = static_cast<size_t>(frameCount) * object.skin->bones;
    size_t total = samples;
    for (const auto& existing : object.skin->clips) total += existing.transforms.size();
    if (object.skin->clips.size() >= 128 || total > 1000000)
        throw std::runtime_error("The baked ragdoll would exceed the skin clip limits");

    SkinClip clip{"Ragdoll fall", s.scene.fps, frameCount, {}};
    for (int i = 2; std::any_of(object.skin->clips.begin(), object.skin->clips.end(),
             [&](const SkinClip& existing) { return existing.name == clip.name; }); ++i)
        clip.name = "Ragdoll fall " + std::to_string(i);
    auto& transforms = clip.transforms;
    transforms.reserve(samples);
    const auto toWorld = inverseAffine(s.toMesh);
    for (int frame = 0; frame < frameCount; ++frame) {
        if (frame < s.firstFrame) {
            const auto pose = skinPalette(object, frame, s.scene.fps);
            transforms.insert(transforms.end(), pose.begin(), pose.end());
        } else {
            const auto sample = static_cast<size_t>(std::round((frame - s.firstFrame) * tickRate / s.scene.fps));
            const auto& pose = s.captures[std::min(sample, s.captures.size() - 1)];
            // Preserve the simulated world-space fall if the authored node keeps moving.
            const auto toFrame = compose(inverseAffine(s.scene.worldPoses(frame)[s.display.node]), toWorld);
            for (const auto& bone : pose) transforms.push_back(compose(toFrame, bone));
        }
    }
    auto skin = std::make_shared<Skin>(*object.skin);
    const SkinPlacement placement{skin->clips.size(), 0, frameCount - 1, 0, frameCount - 1, false};
    skin->clips.push_back(std::move(clip));
    return Bake{s.display.node, s.firstFrame, std::move(skin), placement};
}
