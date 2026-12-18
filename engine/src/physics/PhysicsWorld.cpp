#include "aige/physics/PhysicsWorld.hpp"
#include "aige/terrain/Heightfield.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace aige {
namespace {

bool finite(float value) { return std::isfinite(value); }

bool finiteVec3(const glm::vec3& value) {
    return finite(value.x) && finite(value.y) && finite(value.z);
}

float inverseMass(const RigidBody& body) {
    return body.isStatic ? 0.0f : 1.0f / body.mass;
}

// Heightfields currently use an unrotated, positive-scale transform. This
// keeps the physics query identical to the local-space mesh coordinates.
bool terrainHeightAt(const Scene& scene, float worldX, float worldZ, float& worldHeight) {
    bool found = false;
    float highest = -std::numeric_limits<float>::infinity();
    for (EntityId id : scene.entities()) {
        const TerrainComponent* terrain = scene.terrain(id);
        const TransformComponent* transform = scene.transform(id);
        if (!terrain || !transform) continue;
        const auto& tr = transform->value;
        if (std::abs(tr.rotationEuler.x) > 1.0e-5f ||
            std::abs(tr.rotationEuler.y) > 1.0e-5f ||
            std::abs(tr.rotationEuler.z) > 1.0e-5f ||
            tr.scale.x <= 0.0f || tr.scale.y <= 0.0f || tr.scale.z <= 0.0f)
            continue;

        Heightfield heightfield;
        if (!Heightfield::fromSamples(terrain->width, terrain->depth,
                                      terrain->cellSize, terrain->origin,
                                      terrain->samples, heightfield))
            continue;
        float localHeight = 0.0f;
        const float localX = (worldX - tr.position.x) / tr.scale.x;
        const float localZ = (worldZ - tr.position.z) / tr.scale.z;
        if (!heightfield.sampleHeight(localX, localZ, localHeight)) continue;
        const float surface = tr.position.y + localHeight * tr.scale.y;
        if (finite(surface) && surface > highest) {
            highest = surface;
            found = true;
        }
    }
    if (found) worldHeight = highest;
    return found;
}

} // namespace

PhysicsWorld::PhysicsWorld(const glm::vec3& gravity) {
    setGravity(gravity);
}

bool PhysicsWorld::addBoxBody(EntityId entity, const BoxCollider& collider,
                              const RigidBody& body) {
    if (entity == InvalidEntity || bodies_.contains(entity) || ramps_.contains(entity) ||
        !finiteVec3(collider.halfExtents) ||
        collider.halfExtents.x <= 0.0f || collider.halfExtents.y <= 0.0f ||
        collider.halfExtents.z <= 0.0f || !finite(body.mass) ||
        !finite(body.restitution) || !finiteVec3(body.velocity) ||
        body.restitution < 0.0f || body.restitution > 1.0f ||
        (!body.isStatic && body.mass <= 0.0f)) {
        return false;
    }

    bodies_.emplace(entity, BodyEntry{collider, body});
    return true;
}

bool PhysicsWorld::addRampBody(EntityId entity, const RampCollider& collider,
                              const RigidBody& body) {
    if (entity == InvalidEntity || bodies_.contains(entity) || ramps_.contains(entity) ||
        !body.isStatic || !finite(body.mass) || !finite(body.restitution) ||
        !finiteVec3(body.velocity) || body.restitution < 0.0f || body.restitution > 1.0f ||
        !finiteVec3(collider.halfExtents) ||
        collider.halfExtents.x <= 0.0f || collider.halfExtents.y <= 0.0f ||
        collider.halfExtents.z <= 0.0f ||
        (collider.riseAxis != RampAxis::X && collider.riseAxis != RampAxis::Z)) return false;
    ramps_.emplace(entity, RampEntry{collider, body});
    return true;
}

bool PhysicsWorld::removeBody(EntityId entity) {
    const bool removedBox = bodies_.erase(entity) != 0;
    const bool removedRamp = ramps_.erase(entity) != 0;
    return removedBox || removedRamp;
}

