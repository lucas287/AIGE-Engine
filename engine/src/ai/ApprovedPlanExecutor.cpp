#include "aige/ai/ApprovedPlanExecutor.hpp"
#include "aige/terrain/Heightfield.hpp"
#include "aige/ai/ConstructionPlacement.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace aige {
namespace {
bool buildTargetMap(const Scene& scene,
                    const std::vector<ApprovedPlanAction>& actions,
                    std::unordered_map<std::string, EntityId>& targets,
                    std::string& error) {
    std::unordered_set<std::string> plannedNames;
    std::unordered_set<std::string> plannedTerrains;
    for (const EntityId id : scene.entities()) {
        if (const NameComponent* entityName = scene.name(id)) {
            if (targets.contains(entityName->value)) targets[entityName->value] = InvalidEntity;
            else targets.emplace(entityName->value, id);
        }
    }
    for (const auto& action : actions) {
        if (action.type == "CREATE_SCENE") continue;
        if (action.type == "CREATE_ENTITY" || action.type == "CREATE_TERRAIN") {
            if (targets.contains(action.name)) {
                error = "nome de objeto duplicado ou ambiguo.";
                return false;
            }
            targets.emplace(action.name, InvalidEntity);
            plannedNames.insert(action.name);
            if (action.type == "CREATE_TERRAIN") plannedTerrains.insert(action.name);
            continue;
        }

        const auto target = targets.find(action.target);
        if (target == targets.end() ||
            (target->second == InvalidEntity && !plannedNames.contains(action.target))) {
            error = "objeto alvo inexistente, futuro ou ambiguo: " + action.target;
            return false;
        }
        if (!action.terrainTarget.empty()) {
            const auto terrain = targets.find(action.terrainTarget);
            if (terrain == targets.end()) {
                error = "terreno de referencia inexistente ou futuro: " + action.terrainTarget;
                return false;
            }
            const bool isPlannedTerrain = terrain->second == InvalidEntity &&
                plannedTerrains.contains(action.terrainTarget);
            const bool isExistingTerrain = terrain->second != InvalidEntity &&
                scene.terrain(terrain->second) != nullptr;
            if (!isPlannedTerrain && !isExistingTerrain) {
                error = "entidade de referencia nao possui terreno: " + action.terrainTarget;
                return false;
            }
        }
    }
    return true;
}

bool overlapsStaticCollider(const Scene& scene, EntityId candidateId,
                            const glm::vec3& center, const glm::vec3& halfExtents) {
    for (const EntityId otherId : scene.entities()) {
        if (otherId == candidateId) continue;
        const PhysicsComponent* physics = scene.physics(otherId);
        const TransformComponent* transform = scene.transform(otherId);
        if (!physics || !physics->body.isStatic || !transform) continue;

        const glm::vec3 otherHalf(
            physics->collider.halfExtents.x * std::abs(transform->value.scale.x),
            physics->collider.halfExtents.y * std::abs(transform->value.scale.y),
            physics->collider.halfExtents.z * std::abs(transform->value.scale.z));
        const glm::vec3 delta = center - transform->value.position;
        if (std::abs(delta.x) < halfExtents.x + otherHalf.x &&
            std::abs(delta.y) < halfExtents.y + otherHalf.y &&
            std::abs(delta.z) < halfExtents.z + otherHalf.z)
            return true;
    }
    return false;
}
}

bool approvedPlanDefinesCamera(const std::vector<ApprovedPlanAction>& actions) {
    return std::any_of(actions.begin(), actions.end(), [](const ApprovedPlanAction& action) {
        return action.type == "SET_CAMERA" ||
            (action.type == "CREATE_ENTITY" && action.name == "Main Camera");
    });
}

bool approvedPlanDefinesDirectionalLight(const std::vector<ApprovedPlanAction>& actions) {
    return std::any_of(actions.begin(), actions.end(), [](const ApprovedPlanAction& action) {
        return action.type == "SET_DIRECTIONAL_LIGHT" ||
            (action.type == "CREATE_ENTITY" && action.name == "Directional Light");
    });
}

