#include "aige/ai/ApprovedPlanExecutor.hpp"

#include <algorithm>
#include <unordered_map>

namespace aige {
namespace {
bool buildTargetMap(const Scene& scene,
                    const std::vector<ApprovedPlanAction>& actions,
                    std::unordered_map<std::string, EntityId>& targets,
                    std::string& error) {
    std::vector<std::string> plannedNames;
    for (const EntityId id : scene.entities()) {
        if (const NameComponent* entityName = scene.name(id)) {
            if (targets.contains(entityName->value)) targets[entityName->value] = InvalidEntity;
            else targets.emplace(entityName->value, id);
        }
    }
    for (const auto& action : actions) {
        if (action.type == "CREATE_SCENE") continue;
        if (action.type == "CREATE_ENTITY") {
            if (targets.contains(action.name)) {
                error = "nome de objeto duplicado ou ambiguo.";
                return false;
            }
            targets.emplace(action.name, InvalidEntity);
            plannedNames.push_back(action.name);
        } else {
            const auto target = targets.find(action.target);
            const bool isPlanned = std::find(plannedNames.begin(), plannedNames.end(),
                                             action.target) != plannedNames.end();
            if (target == targets.end() ||
                (target->second == InvalidEntity && !isPlanned)) {
                error = "objeto alvo inexistente ou ambiguo: " + action.target;
                return false;
            }
        }
    }
    return true;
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
        if (action.type == "CREATE_ENTITY") {
            lastCreated = scene.createEntity(action.name);
            if (lastCreated == InvalidEntity)
                return fail("nao foi possivel criar todos os objetos.");
            targets[action.name] = lastCreated;
        } else if (action.type == "SET_TRANSFORM") {
            TransformComponent* transform = scene.transform(targets[action.target]);
            if (!transform) return fail("transformacao nao aplicada.");
            if (action.hasPosition) transform->value.position = action.position;
            if (action.hasRotation) transform->value.rotationEuler = action.rotation;
            if (action.hasScale) transform->value.scale = action.scale;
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