void PhysicsWorld::clear() {
    bodies_.clear();
    ramps_.clear();
    resetAccumulator();
    stats_ = {};
}

bool PhysicsWorld::hasBody(EntityId entity) const {
    return bodies_.contains(entity) || ramps_.contains(entity);
}

RigidBody* PhysicsWorld::rigidBody(EntityId entity) {
    const auto it = bodies_.find(entity);
    return it == bodies_.end() ? nullptr : &it->second.body;
}

const RigidBody* PhysicsWorld::rigidBody(EntityId entity) const {
    const auto it = bodies_.find(entity);
    return it == bodies_.end() ? nullptr : &it->second.body;
}

BoxCollider* PhysicsWorld::boxCollider(EntityId entity) {
    const auto it = bodies_.find(entity);
    return it == bodies_.end() ? nullptr : &it->second.collider;
}

const BoxCollider* PhysicsWorld::boxCollider(EntityId entity) const {
    const auto it = bodies_.find(entity);
    return it == bodies_.end() ? nullptr : &it->second.collider;
}

void PhysicsWorld::setGravity(const glm::vec3& gravity) {
    if (finiteVec3(gravity)) gravity_ = gravity;
}

const glm::vec3& PhysicsWorld::gravity() const { return gravity_; }

void PhysicsWorld::setFixedTimeStep(float seconds) {
    if (finite(seconds) && seconds >= 1.0f / 1000.0f && seconds <= 0.1f) {
        fixedTimeStep_ = seconds;
        accumulator_ = 0.0f;
    }
}

float PhysicsWorld::fixedTimeStep() const { return fixedTimeStep_; }

void PhysicsWorld::resetAccumulator() { accumulator_ = 0.0f; }

const PhysicsStats& PhysicsWorld::stats() const { return stats_; }

bool PhysicsWorld::isGrounded(const Scene& scene, EntityId entity, float tolerance) const {
    if (!finite(tolerance) || tolerance < 0.0f) return false;
    const TransformComponent* transform = scene.transform(entity);
    const auto bodyIt = bodies_.find(entity);
    if (!transform || bodyIt == bodies_.end()) return false;

    const glm::vec3 playerExtent =
        bodyIt->second.collider.halfExtents * glm::abs(transform->value.scale);
    const float playerBottom = transform->value.position.y - playerExtent.y;

    for (const auto& [otherId, otherEntry] : bodies_) {
        if (otherId == entity || !scene.exists(otherId)) continue;
        const TransformComponent* otherTransform = scene.transform(otherId);
        if (!otherTransform) continue;
        const glm::vec3 otherExtent =
            otherEntry.collider.halfExtents * glm::abs(otherTransform->value.scale);
        const glm::vec3 delta = glm::abs(otherTransform->value.position - transform->value.position);
        const float gap = playerBottom - (otherTransform->value.position.y + otherExtent.y);
        if (gap >= -tolerance && gap <= tolerance &&
            delta.x < playerExtent.x + otherExtent.x &&
            delta.z < playerExtent.z + otherExtent.z) return true;
    }

    float terrainSurface = 0.0f;
    if (terrainHeightAt(scene, transform->value.position.x,
                        transform->value.position.z, terrainSurface)) {
        const float gap = playerBottom - terrainSurface;
        if (gap >= -tolerance && gap <= tolerance) return true;
    }

    for (const auto& [rampId, ramp] : ramps_) {
        if (rampId == entity || !scene.exists(rampId)) continue;
        const TransformComponent* rampTransform = scene.transform(rampId);
        if (!rampTransform) continue;
        const glm::vec3 ext = ramp.collider.halfExtents * glm::abs(rampTransform->value.scale);
        const glm::vec3 local = transform->value.position - rampTransform->value.position;
        const float axis = ramp.collider.riseAxis == RampAxis::X ? local.x : local.z;
        const float cross = ramp.collider.riseAxis == RampAxis::X ? local.z : local.x;
        const float axisExtent = ramp.collider.riseAxis == RampAxis::X ? ext.x : ext.z;
        const float crossExtent = ramp.collider.riseAxis == RampAxis::X ? ext.z : ext.x;
        const float playerAxisExtent = ramp.collider.riseAxis == RampAxis::X ? playerExtent.x : playerExtent.z;
        const float playerCrossExtent = ramp.collider.riseAxis == RampAxis::X ? playerExtent.z : playerExtent.x;
        if (std::abs(axis) > axisExtent + playerAxisExtent ||
            std::abs(cross) >= crossExtent + playerCrossExtent) continue;
        const float clamped = std::clamp(axis, -axisExtent, axisExtent);
        const float progress = ramp.collider.risesTowardPositive
            ? (clamped + axisExtent) / (2.0f * axisExtent)
            : (axisExtent - clamped) / (2.0f * axisExtent);
        const float surface = rampTransform->value.position.y - ext.y + progress * 2.0f * ext.y;
        const float gap = playerBottom - surface;
        if (gap >= -tolerance && gap <= tolerance) return true;
    }
    return false;
}

