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

enum class RampAxis { X, Z };

struct RampCollider {
    glm::vec3 halfExtents{2.0f, 0.5f, 1.0f};
    RampAxis riseAxis{RampAxis::X};
    bool risesTowardPositive{true};
};

struct RigidBody {
    float mass{1.0f};
    float restitution{0.0f};
    glm::vec3 velocity{0.0f};
    bool useGravity{true};
    bool isStatic{false};
};

struct PhysicsStats {
    // Counts broadphase pairs whose X intervals overlap during the latest step() call.
    std::size_t broadphaseCandidates{0};
    // Counts candidate pairs that proceed to the full three-axis AABB test.
    std::size_t narrowphaseTests{0};
    // Counts pairs that produced a contact and were resolved.
    std::size_t contactsResolved{0};
};

class PhysicsWorld {
public:
    explicit PhysicsWorld(const glm::vec3& gravity = {0.0f, -9.81f, 0.0f});

    bool addBoxBody(EntityId entity, const BoxCollider& collider = {},
                    const RigidBody& body = {});
    // Static wedge support for grounded character movement.
    bool addRampBody(EntityId entity, const RampCollider& collider = {},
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
    const PhysicsStats& stats() const;
    // Returns true when another physics body supports this entity from below.
    bool isGrounded(const Scene& scene, EntityId entity, float tolerance = 0.05f) const;
    // Applies an upward velocity only while the entity is grounded.
    bool jump(const Scene& scene, EntityId entity, float upwardSpeed);
    // Moves a dynamic character horizontally while clamping movement against AABB colliders.
    bool moveCharacter(Scene& scene, EntityId entity, const glm::vec3& displacement,
                        float maxStepHeight = 0.35f);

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
    PhysicsStats stats_{};
    struct RampEntry { RampCollider collider; RigidBody body; };
    std::unordered_map<EntityId, BodyEntry> bodies_;
    std::unordered_map<EntityId, RampEntry> ramps_;
};

} // namespace aige
