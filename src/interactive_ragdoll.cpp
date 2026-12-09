#include "project_input.hpp"
#include "interactive_ragdoll.hpp"
#include "auto_ragdoll.hpp"
#include "interactive_physics.hpp"

#include <btBulletDynamicsCommon.h>
#include <LinearMath/btTransformUtil.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <limits>
#include <stdexcept>

namespace {
constexpr int tickRate = InteractiveStepClock::stepsPerSecond;
constexpr float timestep = InteractiveStepClock::step;
constexpr int durationTicks = tickRate * 4;

btVector3 column(const Matrix& m, int c) {
    return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]};
}

btTransform rigidTransform(const Matrix& m) {
    const auto tangent = column(m, 0);
    const auto upright = column(m, 1);
    if (tangent.length2() < 1e-16f || upright.length2() < 1e-16f)
        throw std::runtime_error("Ragdoll encountered a zero scale");
    const auto normal = tangent.normalized().cross(upright.normalized());
    if (normal.length2() < 1e-8f)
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
    using Part=RagdollPart;
    struct Simulation {
        struct Actor {
            std::unique_ptr<btCollisionShape> shape;
            std::unique_ptr<btRigidBody> body;
        };

        btDiscreteDynamicsWorld& world;
        std::vector<Actor> actors;
        std::vector<std::unique_ptr<btConeTwistConstraint>> joints;

        explicit Simulation(btDiscreteDynamicsWorld& world) : world(world) {}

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

    struct Breakaway {
        std::string surface;
        float impulse;
        std::vector<size_t> joints;
    };
    std::optional<Breakaway> breakaway;
    std::optional<std::array<float, 2>> breakawayVelocity;
    btVector3 launch{0, 0, 0};
    std::optional<std::pair<size_t, btVector3>> torque;
    int impactNode = -1;
    size_t detached = 0;

    btDiscreteDynamicsWorld* world = nullptr;
    const Scene& scene;
    SkinPoseOverride display;
    std::vector<Part> parts;
    std::vector<size_t> owners;
    std::unique_ptr<Simulation> simulation;
    std::vector<btRigidBody*> bodies;
    std::vector<Matrix> followerOffsets;
    Matrix toMesh;
    std::vector<std::vector<Matrix>> captures;
    bool generated = false;
    bool record = false;
    int ticks = 0;
    int firstFrame = 0;

    State(const Scene& scene, size_t node) : scene(scene), display{node, {}} {}

    bool hardLanding() {
        if (impactNode < 0 || detached) return false;
        auto& dispatcher = *world->getDispatcher();
        for (int i = 0; i < dispatcher.getNumManifolds(); ++i) {
            const auto* contact = dispatcher.getManifoldByIndexInternal(i);
            const int a = contact->getBody0()->getUserIndex(), b = contact->getBody1()->getUserIndex();
            const int rig = static_cast<int>(display.node);
            if (!((a == impactNode && b == rig) || (b == impactNode && a == rig))) continue;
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
            driverPose[i] = compose(toMesh, world);
        }
        for (size_t bone = 0; bone < owners.size(); ++bone)
            display.palette[bone] = compose(driverPose[owners[bone]], followerOffsets[bone]);
        if (record && ticks < durationTicks) captures.push_back(display.palette);
    }
};

InteractiveRagdoll::InteractiveRagdoll(std::unique_ptr<State> state) : state(std::move(state)) {}
InteractiveRagdoll::~InteractiveRagdoll() = default;

std::unique_ptr<InteractiveRagdoll> InteractiveRagdoll::load(
    const Scene& scene, const fs::path& path, const std::map<std::string, PhysicsCollider>& colliders, btDiscreteDynamicsWorld* world, bool record) {
    if (!projectExists(path)) return {};
    if (!world) throw std::runtime_error("Ragdoll scenes require Bullet3 colliders");
    ProjectInput input(path);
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
    state->world = world;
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
    if (state->breakaway) {
        const auto& surface = state->breakaway->surface;
        const auto collider = colliders.find(surface);
        const auto object = std::find_if(scene.objects.begin(), scene.objects.end(),
            [&](const Object& node) { return node.matchesSidecarName(surface); });
        if (collider == colliders.end() || collider->second.isSensor() || object == scene.objects.end()) fail();
        state->impactNode = static_cast<int>(object - scene.objects.begin());
    }
    return std::unique_ptr<InteractiveRagdoll>(new InteractiveRagdoll(std::move(state)));
}

std::unique_ptr<InteractiveRagdoll>
InteractiveRagdoll::generated(const Scene &scene, size_t node, btDiscreteDynamicsWorld *world, bool record) {
    if (!world)
        throw std::runtime_error("Auto Ragdoll needs Bullet3");
    auto data = fitRagdoll(scene.objects.at(node));
    auto state = std::make_unique<State>(scene, node);
    state->generated = true;
    state->parts = std::move(data.parts);
    state->owners = std::move(data.owners);
    state->world = world;
    state->record = record;
    return std::unique_ptr<InteractiveRagdoll>(new InteractiveRagdoll(std::move(state)));
}

namespace {
struct TouchResult : btCollisionWorld::ContactResultCallback {
    bool hit = false;
    btScalar addSingleResult(btManifoldPoint &p, const btCollisionObjectWrapper *, int, int,
                             const btCollisionObjectWrapper *, int, int) override {
        hit |= p.getDistance() <= 0;
        return 0;
    }
};
} // namespace

bool InteractiveRagdoll::touches(size_t source, int frame) const {
    const auto &s = *state;
    if (s.simulation)
        return false;
    auto world = s.scene.worldPoses(frame);
    auto pose = skinPalette(s.scene.objects[s.display.node], frame, s.scene.fps);
    auto &objects = s.world->getCollisionObjectArray();
    for (int i = 0; i < objects.size(); ++i)
        if (objects[i]->getUserIndex() == int(source)) {
            for (const auto &part : s.parts) {
                auto basis = compose(compose(world[s.display.node], pose[part.bone]), part.rest);
                btCapsuleShape shape(part.radius *
                                         std::max(column(basis, 0).length(), column(basis, 2).length()),
                                     part.height * column(basis, 1).length());
                btCollisionObject probe;
                probe.setCollisionShape(&shape);
                probe.setWorldTransform(rigidTransform(basis));
                TouchResult result;
                s.world->contactPairTest(&probe, objects[i], result);
                if (result.hit)
                    return true;
            }
        }
    return false;
}

std::vector<std::vector<Matrix>> InteractiveRagdoll::testDrop(const Scene &scene, size_t node, int frame,
                                                              float &floorY) {
    InteractivePhysics physics(PhysicsEngine::bullet3, scene.objects.size());
    auto rig = generated(scene, node, physics.bulletWorld(), false);
    rig->trigger(node, frame, false);
    auto &s = *rig->state;
    float low = std::numeric_limits<float>::max(), high = -low;
    for (auto *body : s.bodies) {
        btVector3 a, b;
        body->getAabb(a, b);
        low = std::min(low, a.y());
        high = std::max(high, b.y());
    }
    btTransform floor;
    floor.setIdentity();
    floorY = low - std::max(.03f, (high - low) * .15f);
    floor.setOrigin({0, floorY, 0});
    s.simulation->add(std::make_unique<btStaticPlaneShape>(btVector3(0, 1, 0), 0), floor, 0, .7f);
    std::vector<std::vector<Matrix>> frames{s.display.palette};
    for (int i = 0; i < durationTicks; ++i) {
        s.world->stepSimulation(timestep, 0);
        rig->afterPhysicsStep();
        frames.push_back(s.display.palette);
    }
    return frames;
}

bool InteractiveRagdoll::trigger(size_t node, int frame, bool playing) {
    auto& s = *state;
    if (node != s.display.node || s.simulation) return false;
    const auto& object = s.scene.objects[node];
    auto pose = skinPalette(object, frame, s.scene.fps);
    const int prior = playing && frame > 0 ? frame - 1 : frame;
    auto previous = skinPalette(object, prior, s.scene.fps);
    const auto world = s.scene.worldPoses(frame);
    const auto lastWorld = s.scene.worldPoses(prior);
    const auto toWorld = world[node];
    auto simulation = std::make_unique<State::Simulation>(*s.world);
    std::vector<btRigidBody*> bodies;
    for (const auto& part : s.parts) {
        const auto basis=compose(compose(toWorld, pose[part.bone]), part.rest);
        const auto transform = rigidTransform(basis);
        const auto past = rigidTransform(compose(compose(lastWorld[node], previous[part.bone]), part.rest));
        float radius=part.radius*std::max(column(basis,0).length(),column(basis,2).length());
        float height=part.height*column(basis,1).length();
        const float mass = std::max(state->generated ? .02f : .2f, 1400.f * radius * radius * (height + radius));
        auto& body = simulation->add(std::make_unique<btCapsuleShape>(radius,height),
                                     transform, mass, .7f);
        body.setUserIndex(static_cast<int>(node));
        body.setCcdMotionThreshold(radius * .5f);
        body.setCcdSweptSphereRadius(radius * .75f);
        btVector3 linear, angular;
        btTransformUtil::calculateVelocity(past, transform, 1.0f / static_cast<float>(s.scene.fps), linear, angular);
        body.setLinearVelocity(linear + s.launch);
        body.setAngularVelocity(angular);
        if (part.parent >= 0) {
            const auto bone=compose(toWorld,pose[part.bone]);
            auto point=column(bone,3);for(int k=0;k<3;++k)point+=column(bone,k)*part.anchor[k];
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
        s.followerOffsets[i] = compose(matrix(bodies[s.owners[i]]->getWorldTransform().inverse()),compose(toWorld,pose[i]));
    if (s.torque) bodies[s.torque->first]->applyTorqueImpulse(s.torque->second);
    s.firstFrame = frame;
    s.bodies = std::move(bodies);
    s.toMesh = inverseAffine(toWorld);
    s.display.palette = pose;
    s.display.releaseWorld = toWorld;
    if (s.record) s.captures.push_back(pose);
    s.simulation = std::move(simulation);
    return true;
}

bool InteractiveRagdoll::afterPhysicsStep() {
    auto& s = *state;
    if (!s.simulation) return false;
    if (s.hardLanding()) s.detachJoints();
    s.sample();
    if (s.ticks < durationTicks) ++s.ticks;
    return true;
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
            auto pose = skinPalette(object, frame, s.scene.fps);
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