bool PhysicsWorld::jump(const Scene& scene, EntityId entity, float upwardSpeed) {
    if (!finite(upwardSpeed) || upwardSpeed <= 0.0f || !isGrounded(scene, entity)) {
        return false;
    }
    RigidBody* body = rigidBody(entity);
    if (!body || body->isStatic || body->velocity.y > 0.0f) return false;
    body->velocity.y = upwardSpeed;
    return true;
}

bool PhysicsWorld::moveCharacter(Scene& scene, EntityId entity,
                                 const glm::vec3& displacement, float maxStepHeight) {
    if (!finiteVec3(displacement) || !finite(maxStepHeight) || maxStepHeight < 0.0f)
        return false;
    const auto bodyIt = bodies_.find(entity);
    TransformComponent* transform = scene.transform(entity);
    if (bodyIt == bodies_.end() || !transform || bodyIt->second.body.isStatic) return false;

    const glm::vec3 playerScale = glm::abs(transform->value.scale);
    const glm::vec3 playerExtent = bodyIt->second.collider.halfExtents * playerScale;
    constexpr float skin = 0.001f;
    constexpr float overlapEpsilon = 0.0001f;
    const bool startedGrounded = isGrounded(scene, entity, 0.08f);
    bool canStep = maxStepHeight > 0.0f && startedGrounded;

    // A step is accepted only when the raised character has clear headroom.
    // Touching a collider face is allowed; actual volume overlap is not.
    const auto positionIsClear = [&](const glm::vec3& candidate) {
        for (const auto& [otherId, otherEntry] : bodies_) {
            if (otherId == entity || !scene.exists(otherId)) continue;
            const TransformComponent* otherTransform = scene.transform(otherId);
            if (!otherTransform) continue;
            const glm::vec3 otherExtent =
                otherEntry.collider.halfExtents * glm::abs(otherTransform->value.scale);
            const glm::vec3 delta = glm::abs(otherTransform->value.position - candidate);
            if (delta.x < playerExtent.x + otherExtent.x - overlapEpsilon &&
                delta.y < playerExtent.y + otherExtent.y - overlapEpsilon &&
                delta.z < playerExtent.z + otherExtent.z - overlapEpsilon) return false;
        }
        return true;
    };

    // Move X and Z separately so blocked movement on one axis still slides
    // along a wall on the other axis.
    for (const int axis : {0, 2}) {
        float travel = displacement[axis];
        if (std::abs(travel) <= 0.000001f) continue;

        for (const auto& [otherId, otherEntry] : bodies_) {
            if (otherId == entity || !scene.exists(otherId)) continue;
            const TransformComponent* otherTransform = scene.transform(otherId);
            if (!otherTransform) continue;

            const glm::vec3 otherExtent =
                otherEntry.collider.halfExtents * glm::abs(otherTransform->value.scale);
            const glm::vec3 delta = glm::abs(
                otherTransform->value.position - transform->value.position);
            const int sideAxis = axis == 0 ? 2 : 0;
            if (delta[sideAxis] >= playerExtent[sideAxis] + otherExtent[sideAxis] ||
                delta.y >= playerExtent.y + otherExtent.y) continue;

            const float playerMin = transform->value.position[axis] - playerExtent[axis];
            const float playerMax = transform->value.position[axis] + playerExtent[axis];
            const float otherMin = otherTransform->value.position[axis] - otherExtent[axis];
            const float otherMax = otherTransform->value.position[axis] + otherExtent[axis];

            const bool blockedForward = travel > 0.0f && playerMax <= otherMin &&
                otherMin - playerMax < travel;
            const bool blockedBackward = travel < 0.0f && playerMin >= otherMax &&
                playerMin - otherMax < -travel;
            const bool existingHorizontalOverlap =
                playerMax > otherMin && playerMin < otherMax;
            if (!blockedForward && !blockedBackward && !existingHorizontalOverlap) continue;

            // If grounded, try stepping onto a low obstacle. The step height
            // is measured from the character's feet to the obstacle's top.
            if (canStep) {
                const float obstacleTop = otherTransform->value.position.y + otherExtent.y;
                const float feet = transform->value.position.y - playerExtent.y;
                const float stepHeight = obstacleTop - feet;
                if (stepHeight > skin && stepHeight <= maxStepHeight) {
                    glm::vec3 raisedPosition = transform->value.position;
                    raisedPosition.y += stepHeight + skin;
                    if (positionIsClear(raisedPosition)) {
                        transform->value.position.y = raisedPosition.y;
                        canStep = isGrounded(scene, entity, 0.08f);
                        // The obstacle is now beneath the character's feet;
                        // continue horizontal movement from the raised pose.
                        continue;
                    }
                }
            }

            // Resolve an existing horizontal overlap before accepting input
            // that would push the character farther through the wall. If input
            // points out of the obstacle, keep it so the character can escape.
            if (playerMax > otherMin && playerMin < otherMax) {
                const float playerCenter = transform->value.position[axis];
                const float otherCenter = otherTransform->value.position[axis];
                if (travel > 0.0f && playerCenter <= otherCenter) {
                    transform->value.position[axis] = otherMin - playerExtent[axis] - skin;
                    travel = 0.0f;
                } else if (travel < 0.0f && playerCenter >= otherCenter) {
                    transform->value.position[axis] = otherMax + playerExtent[axis] + skin;
                    travel = 0.0f;
                }
                continue;
            }
            if (blockedForward)
                travel = std::min(travel, std::max(0.0f, otherMin - playerMax - skin));
            else if (blockedBackward)
                travel = std::max(travel, std::min(0.0f, otherMax - playerMin + skin));
        }
        transform->value.position[axis] += travel;

        if (startedGrounded) {
            const float feet = transform->value.position.y - playerExtent.y;
            float bestSupport = -std::numeric_limits<float>::infinity();
            for (const auto& [otherId, otherEntry] : bodies_) {
                if (otherId == entity || !scene.exists(otherId)) continue;
                const TransformComponent* otherTransform = scene.transform(otherId);
                if (!otherTransform) continue;
                const glm::vec3 ext =
                    otherEntry.collider.halfExtents * glm::abs(otherTransform->value.scale);
                const glm::vec3 delta = glm::abs(otherTransform->value.position - transform->value.position);
                const float top = otherTransform->value.position.y + ext.y;
                const float height = top - feet;
                if (delta.x < playerExtent.x + ext.x && delta.z < playerExtent.z + ext.z &&
                    height <= maxStepHeight && height >= -maxStepHeight)
                    bestSupport = std::max(bestSupport, top);
            }
            for (const auto& [rampId, ramp] : ramps_) {
                if (!scene.exists(rampId)) continue;
                const TransformComponent* rt = scene.transform(rampId);
                if (!rt) continue;
                const glm::vec3 ext = ramp.collider.halfExtents * glm::abs(rt->value.scale);
                const glm::vec3 local = transform->value.position - rt->value.position;
                const float axis = ramp.collider.riseAxis == RampAxis::X ? local.x : local.z;
                const float cross = ramp.collider.riseAxis == RampAxis::X ? local.z : local.x;
                const float axisExtent = ramp.collider.riseAxis == RampAxis::X ? ext.x : ext.z;
                const float crossExtent = ramp.collider.riseAxis == RampAxis::X ? ext.z : ext.x;
                const float playerAxisExtent = ramp.collider.riseAxis == RampAxis::X ? playerExtent.x : playerExtent.z;
                const float playerCrossExtent = ramp.collider.riseAxis == RampAxis::X ? playerExtent.z : playerExtent.x;
                if (std::abs(axis) > axisExtent + playerAxisExtent ||
                    std::abs(cross) > crossExtent + playerCrossExtent) continue;
                const float clampedAxis = std::clamp(axis, -axisExtent, axisExtent);
                const float progress = ramp.collider.risesTowardPositive
                    ? (clampedAxis + axisExtent) / (2.0f * axisExtent)
                    : (axisExtent - clampedAxis) / (2.0f * axisExtent);
                const float surface = rt->value.position.y - ext.y + progress * 2.0f * ext.y;
                const float height = surface - feet;
                if (height <= maxStepHeight && height >= -maxStepHeight)
                    bestSupport = std::max(bestSupport, surface);
            }
            float terrainSurface = 0.0f;
            if (terrainHeightAt(scene, transform->value.position.x,
                                transform->value.position.z, terrainSurface)) {
                const float height = terrainSurface - feet;
                if (height <= maxStepHeight && height >= -maxStepHeight)
                    bestSupport = std::max(bestSupport, terrainSurface);
            }
            if (std::isfinite(bestSupport))
                transform->value.position.y = bestSupport + playerExtent.y + skin;
        }
    }
    return true;
}
std::size_t PhysicsWorld::step(Scene& scene, float frameDeltaSeconds) {
    stats_ = {};
    if (!finite(frameDeltaSeconds) || frameDeltaSeconds <= 0.0f) return 0;

    // Avoid a huge catch-up after a debugger pause or a stalled frame.
    accumulator_ += std::min(frameDeltaSeconds, 0.25f);
    constexpr std::size_t maxSubsteps = 8;
    std::size_t steps = 0;
    while (accumulator_ >= fixedTimeStep_ && steps < maxSubsteps) {
        simulate(scene, fixedTimeStep_);
        accumulator_ -= fixedTimeStep_;
        ++steps;
    }
    if (steps == maxSubsteps && accumulator_ >= fixedTimeStep_) {
        accumulator_ = std::fmod(accumulator_, fixedTimeStep_);
    }
    return steps;
}

