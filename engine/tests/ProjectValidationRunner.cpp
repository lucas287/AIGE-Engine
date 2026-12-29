#include "aige/project/Project.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/scripting/ScriptSystem.hpp"
#include "aige/physics/PhysicsWorld.hpp"
#include "aige/assets/ObjLoader.hpp"
#include "aige/assets/ImageLoader.hpp"

#include <algorithm>
#include <cctype>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {
bool resolveInside(const fs::path& root, const fs::path& relative, fs::path& output) {
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
        relative.has_root_directory()) return false;
    for (const auto& part : relative) {
        if (part == "." || part == "..") return false;
    }
    std::error_code ec;
    const fs::path canonicalRoot = fs::weakly_canonical(root, ec);
    if (ec) return false;
    const fs::path candidate = fs::weakly_canonical(canonicalRoot / relative, ec);
    if (ec) return false;
    const fs::path remainder = fs::relative(candidate, canonicalRoot, ec);
    if (ec || remainder.empty() || remainder.is_absolute()) return false;
    for (const auto& part : remainder) if (part == "..") return false;
    output = candidate;
    return true;
}

std::string jsonEscape(const std::string& value) {
    std::string result;
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (ch >= 0x20) result += static_cast<char>(ch);
            break;
        }
    }
    return result;
}