void addDefaultSceneRigForApprovedPlan(
    Scene& scene,
    const std::vector<ApprovedPlanAction>& actions
) {
    if (!approvedPlanDefinesCamera(actions)) {
        const EntityId cameraId = scene.createEntity("Main Camera");
        if (cameraId != InvalidEntity) {
            if (TransformComponent* transform = scene.transform(cameraId)) {
                transform->value.position = glm::vec3(0.0f, 2.0f, 6.0f);
                transform->value.rotationEuler = glm::vec3(glm::radians(-18.0f), 0.0f, 0.0f);
            }
            CameraComponent camera{};
            camera.primary = true;
            scene.setCamera(cameraId, camera);
        }
    }

    if (!approvedPlanDefinesDirectionalLight(actions)) {
        const EntityId lightId = scene.createEntity("Directional Light");
        if (lightId != InvalidEntity) {
            if (TransformComponent* transform = scene.transform(lightId)) {
                transform->value.rotationEuler = glm::vec3(glm::radians(-48.0f),
                                                           glm::radians(32.0f), 0.0f);
            }
            DirectionalLightComponent light{};
            light.color = glm::vec3(1.0f, 0.95f, 0.86f);
            light.intensity = 1.25f;
            scene.setDirectionalLight(lightId, light);
        }
    }
}

bool validateApprovedPlanTargets(const Scene& scene,
                                 const std::vector<ApprovedPlanAction>& actions,
                                 std::string& error) {
    std::unordered_map<std::string, EntityId> targets;
    error.clear();
    return buildTargetMap(scene, actions, targets, error);
}