void PhysicsWorld::simulate(Scene& scene, float deltaSeconds) {
    std::vector<EntityId> ids;
    ids.reserve(bodies_.size());
    for (const auto& [id, entry] : bodies_) {
        (void)entry;
        if (scene.exists(id) && scene.transform(id)) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());

    for (EntityId id : ids) {
        BodyEntry& entry = bodies_.at(id);
        if (entry.body.isStatic) continue;
        TransformComponent* transform = scene.transform(id);
        if (!transform) continue;
        if (entry.body.useGravity) entry.body.velocity += gravity_ * deltaSeconds;
        transform->value.position += entry.body.velocity * deltaSeconds;
    }

    struct SweepProxy {
        EntityId id;
        float minX;
        float maxX;
    };

    // Rebuild the sweep list between solver passes. Positional correction in
    // one pass can create or remove X-axis candidates for the next pass.
    constexpr int solverIterations = 8;
    for (int iteration = 0; iteration < solverIterations; ++iteration) {
        std::vector<SweepProxy> proxies;
        proxies.reserve(ids.size());
        for (EntityId id : ids) {
            const TransformComponent* transform = scene.transform(id);
            if (!transform) continue;
            const BodyEntry& entry = bodies_.at(id);
            const float extentX = entry.collider.halfExtents.x *
                                  std::abs(transform->value.scale.x);
            proxies.push_back({id,
                transform->value.position.x - extentX,
                transform->value.position.x + extentX});
        }
        std::stable_sort(proxies.begin(), proxies.end(),
            [](const SweepProxy& a, const SweepProxy& b) {
                if (a.minX != b.minX) return a.minX < b.minX;
                return a.id < b.id;
            });

        // Sweep along X, then validate overlap on all three axes.
        for (std::size_t i = 0; i < proxies.size(); ++i) {
            for (std::size_t j = i + 1; j < proxies.size(); ++j) {
                if (proxies[j].minX >= proxies[i].maxX) break;
                ++stats_.broadphaseCandidates;
                BodyEntry& a = bodies_.at(proxies[i].id);
                BodyEntry& b = bodies_.at(proxies[j].id);
                const float invA = inverseMass(a.body);
                const float invB = inverseMass(b.body);
                const float invTotal = invA + invB;
                if (invTotal <= 0.0f) continue;

                ++stats_.narrowphaseTests;
                TransformComponent* ta = scene.transform(proxies[i].id);
                TransformComponent* tb = scene.transform(proxies[j].id);
                if (!ta || !tb) continue;

                const glm::vec3 scaleA = glm::abs(ta->value.scale);
                const glm::vec3 scaleB = glm::abs(tb->value.scale);
                const glm::vec3 extentA = a.collider.halfExtents * scaleA;
                const glm::vec3 extentB = b.collider.halfExtents * scaleB;
                const glm::vec3 delta = tb->value.position - ta->value.position;
                const glm::vec3 overlap = extentA + extentB - glm::abs(delta);
                if (overlap.x <= 0.0f || overlap.y <= 0.0f || overlap.z <= 0.0f) continue;

                ++stats_.contactsResolved;
                int axis = 0;
                if (overlap.y < overlap.x) axis = 1;
                if (overlap.z < overlap[axis]) axis = 2;
                const float direction = delta[axis] >= 0.0f ? 1.0f : -1.0f;
                const float penetration = overlap[axis];
                const glm::vec3 normal(
                    axis == 0 ? direction : 0.0f,
                    axis == 1 ? direction : 0.0f,
                    axis == 2 ? direction : 0.0f);

                // Positional correction is repeated in subsequent passes so
                // chains of contacts can settle instead of leaving deep overlap.
                ta->value.position[axis] -= normal[axis] * penetration * (invA / invTotal);
                tb->value.position[axis] += normal[axis] * penetration * (invB / invTotal);

                const float relativeNormalVelocity =
                    glm::dot(b.body.velocity - a.body.velocity, normal);
                if (relativeNormalVelocity < 0.0f) {
                    const float restitution = std::min(a.body.restitution, b.body.restitution);
                    const float impulseMagnitude =
                        -(1.0f + restitution) * relativeNormalVelocity / invTotal;
                    const glm::vec3 impulse = impulseMagnitude * normal;
                    a.body.velocity -= impulse * invA;
                    b.body.velocity += impulse * invB;
                }
            }
        }
    }

    // Resolve downward motion against static heightfield surfaces after box
    // contacts. The same sampled triangles are used by rendering and queries.
    for (EntityId id : ids) {
        BodyEntry& entry = bodies_.at(id);
        if (entry.body.isStatic || entry.body.velocity.y > 0.0f) continue;
        TransformComponent* transform = scene.transform(id);
        if (!transform) continue;
        const glm::vec3 extent = entry.collider.halfExtents *
                                 glm::abs(transform->value.scale);
        float surface = 0.0f;
        if (!terrainHeightAt(scene, transform->value.position.x,
                             transform->value.position.z, surface))
            continue;
        const float bottom = transform->value.position.y - extent.y;
        if (bottom <= surface + 0.001f) {
            transform->value.position.y = surface + extent.y;
            entry.body.velocity.y = 0.0f;
        }
    }
}

} // namespace aige
