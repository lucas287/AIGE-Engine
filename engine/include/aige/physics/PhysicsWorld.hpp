#pragma once

#include "aige/core/Types.hpp"
#include "aige/scene/Scene.hpp"

#include <cstddef>
#include <unordered_map>

namespace aige {

struct BoxCollider {
    // Half-size of the box in local space.
    glm::vec3 halfExtents{0.5f};
};

struct RigidBody {
    float mass{1.0f};
    float restitution{0.0f};
    glm::vec3 velocity{0.0f};
    bool useGravity{true};
    bool isStatic{false};
};

class PhysicsWorld {
public:
    explicit PhysicsWorld(const glm::vec3& gravity = {0.0f, -9.81f, 0.0f});

    bool addBoxBody(EntityId entity, const BoxCollider& collider = {},
                    const RigidBody& body = {});
    bool removeBody(EntityId entity);
    void clear();
    bool hasBody(EntityId entity) const;
    RigidBody* rigidBody(EntityId entity);
    const RigidBody* rigidBody(EntityId entity) const;
    BoxCollider* boxCollider(EntityId entity);
    const BoxCollider* boxCollider(EntityId entity) const;

    void setGravity(const glm::vec3& gravity);
    const glm::vec3& gravity() const;
    void setFixedTimeStep(float seconds);
    float fixedTimeStep() const;
    void resetAccumulator();

    // Advances at a fixed rate and returns the number of simulation steps run.
    std::size_t step(Scene& scene, float frameDeltaSeconds);

private:
    struct BodyEntry {
        BoxCollider collider;
        RigidBody body;
    };

    void simulate(Scene& scene, float deltaSeconds);
    glm::vec3 gravity_{0.0f, -9.81f, 0.0f};
    float fixedTimeStep_{1.0f / 60.0f};
    float accumulator_{0.0f};
    std::unordered_map<EntityId, BodyEntry> bodies_;
};

} // namespace aige