bool applyApprovedPlanActions(Scene& scene,
                              const std::vector<ApprovedPlanAction>& actions,
                              SceneSnapshot& before,
                              EntityId& lastCreated,
                              std::string& error) {
    before = scene.createSnapshot();
    lastCreated = InvalidEntity;
    error.clear();

    std::unordered_map<std::string, EntityId> targets;
    if (!buildTargetMap(scene, actions, targets, error)) return false;

    const auto fail = [&](const std::string& message) {
        scene.restoreSnapshot(before);
        error = message;
        lastCreated = InvalidEntity;
        return false;
    };

    for (const auto& action : actions) {
        if (action.type == "CREATE_SCENE") continue;
        if (action.type == "CREATE_ENTITY" || action.type == "CREATE_TERRAIN") {
            lastCreated = scene.createEntity(action.name);
            if (lastCreated == InvalidEntity)
                return fail("nao foi possivel criar todos os objetos.");
            targets[action.name] = lastCreated;
            if (action.type == "CREATE_TERRAIN") {
                TransformComponent* transform = scene.transform(lastCreated);
                if (!transform) return fail("transformacao do terreno nao aplicada.");
                transform->value.position = action.position;
                const glm::vec2 origin(
                    -0.5f * static_cast<float>(action.terrainWidth - 1) * action.terrainCellSize,
                    -0.5f * static_cast<float>(action.terrainDepth - 1) * action.terrainCellSize);
                Heightfield heightfield;
                if (!Heightfield::generate(action.terrainWidth, action.terrainDepth,
                        action.terrainCellSize, origin, action.terrainSeed,
                        action.terrainAmplitude, action.terrainFrequency,
                        action.terrainOctaves, heightfield))
                    return fail("nao foi possivel gerar o terreno.");
                TerrainComponent terrain;
                terrain.width = heightfield.width();
                terrain.depth = heightfield.depth();
                terrain.cellSize = heightfield.cellSize();
                terrain.origin = heightfield.origin();
                terrain.samples = heightfield.samples();
                if (!scene.setTerrain(lastCreated, terrain))
                    return fail("terreno procedural nao aplicado.");
            }
        } else if (action.type == "SET_TRANSFORM") {
            TransformComponent* transform = scene.transform(targets[action.target]);
            if (!transform) return fail("transformacao nao aplicada.");
            if (action.hasPosition) {
                transform->value.position = action.position;
                if (!action.terrainTarget.empty()) {
                    const auto terrainIt = targets.find(action.terrainTarget);
                    if (terrainIt == targets.end() || terrainIt->second == InvalidEntity)
                        return fail("terreno de referencia inexistente ou ambiguo.");
                    const TerrainComponent* terrain = scene.terrain(terrainIt->second);
                    const TransformComponent* terrainTransform = scene.transform(terrainIt->second);
                    if (!terrain || !terrainTransform)
                        return fail("entidade de referencia nao possui terreno.");
                    Heightfield heightfield;
                    if (!Heightfield::fromSamples(terrain->width, terrain->depth,
                            terrain->cellSize, terrain->origin, terrain->samples, heightfield))
                        return fail("dados do terreno de referencia invalidos.");
                    const float localX = action.position.x - terrainTransform->value.position.x;
                    const float localZ = action.position.z - terrainTransform->value.position.z;
                    if (action.autoPlaceOnTerrain) {
                        const PhysicsComponent* candidatePhysics = scene.physics(targets[action.target]);
                        const float halfHeight = candidatePhysics
                            ? candidatePhysics->collider.halfExtents.y *
                              std::abs(transform->value.scale.y)
                            : 0.5f * std::abs(transform->value.scale.y);
                        std::vector<ConstructionPlacementObstacle> obstacles;
                        obstacles.reserve(scene.entities().size());
                        for (const EntityId otherId : scene.entities()) {
                            if (otherId == targets[action.target]) continue;
                            const PhysicsComponent* otherPhysics = scene.physics(otherId);
                            const TransformComponent* otherTransform = scene.transform(otherId);
                            if (!otherPhysics || !otherPhysics->body.isStatic || !otherTransform)
                                continue;
                            ConstructionPlacementObstacle obstacle;
                            obstacle.center = otherTransform->value.position;
                            obstacle.halfExtents = glm::vec3(
                                otherPhysics->collider.halfExtents.x * std::abs(otherTransform->value.scale.x),
                                otherPhysics->collider.halfExtents.y * std::abs(otherTransform->value.scale.y),
                                otherPhysics->collider.halfExtents.z * std::abs(otherTransform->value.scale.z));
                            obstacle.isStatic = true;
                            obstacles.push_back(obstacle);
                        }
                        ConstructionPlacementRequest placementRequest;
                        placementRequest.requestedPosition = action.position;
                        placementRequest.terrainWorldPosition = terrainTransform->value.position;
                        placementRequest.footprintHalfWidth = action.terrainFootprintHalfWidth;
                        placementRequest.footprintHalfDepth = action.terrainFootprintHalfDepth;
                        placementRequest.colliderHalfHeight = halfHeight;
                        placementRequest.maximumSlopeDegrees = action.terrainMaxSlopeDegrees;
                        placementRequest.maximumHeightVariation = action.terrainMaxHeightVariation;
                        placementRequest.searchRadius = action.placementSearchRadius;
                        placementRequest.gridSpacing = action.placementGridSpacing;
                        placementRequest.clearanceMargin = action.placementClearance;
                        placementRequest.candidateBudget = action.placementCandidateBudget;
                        ConstructionPlacementResult placement;
                        if (!solveConstructionPlacement(heightfield, obstacles,
                                placementRequest, placement))
                            return fail("nao foi encontrada posicao valida no terreno (" +
                                        placement.reason + ", candidatos=" +
                                        std::to_string(placement.candidatesTested) + ").");
                        transform->value.position = placement.position;
                    } else {
                        float sampledHeight = 0.0f;
                        if (!heightfield.sampleHeight(localX, localZ, sampledHeight))
                            return fail("posicao solicitada esta fora dos limites do terreno.");
                        if (action.hasTerrainFootprint) {
                            HeightfieldFootprint footprint;
                            if (!heightfield.analyzeFootprint(localX, localZ,
                                    action.terrainFootprintHalfWidth,
                                    action.terrainFootprintHalfDepth, footprint))
                                return fail("area da construcao ultrapassa os limites do terreno.");
                            if (footprint.maxSlopeDegrees > action.terrainMaxSlopeDegrees)
                                return fail("inclinacao do terreno excede o limite da construcao.");
                            if (footprint.maxHeight - footprint.minHeight >
                                action.terrainMaxHeightVariation)
                                return fail("variacao de altura excede o limite da construcao.");
                        }
                        transform->value.position.y = terrainTransform->value.position.y +
                                                      sampledHeight + action.position.y;
                    }
                }
            }
            if (action.hasRotation) transform->value.rotationEuler = action.rotation;
            if (action.hasScale) transform->value.scale = action.scale;
            if (action.hasTerrainFootprint && !action.terrainTarget.empty()) {
                const PhysicsComponent* candidatePhysics = scene.physics(targets[action.target]);
                const float halfHeight = candidatePhysics
                    ? candidatePhysics->collider.halfExtents.y *
                      std::abs(transform->value.scale.y)
                    : 0.5f * std::abs(transform->value.scale.y);
                const glm::vec3 footprintHalfExtents(
                    action.terrainFootprintHalfWidth,
                    halfHeight,
                    action.terrainFootprintHalfDepth);
                if (overlapsStaticCollider(scene, targets[action.target],
                                           transform->value.position, footprintHalfExtents))
                    return fail("area da construcao sobrepoe um colisor estatico.");
            }
        } else if (action.type == "SET_MESH") {
            if (!scene.setMesh(targets[action.target], action.scriptPath))
                return fail("modelo OBJ nao aplicado.");
        } else if (action.type == "SET_MATERIAL") {
            MaterialComponent material = scene.material(targets[action.target])
                ? *scene.material(targets[action.target]) : MaterialComponent{};
            material.baseColor = action.baseColor;
            material.roughness = action.roughness;
            material.metallic = action.metallic;
            if (!scene.setMaterial(targets[action.target], material))
                return fail("material nao aplicado.");
        } else if (action.type == "SET_PHYSICS") {
            PhysicsComponent physics = scene.physics(targets[action.target])
                ? *scene.physics(targets[action.target]) : PhysicsComponent{};
            physics.collider.halfExtents = action.physicsHalfExtents;
            physics.body.mass = action.physicsMass;
            physics.body.restitution = action.physicsRestitution;
            physics.body.velocity = glm::vec3(0.0f);
            physics.body.useGravity = action.physicsUseGravity;
            physics.body.isStatic = action.physicsIsStatic;
            physics.isRamp = false;
            if (!scene.setPhysics(targets[action.target], physics))
                return fail("corpo fisico nao aplicado.");
        } else if (action.type == "SET_CAMERA") {
            CameraComponent camera = scene.camera(targets[action.target])
                ? *scene.camera(targets[action.target]) : CameraComponent{};
            camera.verticalFovDegrees = action.fovDegrees;
            camera.nearPlane = action.nearPlane;
            camera.farPlane = action.farPlane;
            camera.primary = action.primaryCamera;
            if (!scene.setCamera(targets[action.target], camera))
                return fail("camera nao aplicada.");
            if (camera.primary) {
                for (const EntityId id : scene.entities()) {
                    if (id == targets[action.target]) continue;
                    const CameraComponent* other = scene.camera(id);
                    if (other && other->primary) {
                        CameraComponent nonPrimary = *other;
                        nonPrimary.primary = false;
                        if (!scene.setCamera(id, nonPrimary))
                            return fail("nao foi possivel definir a camera principal.");
                    }
                }
            }
        } else if (action.type == "SET_INTERACTABLE") {
            InteractableComponent interactable = scene.interactable(targets[action.target])
                ? *scene.interactable(targets[action.target]) : InteractableComponent{};
            interactable.enabled = action.interactableEnabled;
            interactable.prompt = action.interactablePrompt;
            interactable.maxDistance = action.interactableMaxDistance;
            if (!scene.setInteractable(targets[action.target], interactable))
                return fail("componente interativo nao aplicado.");
        } else if (action.type == "SET_HEALTH") {
            HealthComponent health;
            health.current = action.healthCurrent;
            health.maximum = action.healthMaximum;
            if (!scene.setHealth(targets[action.target], health))
                return fail("componente de vida nao aplicado.");
        } else if (action.type == "SET_DIRECTIONAL_LIGHT") {
            DirectionalLightComponent light = scene.directionalLight(targets[action.target])
                ? *scene.directionalLight(targets[action.target]) : DirectionalLightComponent{};
            light.color = action.lightColor;
            light.intensity = action.lightIntensity;
            if (!scene.setDirectionalLight(targets[action.target], light))
                return fail("luz direcional nao aplicada.");
        } else if (action.type == "ATTACH_LUA_SCRIPT" || action.type == "UPDATE_LUA_SCRIPT") {
            if (!scene.setScript(targets[action.target], ScriptComponent{action.scriptPath, true}))
                return fail("nao foi possivel anexar o script.");
        }
    }
    return true;
}

} // namespace aige
