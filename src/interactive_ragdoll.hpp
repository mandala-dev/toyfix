#pragma once

#include "skin.hpp"

struct PhysicsCollider;
class btDiscreteDynamicsWorld;

class InteractiveRagdoll {
public:
    struct Bake {
        size_t node;
        int firstFrame;
        std::shared_ptr<const Skin> skin;
        SkinPlacement placement;
    };

    static std::unique_ptr<InteractiveRagdoll> load(const Scene& scene, const fs::path& path,
        const std::map<std::string, PhysicsCollider>& colliders, btDiscreteDynamicsWorld* world, bool record);
    static std::unique_ptr<InteractiveRagdoll> generated(const Scene&, size_t, btDiscreteDynamicsWorld*, bool record);
    static std::vector<std::vector<Matrix>> testDrop(const Scene&,size_t,int frame,float& floorY);
    bool touches(size_t source,int frame) const;
    ~InteractiveRagdoll();

    bool trigger(size_t node, int frame, bool playing);
    bool afterPhysicsStep();
    const std::string& nodeName() const;
    bool active() const;
    bool recording() const;
    size_t detachedParts() const;
    const SkinPoseOverride* pose() const;
    std::optional<Bake> bake() const;

private:
    struct State;
    explicit InteractiveRagdoll(std::unique_ptr<State> state);
    std::unique_ptr<State> state;
};