int fail(const std::string& message) {
    std::cout << "{\"status\":\"failed\",\"error\":\"" << jsonEscape(message) << "\"}\n";
    return 1;
}
}

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: aige_project_validation_runner <project-root> [frames]\n";
        return 2;
    }

    int frames = 120;
    if (argc == 3) {
        try {
            std::size_t consumed = 0;
            frames = std::stoi(argv[2], &consumed);
            if (consumed != std::string(argv[2]).size() || frames < 1 || frames > 3600)
                return fail("Frame count must be an integer between 1 and 3600.");
        } catch (...) {
            return fail("Frame count must be an integer between 1 and 3600.");
        }
    }

    if (frames < 120)
        return fail("Playable project validation requires at least 120 frames for settling and movement checks.");

    aige::Project project;
    std::string error;
    if (!aige::Project::open(argv[1], project, &error))
        return fail("Could not open project: " + error);

    fs::path scenePath;
    if (!resolveInside(project.rootPath(), fs::path(project.defaultScene()), scenePath) ||
        !fs::is_regular_file(scenePath))
        return fail("Default scene is missing or resolves outside the project root.");

    aige::Scene scene;
    if (!scene.loadFromFile(scenePath.string()))
        return fail("Could not load the project's default scene.");

    aige::PhysicsWorld physics;
    std::size_t physicsBodies = 0;
    std::size_t scriptsFound = 0;
    std::size_t meshAssetsVerified = 0;
    std::size_t textureAssetsVerified = 0;
    for (const aige::EntityId id : scene.entities()) {
        if (const auto* mesh = scene.mesh(id)) {
            fs::path meshPath;
            if (!resolveInside(project.assetsPath(), fs::path(mesh->assetId), meshPath) ||
                !fs::is_regular_file(meshPath))
                return fail("Mesh asset is missing or outside Assets for entity " +
                            std::to_string(id) + ": " + mesh->assetId);
            aige::ObjMeshData meshData;
            std::string meshError;
            if (!aige::ObjLoader::load(meshPath, meshData, &meshError) ||
                meshData.positions.empty() || meshData.indices.empty())
                return fail("Mesh asset is invalid for entity " + std::to_string(id) +
                            ": " + mesh->assetId + " (" + meshError + ")");
            ++meshAssetsVerified;
        }

        if (const auto* material = scene.material(id);
            material && !material->texturePath.empty()) {
            fs::path texturePath;
            if (!resolveInside(project.assetsPath(), fs::path(material->texturePath), texturePath) ||
                !fs::is_regular_file(texturePath))
                return fail("Material texture is missing or outside Assets for entity " +
                            std::to_string(id) + ": " + material->texturePath);
            aige::ImageData imageData;
            std::string imageError;
            if (!aige::ImageLoader::load(texturePath, imageData, &imageError))
                return fail("Material texture is invalid for entity " +
                            std::to_string(id) + ": " + material->texturePath +
                            " (" + imageError + ")");
            ++textureAssetsVerified;
        }

        if (const auto* script = scene.script(id); script && script->enabled)
            ++scriptsFound;

        const auto* component = scene.physics(id);
        if (!component) continue;
        const float mass = component->body.mass;
        const glm::vec3 halfExtents = component->collider.halfExtents;
        if (!std::isfinite(mass) || (!component->body.isStatic && mass <= 0.0f))
            return fail("Physics body for entity " + std::to_string(id) +
                        " must have a finite mass and dynamic bodies must have positive mass.");
        if (!std::isfinite(halfExtents.x) || !std::isfinite(halfExtents.y) ||
            !std::isfinite(halfExtents.z) || halfExtents.x <= 0.0f ||
            halfExtents.y <= 0.0f || halfExtents.z <= 0.0f)
            return fail("Physics collider for entity " + std::to_string(id) +
                        " must have finite positive half-extents.");
        aige::RigidBody body;
        body.mass = component->body.mass;
        body.restitution = component->body.restitution;
        body.velocity = component->body.velocity;
        body.useGravity = component->body.useGravity;
        body.isStatic = component->body.isStatic;
        bool added = false;
        if (component->isRamp) {
            aige::RampCollider ramp;
            ramp.halfExtents = component->collider.halfExtents;
            ramp.riseAxis = component->rampRiseAxis;
            ramp.risesTowardPositive = component->rampRisesTowardPositive;
            added = physics.addRampBody(id, ramp, body);
        } else {
            aige::BoxCollider collider{component->collider.halfExtents};
            added = physics.addBoxBody(id, collider, body);
        }
        if (!added)
            return fail("Could not initialize physics body for entity " + std::to_string(id));
        ++physicsBodies;
    }

    aige::ScriptSystem scripts;
    if (!scripts.start(scene, project.assetsPath().string(), &physics))
        return fail("Lua script startup failed: " + scripts.lastError());

    int framesExecuted = 0;
    const auto stepFrame = [&]() {
        physics.step(scene, 1.0f / 60.0f);
        scripts.update(scene, 1.0f / 60.0f);
        ++framesExecuted;
        return scripts.lastError().empty();
    };

    aige::EntityId playerId = aige::InvalidEntity;
    std::size_t primaryCameraCount = 0;
    std::size_t directionalLightCount = 0;
    std::size_t cameraScriptCount = 0;
    aige::EntityId primaryCameraId = aige::InvalidEntity;
    for (const aige::EntityId id : scene.entities()) {
        const auto* name = scene.name(id);
        const auto* script = scene.script(id);
        if (name && script && script->enabled) {
            std::string normalized = name->value;
            std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (normalized == "player") playerId = id;
        }
        if (const auto* camera = scene.camera(id); camera && camera->primary) {
            ++primaryCameraCount;
            primaryCameraId = id;
            if (script && script->enabled) ++cameraScriptCount;
        }
        if (scene.directionalLight(id)) ++directionalLightCount;
    }

    if (playerId == aige::InvalidEntity)
        return fail("Playable project validation requires an entity named Player with an enabled Lua script.");
    if (!scene.mesh(playerId))
        return fail("Playable project validation requires Player to have a mesh asset.");
    const auto* playerPhysics = scene.physics(playerId);
    if (!playerPhysics || playerPhysics->body.isStatic)
        return fail("Playable project validation requires Player to have a dynamic physics body.");
    const float playerMass = playerPhysics->body.mass;
    const glm::vec3 playerHalfExtents = playerPhysics->collider.halfExtents;
    if (!std::isfinite(playerMass) || playerMass <= 0.0f)
        return fail("Playable project validation requires Player to have a finite positive physics mass.");
    if (!std::isfinite(playerHalfExtents.x) || !std::isfinite(playerHalfExtents.y) ||
        !std::isfinite(playerHalfExtents.z) || playerHalfExtents.x <= 0.0f ||
        playerHalfExtents.y <= 0.0f || playerHalfExtents.z <= 0.0f)
        return fail("Playable project validation requires Player to have finite positive collider half-extents.");
    if (primaryCameraCount != 1)
        return fail("Playable project validation requires exactly one primary camera; found " +
                    std::to_string(primaryCameraCount) + ".");
    if (cameraScriptCount == 0 || primaryCameraId == aige::InvalidEntity)
        return fail("Playable project validation requires an enabled Lua controller on the primary camera.");
    if (directionalLightCount == 0)
        return fail("Playable project validation requires at least one directional light.");

    bool movementTested = false;
    bool wasdTested = false;
    bool cameraFollowTested = false;
    bool jumpTested = false;
    bool combatTested = false;
    bool resourcePickupTested = false;
    float cameraFollowDistance = 0.0f;
    float cameraPositionChange = 0.0f;
    float cameraAimError = 0.0f;
    float playerMovement = 0.0f;
    float movementW = 0.0f;
    float movementS = 0.0f;
    float movementA = 0.0f;
    float movementD = 0.0f;
    if (playerId != aige::InvalidEntity && frames >= 90) {
        for (int frame = 0; frame < 60; ++frame) {
            if (!stepFrame()) {
                const std::string runtimeError = scripts.lastError();
                scripts.stop();
                return fail("Lua runtime failed during settling at frame " +
                            std::to_string(framesExecuted) + ": " + runtimeError);
            }
        }
        if (!physics.isGrounded(scene, playerId)) {
            scripts.stop();
            return fail("Player did not become grounded during the bounded settling period.");
        }
        const auto* initialCameraTransform = scene.transform(primaryCameraId);
        if (!initialCameraTransform) {
            scripts.stop();
            return fail("Primary camera has no transform component.");
        }
        const glm::vec3 initialCameraPosition = initialCameraTransform->value.position;

        const auto measureDirection = [&](const std::string& key, float& distance,
                                          float& forwardProjection) {
            const auto* before = scene.transform(playerId);
            if (!before) return false;
            const glm::vec3 origin = before->value.position;
            const float yaw = before->value.rotationEuler.y;
            // Isolate each key probe from momentum left by the previous probe.
            // Otherwise an inverted binding can appear correct because residual
            // velocity continues moving the player along the expected axis.
            auto* movementBody = physics.rigidBody(playerId);
            if (!movementBody) return false;
            movementBody->velocity.x = 0.0f;
            movementBody->velocity.z = 0.0f;
            float localX = 0.0f;
            float localZ = 0.0f;
            if (key == "W") localZ = -1.0f;
            else if (key == "S") localZ = 1.0f;
            else if (key == "A") localX = -1.0f;
            else if (key == "D") localX = 1.0f;
            const glm::vec2 expected(
                localX * std::cos(yaw) + localZ * std::sin(yaw),
                -localX * std::sin(yaw) + localZ * std::cos(yaw));
            scripts.setKeyDown(key, true);
            for (int frame = 0; frame < 15; ++frame) {
                if (!stepFrame()) {
                    scripts.setKeyDown(key, false);
                    return false;
                }
            }
            scripts.setKeyDown(key, false);
            const auto* after = scene.transform(playerId);
            const auto* cameraAfter = scene.transform(primaryCameraId);
            if (!after || !cameraAfter) return false;
            cameraPositionChange = std::max(
                cameraPositionChange,
                glm::length(cameraAfter->value.position - initialCameraPosition));
            const glm::vec2 displacement(
                after->value.position.x - origin.x,
                after->value.position.z - origin.z);
            distance = glm::length(displacement);
            forwardProjection = glm::dot(displacement, expected);
            return std::isfinite(distance) && std::isfinite(forwardProjection);
        };

        float projection = 0.0f;
        if (!measureDirection("W", movementW, projection)) {
            const std::string runtimeError = scripts.lastError();
            scripts.stop();
            return fail("Could not execute simulated W input: " + runtimeError);
        }
        if (movementW < 0.05f || projection <= 0.02f) {
            scripts.stop();
            return fail("Player did not move in its facing-forward direction in response to W.");
        }

        if (!measureDirection("S", movementS, projection)) {
            const std::string runtimeError = scripts.lastError();
            scripts.stop();
            return fail("Could not execute simulated S input: " + runtimeError);
        }
        if (movementS < 0.05f || projection <= 0.02f) {
            scripts.stop();
            return fail("Player did not move in its facing-backward direction in response to S.");
        }

        if (!measureDirection("A", movementA, projection)) {
            const std::string runtimeError = scripts.lastError();
            scripts.stop();
            return fail("Could not execute simulated A input: " + runtimeError);
        }
        if (movementA < 0.05f || projection <= 0.02f) {
            scripts.stop();
            return fail("Player did not move in its facing-left direction in response to A.");
        }

        if (!measureDirection("D", movementD, projection)) {
            const std::string runtimeError = scripts.lastError();
            scripts.stop();
            return fail("Could not execute simulated D input: " + runtimeError);
        }
        if (movementD < 0.05f || projection <= 0.02f) {
            scripts.stop();
            return fail("Player did not move in its facing-right direction in response to D.");
        }
        movementTested = true;
        wasdTested = true;
        playerMovement = movementW;

        // Verify the production camera controller follows the player and aims at it.
        const auto* finalPlayerTransform = scene.transform(playerId);
        const auto* finalCameraTransform = scene.transform(primaryCameraId);
        if (!finalPlayerTransform || !finalCameraTransform) {
            scripts.stop();
            return fail("Could not read final player/camera transforms for follow validation.");
        }
        const glm::vec3 finalPlayerPosition = finalPlayerTransform->value.position;
        const glm::vec3 finalCameraPosition = finalCameraTransform->value.position;
        cameraPositionChange = std::max(
            cameraPositionChange,
            glm::length(finalCameraPosition - initialCameraPosition));
        const glm::vec3 cameraToPlayer = finalPlayerPosition - finalCameraPosition;
        cameraFollowDistance = glm::length(cameraToPlayer);
        const float expectedYaw = std::atan2(cameraToPlayer.x, -cameraToPlayer.z);
        const float expectedPitch = std::atan2(
            cameraToPlayer.y,
            std::sqrt(cameraToPlayer.x * cameraToPlayer.x +
                      cameraToPlayer.z * cameraToPlayer.z));
        const float actualPitch = finalCameraTransform->value.rotationEuler.x;
        const float actualYaw = finalCameraTransform->value.rotationEuler.y;
        const float yawError = std::remainder(actualYaw - expectedYaw, 6.28318530718f);
        const float pitchError = actualPitch - expectedPitch;
        cameraAimError = std::sqrt(yawError * yawError + pitchError * pitchError);
        if (!std::isfinite(cameraPositionChange) || cameraPositionChange < 0.02f ||
            !std::isfinite(cameraFollowDistance) || cameraFollowDistance < 1.0f ||
            cameraFollowDistance > 10.0f ||
            !std::isfinite(cameraAimError) || cameraAimError > 0.20f) {
            scripts.stop();
            return fail("Primary camera did not demonstrably follow the moving Player and aim toward it.");
        }
        cameraFollowTested = true;

        // Exercise the production jump action and prove the player returns to
        // a grounded state instead of accepting movement-only projects.
        const auto* beforeJumpTransform = scene.transform(playerId);
        auto* jumpBody = physics.rigidBody(playerId);
        if (!beforeJumpTransform || !jumpBody || !physics.isGrounded(scene, playerId)) {
            scripts.stop();
            return fail("Player must be grounded with a physics body before jump validation.");
        }
        const float jumpStartY = beforeJumpTransform->value.position.y;
        // Remove any residual vertical contact velocity from the settling and
        // camera/movement checks so gravity or terrain response cannot masquerade
        // as a successful jump when the Lua controller ignores the jump action.
        jumpBody->velocity.y = 0.0f;
        scripts.setKeyDown("Space", true);
        if (!stepFrame()) {
            const std::string runtimeError = scripts.lastError();
            scripts.setKeyDown("Space", false);
            scripts.stop();
            return fail("Lua runtime failed while triggering the Player jump: " + runtimeError);
        }
        scripts.setKeyDown("Space", false);
        if (!std::isfinite(jumpBody->velocity.y) || jumpBody->velocity.y < 1.0f) {
            scripts.stop();
            return fail("Player did not trigger a physics-backed jump from the jump input.");
        }

        float jumpMaximumY = jumpStartY;
        bool jumpLanded = false;
        for (int frame = 0; frame < 180; ++frame) {
            if (!stepFrame()) {
                const std::string runtimeError = scripts.lastError();
                scripts.stop();
                return fail("Lua runtime failed during Player jump/landing: " + runtimeError);
            }
            const auto* current = scene.transform(playerId);
            if (!current) {
                scripts.stop();
                return fail("Player transform disappeared during jump validation.");
            }
            jumpMaximumY = std::max(jumpMaximumY, current->value.position.y);
            if (physics.isGrounded(scene, playerId)) {
                jumpLanded = true;
                break;
            }
        }
        const float jumpHeight = jumpMaximumY - jumpStartY;
        if (!std::isfinite(jumpHeight) || jumpHeight < 0.15f || !jumpLanded) {
            scripts.stop();
            return fail("Player did not demonstrate a complete physics-backed jump and landing.");
        }
        jumpTested = true;

        // If the generated project includes the survival combat slice, exercise
        // its production Player/Enemy Lua scripts with a deterministic nearby target.
        const auto findNamedEntity = [&](const std::string& expectedName) {
            for (const aige::EntityId id : scene.entities()) {
                const auto* entityName = scene.name(id);
                if (entityName && entityName->value == expectedName) return id;
            }
            return aige::InvalidEntity;
        };
        const aige::EntityId enemyId = findNamedEntity("ForestEnemy");
        if (enemyId != aige::InvalidEntity) {
            auto* enemyHealth = scene.health(enemyId);
            const auto* playerHealth = scene.health(playerId);
            auto* enemyTransform = scene.transform(enemyId);
            const auto* playerTransform = scene.transform(playerId);
            if (!enemyHealth || !playerHealth || !enemyTransform || !playerTransform ||
                enemyHealth->current <= 0.0f || playerHealth->current <= 0.0f) {
                scripts.stop();
                return fail("Survival combat validation requires living Player and ForestEnemy health components.");
            }
            enemyTransform->value.position = playerTransform->value.position +
                glm::vec3(0.0f, 0.0f, 1.0f);
            const float enemyHealthBefore = enemyHealth->current;
            scripts.setMouseButtonDown("Left", true);
            if (!stepFrame()) {
                const std::string runtimeError = scripts.lastError();
                scripts.setMouseButtonDown("Left", false);
                scripts.stop();
                return fail("Lua runtime failed during survival combat validation: " + runtimeError);
            }
            scripts.setMouseButtonDown("Left", false);
            scripts.endInputFrame();
            if (!(enemyHealth->current < enemyHealthBefore)) {
                scripts.stop();
                return fail("Player attack input did not damage the nearby ForestEnemy.");
            }
            combatTested = true;
        }

        // Validate a real interaction callback and inventory transfer when a
        // generated WoodResource is present; the callback must disable it after pickup.
        const aige::EntityId resourceId = findNamedEntity("WoodResource");
        if (resourceId != aige::InvalidEntity) {
            auto* resourceTransform = scene.transform(resourceId);
            const auto* playerTransform = scene.transform(playerId);
            const auto* resourceInteractable = scene.interactable(resourceId);
            if (!resourceTransform || !playerTransform || !resourceInteractable ||
                !resourceInteractable->enabled) {
                scripts.stop();
                return fail("Survival gathering validation requires an enabled WoodResource interactable.");
            }
            resourceTransform->value.position = playerTransform->value.position +
                glm::vec3(0.5f, 0.0f, 0.0f);
            aige::EntityId collectedTarget = aige::InvalidEntity;
            if (!scripts.interactNearest(scene, playerId, &collectedTarget) ||
                collectedTarget != resourceId) {
                scripts.stop();
                return fail("Player could not interact with the nearby WoodResource.");
            }
            const auto* inventory = scene.inventory(playerId);
            const bool hasWood = inventory && std::any_of(
                inventory->stacks.begin(), inventory->stacks.end(),
                [](const aige::InventoryStack& stack) {
                    return stack.itemId == "wood" && stack.quantity > 0;
                });
            const auto* afterPickup = scene.interactable(resourceId);
            if (!hasWood || !afterPickup || afterPickup->enabled) {
                scripts.stop();
                return fail("WoodResource interaction did not award wood and disable the collected resource.");
            }
            if (scripts.interact(scene, resourceId, playerId)) {
                scripts.stop();
                return fail("Collected WoodResource remained interactable and could be harvested twice.");
            }
            resourcePickupTested = true;
        }
    }

    while (framesExecuted < frames) {
        if (!stepFrame()) {
            const std::string runtimeError = scripts.lastError();
            scripts.stop();
            return fail("Lua runtime failed at frame " + std::to_string(framesExecuted) +
                        ": " + runtimeError);
        }
    }

    scripts.stop();
    std::cout << "{\"status\":\"passed\",\"project\":\"" << jsonEscape(project.name())
              << "\",\"scene\":\"" << jsonEscape(project.defaultScene())
              << "\",\"entity_count\":" << scene.entities().size()
              << ",\"script_count\":" << scriptsFound
              << ",\"mesh_assets_verified\":" << meshAssetsVerified
              << ",\"texture_assets_verified\":" << textureAssetsVerified
              << ",\"physics_body_count\":" << physicsBodies
              << ",\"primary_camera_count\":" << primaryCameraCount
              << ",\"camera_script_count\":" << cameraScriptCount
              << ",\"camera_follow_tested\":" << (cameraFollowTested ? "true" : "false")
              << ",\"jump_tested\":" << (jumpTested ? "true" : "false")
              << ",\"combat_tested\":" << (combatTested ? "true" : "false")
              << ",\"resource_pickup_tested\":" << (resourcePickupTested ? "true" : "false")
              << ",\"camera_follow_distance\":" << cameraFollowDistance
              << ",\"camera_position_change\":" << cameraPositionChange
              << ",\"camera_aim_error\":" << cameraAimError
              << ",\"directional_light_count\":" << directionalLightCount
              << ",\"player_physics_verified\":true"
              << ",\"player_grounded_after_settle\":true"
              << ",\"frames_executed\":" << framesExecuted
              << ",\"player_movement_tested\":" << (movementTested ? "true" : "false")
              << ",\"wasd_tested\":" << (wasdTested ? "true" : "false")
              << ",\"movement_w\":" << movementW
              << ",\"movement_s\":" << movementS
              << ",\"movement_a\":" << movementA
              << ",\"movement_d\":" << movementD
              << ",\"player_movement_distance\":" << playerMovement
              << ",\"project_under_test\":true}\n";
    return 0;
}
