#include "aige/scene/Scene.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <system_error>
#include <utility>
#include <unordered_set>

namespace aige {
namespace {

bool validName(const std::string& value) {
    if (value.empty() || value.size() > 127) return false;
    return !std::all_of(value.begin(), value.end(),
        [](unsigned char ch) { return std::isspace(ch) != 0; });
}

bool validMeshAssetPath(const std::string& value) {
    if (value.empty()) return true;
    const std::filesystem::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) return false;
    for (const auto& part : path) {
        if (part == ".." || part == ".") return false;
    }
    return true;
}

bool validScriptAssetPath(const std::string& value) {
    if (value.empty()) return false;
    const std::filesystem::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory() ||
        path.extension() != ".lua") return false;
    for (const auto& part : path) {
        if (part == ".." || part == ".") return false;
    }
    return true;
}

bool validMaterialTexturePath(const std::string& value) {
    if (value.empty()) return true;
    const std::filesystem::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) return false;
    for (const auto& part : path) {
        if (part == ".." || part == ".") return false;
    }
    return true;
}

bool validMaterial(const MaterialComponent& value) {
    const auto colorValid = [](float component) {
        return std::isfinite(component) && component >= 0.0f && component <= 1.0f;
    };
    return colorValid(value.baseColor.r) && colorValid(value.baseColor.g) &&
           colorValid(value.baseColor.b) && std::isfinite(value.roughness) &&
           value.roughness >= 0.04f && value.roughness <= 1.0f &&
           std::isfinite(value.metallic) && value.metallic >= 0.0f && value.metallic <= 1.0f &&
           validMaterialTexturePath(value.texturePath);
}

bool validPhysics(const PhysicsComponent& value) {
    const auto finiteVec3 = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    return finiteVec3(value.collider.halfExtents) &&
           value.collider.halfExtents.x > 0.0f &&
           value.collider.halfExtents.y > 0.0f &&
           value.collider.halfExtents.z > 0.0f &&
           std::isfinite(value.body.mass) &&
           (value.body.isStatic || value.body.mass > 0.0f) &&
           std::isfinite(value.body.restitution) &&
           value.body.restitution >= 0.0f && value.body.restitution <= 1.0f &&
           finiteVec3(value.body.velocity) &&
           (!value.isRamp || value.body.isStatic) &&
           (value.rampRiseAxis == RampAxis::X || value.rampRiseAxis == RampAxis::Z);
}

bool validCamera(const CameraComponent& value) {
    return std::isfinite(value.verticalFovDegrees) && value.verticalFovDegrees >= 1.0f &&
           value.verticalFovDegrees <= 179.0f && std::isfinite(value.nearPlane) &&
           value.nearPlane >= 0.001f && std::isfinite(value.farPlane) &&
           value.farPlane > value.nearPlane && value.farPlane <= 1000000.0f;
}

bool validDirectionalLight(const DirectionalLightComponent& value) {
    const auto validColor = [](float c) { return std::isfinite(c) && c >= 0.0f && c <= 1.0f; };
    return validColor(value.color.r) && validColor(value.color.g) && validColor(value.color.b) &&
           std::isfinite(value.intensity) && value.intensity >= 0.0f && value.intensity <= 100.0f;
}

bool finiteTransform(const Transform& value) {
    const auto finiteVec3 = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    return finiteVec3(value.position) &&
           finiteVec3(value.rotationEuler) &&
           finiteVec3(value.scale) &&
           value.scale.x > 0.0f && value.scale.y > 0.0f && value.scale.z > 0.0f;
}

bool validInteractable(const InteractableComponent& value) {
    return value.prompt.size() <= 127 &&
           !std::all_of(value.prompt.begin(), value.prompt.end(),
               [](unsigned char ch) { return std::isspace(ch) != 0; }) &&
           std::isfinite(value.maxDistance) && value.maxDistance > 0.0f &&
           value.maxDistance <= 1000.0f;
}

bool validInventory(const InventoryComponent& value) {
    if (value.stacks.size() > 32) return false;
    std::unordered_set<std::string> seen;
    for (const InventoryStack& stack : value.stacks) {
        if (stack.itemId.empty() || stack.itemId.size() > 63 || stack.quantity == 0 || stack.quantity > 9999 ||
            !std::all_of(stack.itemId.begin(), stack.itemId.end(), [](unsigned char ch) {
                return std::isalnum(ch) != 0 || ch == '_' || ch == '-';
            }) || !seen.insert(stack.itemId).second) return false;
    }
    return true;
}

bool validHealth(const HealthComponent& value) {
    return std::isfinite(value.current) && std::isfinite(value.maximum) &&
           value.maximum > 0.0f && value.maximum <= 1000000.0f &&
           value.current >= 0.0f && value.current <= value.maximum;
}

bool validTerrain(const TerrainComponent& value) {
    constexpr std::uint32_t maxDimension = 1025;
    constexpr std::uint64_t maxSamples = 1'048'576;
    if (value.width < 2 || value.depth < 2 ||
        value.width > maxDimension || value.depth > maxDimension ||
        static_cast<std::uint64_t>(value.width) * value.depth > maxSamples ||
        value.samples.size() != static_cast<std::size_t>(value.width) * value.depth ||
        !std::isfinite(value.cellSize) || value.cellSize <= 0.0f ||
        !std::isfinite(value.origin.x) || !std::isfinite(value.origin.y)) {
        return false;
    }
    const float maxX = value.origin.x + static_cast<float>(value.width - 1) * value.cellSize;
    const float maxZ = value.origin.y + static_cast<float>(value.depth - 1) * value.cellSize;
    if (!std::isfinite(maxX) || !std::isfinite(maxZ)) return false;
    return std::all_of(value.samples.begin(), value.samples.end(),
                       [](float sample) { return std::isfinite(sample); });
}

} // namespace

EntityId Scene::createEntity(const std::string& name) {
    if (!validName(name) || nextId_ == InvalidEntity ||
        nextId_ == std::numeric_limits<EntityId>::max()) {
        return InvalidEntity;
    }
    const EntityId id = nextId_++;
    alive_.push_back(id);
    names_.emplace(id, NameComponent{name});
    transforms_.emplace(id, TransformComponent{});
    return id;
}

EntityId Scene::duplicateEntity(EntityId source, const std::string& newName) {
    if (!exists(source) || !validName(newName)) return InvalidEntity;

    const TransformComponent* sourceTransform = transform(source);
    if (!sourceTransform) return InvalidEntity;
    const Transform transformCopy = sourceTransform->value;

    const MeshComponent* sourceMesh = mesh(source);
    const std::string meshCopy = sourceMesh ? sourceMesh->assetId : std::string{};
    const bool meshVisibleCopy = sourceMesh ? sourceMesh->visible : true;
    const MaterialComponent* sourceMaterial = material(source);
    const bool hasMaterialCopy = sourceMaterial != nullptr;
    const MaterialComponent materialCopy = sourceMaterial
        ? *sourceMaterial
        : MaterialComponent{};
    const PhysicsComponent* sourcePhysics = physics(source);
    const bool hasPhysicsCopy = sourcePhysics != nullptr;
    const PhysicsComponent physicsCopy = sourcePhysics ? *sourcePhysics : PhysicsComponent{};
    const ScriptComponent* sourceScript = script(source);
    const bool hasScriptCopy = sourceScript != nullptr;
    const ScriptComponent scriptCopy = sourceScript ? *sourceScript : ScriptComponent{};
    const CameraComponent* sourceCamera = camera(source);
    const bool hasCameraCopy = sourceCamera != nullptr;
    const CameraComponent cameraCopy = sourceCamera ? *sourceCamera : CameraComponent{};
    const TerrainComponent* sourceTerrain = terrain(source);
    const bool hasTerrainCopy = sourceTerrain != nullptr;
    const TerrainComponent terrainCopy = sourceTerrain ? *sourceTerrain : TerrainComponent{};
    const InteractableComponent* sourceInteractable = interactable(source);
    const bool hasInteractableCopy = sourceInteractable != nullptr;
    const InteractableComponent interactableCopy = sourceInteractable ? *sourceInteractable : InteractableComponent{};
    const InventoryComponent* sourceInventory = inventory(source);
    const bool hasInventoryCopy = sourceInventory != nullptr;
    const InventoryComponent inventoryCopy = sourceInventory ? *sourceInventory : InventoryComponent{};
    const HealthComponent* sourceHealth = health(source);
    const bool hasHealthCopy = sourceHealth != nullptr;
    const HealthComponent healthCopy = sourceHealth ? *sourceHealth : HealthComponent{};
    const DirectionalLightComponent* sourceLight = directionalLight(source);
    const bool hasLightCopy = sourceLight != nullptr;
    const DirectionalLightComponent lightCopy = sourceLight ? *sourceLight : DirectionalLightComponent{};

    const EntityId duplicate = createEntity(newName);
    if (duplicate == InvalidEntity) return InvalidEntity;

    TransformComponent* duplicateTransform = transform(duplicate);
    if (!duplicateTransform) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    duplicateTransform->value = transformCopy;
    if (!meshCopy.empty() && (!setMesh(duplicate, meshCopy) ||
                              !setMeshVisible(duplicate, meshVisibleCopy))) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasMaterialCopy && !setMaterial(duplicate, materialCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasPhysicsCopy && !setPhysics(duplicate, physicsCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasScriptCopy && !setScript(duplicate, scriptCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasCameraCopy && !setCamera(duplicate, cameraCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasTerrainCopy && !setTerrain(duplicate, terrainCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasLightCopy && !setDirectionalLight(duplicate, lightCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasInteractableCopy && !setInteractable(duplicate, interactableCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasInventoryCopy && !setInventory(duplicate, inventoryCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    if (hasHealthCopy && !setHealth(duplicate, healthCopy)) {
        destroyEntity(duplicate);
        return InvalidEntity;
    }
    return duplicate;
}

bool Scene::destroyEntity(EntityId id) {
    if (!exists(id)) return false;
    std::erase(alive_, id);
    names_.erase(id);
    transforms_.erase(id);
    meshes_.erase(id);
    materials_.erase(id);
    physics_.erase(id);
    scripts_.erase(id);
    cameras_.erase(id);
    directionalLights_.erase(id);
    terrains_.erase(id);
    interactables_.erase(id);
    inventories_.erase(id);
    health_Components_.erase(id);
    return true;
}

bool Scene::renameEntity(EntityId id, const std::string& newName) {
    if (!exists(id) || !validName(newName)) return false;
    auto it = names_.find(id);
    if (it == names_.end()) return false;
    it->second.value = newName;
    return true;
}

bool Scene::exists(EntityId id) const {
    return std::find(alive_.begin(), alive_.end(), id) != alive_.end();
}

std::vector<EntityId> Scene::entities() const { return alive_; }

SceneSnapshot Scene::createSnapshot() const {
    SceneSnapshot snapshot;
    snapshot.nextId = nextId_;
    snapshot.entities.reserve(alive_.size());
    for (const EntityId id : alive_) {
        const NameComponent* entityName = name(id);
        const TransformComponent* entityTransform = transform(id);
        if (entityName && entityTransform) {
            const MeshComponent* entityMesh = mesh(id);
            const auto* entityMaterial = material(id);
            snapshot.entities.push_back({id, entityName->value, entityTransform->value,
                                         entityMesh ? entityMesh->assetId : std::string{},
                                         entityMesh ? entityMesh->visible : true,
                                         entityMaterial ? *entityMaterial : MaterialComponent{},
                                         entityMaterial != nullptr,
                                         physics(id) ? *physics(id) : PhysicsComponent{},
                                         physics(id) != nullptr,
                                         script(id) ? *script(id) : ScriptComponent{},
                                         script(id) != nullptr,
                                         camera(id) ? *camera(id) : CameraComponent{},
                                         camera(id) != nullptr,
                                         directionalLight(id) ? *directionalLight(id) : DirectionalLightComponent{},
                                         directionalLight(id) != nullptr,
                                         terrain(id) ? *terrain(id) : TerrainComponent{},
                                         terrain(id) != nullptr,
                                         interactable(id) ? *interactable(id) : InteractableComponent{},
                                         interactable(id) != nullptr,
                                         inventory(id) ? *inventory(id) : InventoryComponent{},
                                         inventory(id) != nullptr,
                                         health(id) ? *health(id) : HealthComponent{},
                                         health(id) != nullptr});
        }
    }
    return snapshot;
}

bool Scene::restoreSnapshot(const SceneSnapshot& snapshot) {
    if (snapshot.entities.size() > 100000 || snapshot.nextId == InvalidEntity) return false;

    Scene restored;
    restored.nextId_ = snapshot.nextId;
    std::unordered_set<EntityId> seenIds;
    seenIds.reserve(snapshot.entities.size());
    for (const SceneSnapshotEntity& entity : snapshot.entities) {
        if (entity.id == InvalidEntity || entity.id >= snapshot.nextId ||
            !validName(entity.name) || !finiteTransform(entity.transform) ||
            !validMeshAssetPath(entity.meshAsset) ||
            (entity.hasMaterial && !validMaterial(entity.material)) ||
            (entity.hasPhysics && !validPhysics(entity.physics)) ||
            (entity.hasScript && !validScriptAssetPath(entity.script.assetPath)) ||
            (entity.hasCamera && !validCamera(entity.camera)) ||
            (entity.hasDirectionalLight && !validDirectionalLight(entity.directionalLight)) ||
            (entity.hasTerrain && !validTerrain(entity.terrain)) ||
            (entity.hasInteractable && !validInteractable(entity.interactable)) ||
            (entity.hasInventory && !validInventory(entity.inventory)) ||
            (entity.hasHealth && !validHealth(entity.health)) ||
            !seenIds.insert(entity.id).second) {
            return false;
        }
        restored.alive_.push_back(entity.id);
        restored.names_.emplace(entity.id, NameComponent{entity.name});
        restored.transforms_.emplace(entity.id, TransformComponent{entity.transform});
        if (!entity.meshAsset.empty())
            restored.meshes_.emplace(entity.id, MeshComponent{entity.meshAsset, entity.meshVisible});
        if (entity.hasMaterial)
            restored.materials_.emplace(entity.id, entity.material);
        if (entity.hasPhysics)
            restored.physics_.emplace(entity.id, entity.physics);
        if (entity.hasScript)
            restored.scripts_.emplace(entity.id, entity.script);
        if (entity.hasCamera)
            restored.cameras_.emplace(entity.id, entity.camera);
        if (entity.hasDirectionalLight)
            restored.directionalLights_.emplace(entity.id, entity.directionalLight);
        if (entity.hasTerrain)
            restored.terrains_.emplace(entity.id, entity.terrain);
        if (entity.hasInteractable)
            restored.interactables_.emplace(entity.id, entity.interactable);
        if (entity.hasInventory)
            restored.inventories_.emplace(entity.id, entity.inventory);
        if (entity.hasHealth)
            restored.health_Components_.emplace(entity.id, entity.health);
    }

    *this = std::move(restored);
    return true;
}

TransformComponent* Scene::transform(EntityId id) {
    auto it = transforms_.find(id);
    return it == transforms_.end() ? nullptr : &it->second;
}

const TransformComponent* Scene::transform(EntityId id) const {
    const auto it = transforms_.find(id);
    return it == transforms_.end() ? nullptr : &it->second;
}

const NameComponent* Scene::name(EntityId id) const {
    auto it = names_.find(id);
    return it == names_.end() ? nullptr : &it->second;
}

const MeshComponent* Scene::mesh(EntityId id) const {
    const auto it = meshes_.find(id);
    return it == meshes_.end() ? nullptr : &it->second;
}

bool Scene::setMesh(EntityId id, const std::string& assetPath) {
    if (!exists(id) || !validMeshAssetPath(assetPath)) return false;
    if (assetPath.empty()) {
        meshes_.erase(id);
        return true;
    }
    const auto existing = meshes_.find(id);
    const bool visible = existing == meshes_.end() ? true : existing->second.visible;
    meshes_[id] = MeshComponent{assetPath, visible};
    return true;
}

bool Scene::setMeshVisible(EntityId id, bool visible) {
    if (!exists(id)) return false;
    const auto it = meshes_.find(id);
    if (it == meshes_.end()) return false;
    it->second.visible = visible;
    return true;
}

const MaterialComponent* Scene::material(EntityId id) const {
    const auto it = materials_.find(id);
    return it == materials_.end() ? nullptr : &it->second;
}

bool Scene::setMaterial(EntityId id, const MaterialComponent& value) {
    if (!exists(id) || !validMaterial(value)) return false;
    materials_[id] = value;
    return true;
}

bool Scene::removeMaterial(EntityId id) {
    if (!exists(id)) return false;
    materials_.erase(id);
    return true;
}

const PhysicsComponent* Scene::physics(EntityId id) const {
    const auto it = physics_.find(id);
    return it == physics_.end() ? nullptr : &it->second;
}

bool Scene::setPhysics(EntityId id, const PhysicsComponent& value) {
    if (!exists(id) || !validPhysics(value)) return false;
    physics_[id] = value;
    return true;
}

bool Scene::removePhysics(EntityId id) {
    if (!exists(id)) return false;
    physics_.erase(id);
    return true;
}

const ScriptComponent* Scene::script(EntityId id) const {
    const auto it = scripts_.find(id);
    return it == scripts_.end() ? nullptr : &it->second;
}

bool Scene::setScript(EntityId id, const ScriptComponent& value) {
    if (!exists(id) || !validScriptAssetPath(value.assetPath)) return false;
    scripts_[id] = value;
    return true;
}

bool Scene::removeScript(EntityId id) {
    if (!exists(id)) return false;
    scripts_.erase(id);
    return true;
}

const CameraComponent* Scene::camera(EntityId id) const {
    const auto it = cameras_.find(id);
    return it == cameras_.end() ? nullptr : &it->second;
}

bool Scene::setCamera(EntityId id, const CameraComponent& value) {
    if (!exists(id) || !validCamera(value)) return false;
    cameras_[id] = value;
    return true;
}

bool Scene::removeCamera(EntityId id) {
    if (!exists(id)) return false;
    cameras_.erase(id);
    return true;
}

const DirectionalLightComponent* Scene::directionalLight(EntityId id) const {
    const auto it = directionalLights_.find(id);
    return it == directionalLights_.end() ? nullptr : &it->second;
}

bool Scene::setDirectionalLight(EntityId id, const DirectionalLightComponent& value) {
    if (!exists(id) || !validDirectionalLight(value)) return false;
    directionalLights_[id] = value;
    return true;
}

bool Scene::removeDirectionalLight(EntityId id) {
    if (!exists(id)) return false;
    directionalLights_.erase(id);
    return true;
}

const TerrainComponent* Scene::terrain(EntityId id) const {
    const auto it = terrains_.find(id);
    return it == terrains_.end() ? nullptr : &it->second;
}

bool Scene::setTerrain(EntityId id, const TerrainComponent& value) {
    if (!exists(id) || !validTerrain(value)) return false;
    terrains_[id] = value;
    return true;
}

bool Scene::removeTerrain(EntityId id) {
    if (!exists(id)) return false;
    terrains_.erase(id);
    return true;
}

const InteractableComponent* Scene::interactable(EntityId id) const {
    const auto it = interactables_.find(id);
    return it == interactables_.end() ? nullptr : &it->second;
}

bool Scene::setInteractable(EntityId id, const InteractableComponent& value) {
    if (!exists(id) || !validInteractable(value)) return false;
    interactables_[id] = value;
    return true;
}

bool Scene::removeInteractable(EntityId id) {
    if (!exists(id)) return false;
    interactables_.erase(id);
    return true;
}

const InventoryComponent* Scene::inventory(EntityId id) const {
    const auto it = inventories_.find(id);
    return it == inventories_.end() ? nullptr : &it->second;
}

bool Scene::setInventory(EntityId id, const InventoryComponent& value) {
    if (!exists(id) || !validInventory(value)) return false;
    inventories_[id] = value;
    return true;
}

bool Scene::removeInventory(EntityId id) {
    if (!exists(id)) return false;
    inventories_.erase(id);
    return true;
}

HealthComponent* Scene::health(EntityId id) {
    const auto it = health_Components_.find(id);
    return it == health_Components_.end() ? nullptr : &it->second;
}

const HealthComponent* Scene::health(EntityId id) const {
    const auto it = health_Components_.find(id);
    return it == health_Components_.end() ? nullptr : &it->second;
}

bool Scene::setHealth(EntityId id, const HealthComponent& value) {
    if (!exists(id) || !validHealth(value)) return false;
    health_Components_[id] = value;
    return true;
}

bool Scene::removeHealth(EntityId id) {
    if (!exists(id)) return false;
    health_Components_.erase(id);
    return true;
}

bool Scene::saveToFile(const std::string& path) const {
    if (path.empty() || alive_.size() > 100000 || nextId_ == InvalidEntity) return false;

    const std::filesystem::path filePath(path);
    std::error_code error;
    if (!filePath.parent_path().empty()) {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error) return false;
    }

    const std::filesystem::path temporaryPath = filePath.string() + ".tmp";
    const std::filesystem::path backupPath = filePath.string() + ".bak";
    {
        std::ofstream file(temporaryPath, std::ios::out | std::ios::trunc);
        if (!file.is_open()) return false;

        // Version 14 adds per-entity mesh visibility.
        file << "AIGE_SCENE 14\n";
        file << nextId_ << ' ' << alive_.size() << '\n';
        file << std::setprecision(9);

        for (const EntityId id : alive_) {
            const NameComponent* entityName = name(id);
            const TransformComponent* entityTransform = transform(id);
            if (!entityName || !entityTransform ||
                !validName(entityName->value) ||
                !finiteTransform(entityTransform->value)) {
                file.close();
                std::filesystem::remove(temporaryPath, error);
                return false;
            }

            const Transform& value = entityTransform->value;
            file << id << ' ' << std::quoted(entityName->value) << ' '
                 << value.position.x << ' ' << value.position.y << ' ' << value.position.z << ' '
                 << value.rotationEuler.x << ' ' << value.rotationEuler.y << ' ' << value.rotationEuler.z << ' '
                 << value.scale.x << ' ' << value.scale.y << ' ' << value.scale.z << ' '
                 << std::quoted(mesh(id) ? mesh(id)->assetId : std::string{})
                 << ' ' << (mesh(id) && mesh(id)->visible ? 1 : 0);
            if (const MaterialComponent* value = material(id)) {
                if (!validMaterial(*value)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << value->baseColor.r << ' ' << value->baseColor.g << ' ' << value->baseColor.b
                     << ' ' << value->roughness << ' ' << value->metallic
                     << ' ' << std::quoted(value->texturePath);
            } else {
                file << " 0";
            }
            if (const PhysicsComponent* physicsValue = physics(id)) {
                const auto& body = physicsValue->body;
                const auto& collider = physicsValue->collider;
                file << ' ' << 1 << ' ' << collider.halfExtents.x << ' ' << collider.halfExtents.y << ' ' << collider.halfExtents.z
                     << ' ' << body.mass << ' ' << body.restitution
                     << ' ' << body.velocity.x << ' ' << body.velocity.y << ' ' << body.velocity.z
                     << ' ' << (body.useGravity ? 1 : 0) << ' ' << (body.isStatic ? 1 : 0)
                     << ' ' << (physicsValue->isRamp ? 1 : 0)
                     << ' ' << static_cast<int>(physicsValue->rampRiseAxis)
                     << ' ' << (physicsValue->rampRisesTowardPositive ? 1 : 0);
            } else {
                file << " 0";
            }
            if (const ScriptComponent* scriptValue = script(id)) {
                if (!validScriptAssetPath(scriptValue->assetPath)) {
                    file.close();
                    std::filesystem::remove(temporaryPath, error);
                    return false;
                }
                file << ' ' << 1 << ' ' << std::quoted(scriptValue->assetPath)
                     << ' ' << (scriptValue->enabled ? 1 : 0);
            } else {
                file << " 0";
            }
            if (const CameraComponent* cameraValue = camera(id)) {
                if (!validCamera(*cameraValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << cameraValue->verticalFovDegrees
                     << ' ' << cameraValue->nearPlane << ' ' << cameraValue->farPlane
                     << ' ' << (cameraValue->primary ? 1 : 0);
            } else { file << " 0"; }
            if (const DirectionalLightComponent* lightValue = directionalLight(id)) {
                if (!validDirectionalLight(*lightValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << lightValue->color.r << ' ' << lightValue->color.g
                     << ' ' << lightValue->color.b << ' ' << lightValue->intensity;
            } else { file << " 0"; }
            if (const TerrainComponent* terrainValue = terrain(id)) {
                if (!validTerrain(*terrainValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << terrainValue->width << ' ' << terrainValue->depth
                     << ' ' << terrainValue->cellSize << ' ' << terrainValue->origin.x
                     << ' ' << terrainValue->origin.y << ' ' << terrainValue->samples.size();
                for (const float sample : terrainValue->samples) file << ' ' << sample;
            } else { file << " 0"; }
            if (const InteractableComponent* interactableValue = interactable(id)) {
                if (!validInteractable(*interactableValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << (interactableValue->enabled ? 1 : 0)
                     << ' ' << std::quoted(interactableValue->prompt)
                     << ' ' << interactableValue->maxDistance;
            } else { file << " 0"; }
            if (const InventoryComponent* inventoryValue = inventory(id)) {
                if (!validInventory(*inventoryValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << inventoryValue->stacks.size();
                for (const InventoryStack& stack : inventoryValue->stacks)
                    file << ' ' << std::quoted(stack.itemId) << ' ' << stack.quantity;
            } else { file << " 0"; }
            if (const HealthComponent* healthValue = health(id)) {
                if (!validHealth(*healthValue)) { file.close(); std::filesystem::remove(temporaryPath, error); return false; }
                file << ' ' << 1 << ' ' << healthValue->current << ' ' << healthValue->maximum;
            } else { file << " 0"; }
            file << '\n';
        }

        file.flush();
        if (!file.good()) {
            file.close();
            std::filesystem::remove(temporaryPath, error);
            return false;
        }
    }

    // Keep the previous file recoverable if replacing it fails.
    error.clear();
    const bool hadOriginal = std::filesystem::exists(filePath, error) && !error;
    if (hadOriginal) {
        std::filesystem::remove(backupPath, error);
        error.clear();
        std::filesystem::rename(filePath, backupPath, error);
        if (error) {
            std::filesystem::remove(temporaryPath, error);
            return false;
        }
    }

    error.clear();
    std::filesystem::rename(temporaryPath, filePath, error);
    if (error) {
        if (hadOriginal) {
            std::error_code restoreError;
            std::filesystem::rename(backupPath, filePath, restoreError);
        }
        std::filesystem::remove(temporaryPath, error);
        return false;
    }

    if (hadOriginal) std::filesystem::remove(backupPath, error);
    return true;
}

bool Scene::loadFromFile(const std::string& path) {
    if (path.empty()) return false;
    std::ifstream file(path);
    if (!file.is_open()) return false;

    std::string signature;
    int version = 0;
    if (!(file >> signature >> version) || signature != "AIGE_SCENE" ||
        (version < 1 || version > 14)) {
        return false;
    }

    std::size_t count = 0;
    EntityId savedNextId = 1;
    if (version == 1) {
        if (!(file >> count) || count > 100000) return false;
    } else {
        if (!(file >> savedNextId >> count) || count > 100000 ||
            savedNextId == InvalidEntity) {
            return false;
        }
    }

    Scene loaded;
    std::unordered_set<EntityId> seenIds;
    seenIds.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        EntityId id = InvalidEntity;
        std::string entityName;
        Transform transformValue{};
        std::string meshAsset;
        int meshVisible = 1;
        MaterialComponent materialValue{};
        int hasMaterial = 0;
        PhysicsComponent physicsValue{};
        int hasPhysics = 0;
        int useGravity = 1;
        int isStatic = 0;
        int isRamp = 0;
        int rampAxis = 0;
        int rampPositive = 1;
        ScriptComponent scriptValue{};
        int hasScript = 0;
        int scriptEnabled = 1;
        CameraComponent cameraValue{};
        int hasCamera = 0;
        int cameraPrimary = 0;
        DirectionalLightComponent lightValue{};
        int hasLight = 0;
        TerrainComponent terrainValue{};
        int hasTerrain = 0;
        std::uint64_t terrainSampleCount = 0;
        InteractableComponent interactableValue{};
        int hasInteractable = 0;
        int interactableEnabled = 1;
        InventoryComponent inventoryValue{};
        int hasInventory = 0;
        std::uint64_t inventoryStackCount = 0;
        HealthComponent healthValue{};
        int hasHealth = 0;

        if (version == 1) {
            if (!(file >> std::quoted(entityName)
                      >> transformValue.position.x >> transformValue.position.y >> transformValue.position.z
                      >> transformValue.rotationEuler.x >> transformValue.rotationEuler.y >> transformValue.rotationEuler.z
                      >> transformValue.scale.x >> transformValue.scale.y >> transformValue.scale.z)) {
                return false;
            }
            id = loaded.nextId_;
        } else {
            if (!(file >> id >> std::quoted(entityName)
                      >> transformValue.position.x >> transformValue.position.y >> transformValue.position.z
                      >> transformValue.rotationEuler.x >> transformValue.rotationEuler.y >> transformValue.rotationEuler.z
                      >> transformValue.scale.x >> transformValue.scale.y >> transformValue.scale.z)) {
                return false;
            }
        }

        if (version >= 3 && !(file >> std::quoted(meshAsset))) return false;
        if (version >= 14 && (!(file >> meshVisible) || (meshVisible != 0 && meshVisible != 1))) return false;
        if (version >= 4 && (!(file >> hasMaterial) || (hasMaterial != 0 && hasMaterial != 1))) return false;
        if (version >= 4 && hasMaterial == 1 &&
            !(file >> materialValue.baseColor.r >> materialValue.baseColor.g >> materialValue.baseColor.b
                   >> materialValue.roughness >> materialValue.metallic)) return false;
        if (version >= 5 && hasMaterial == 1 && !(file >> std::quoted(materialValue.texturePath))) return false;
        if (version >= 6) {
            if (!(file >> hasPhysics) || (hasPhysics != 0 && hasPhysics != 1)) return false;
            if (hasPhysics == 1 && !(file >> physicsValue.collider.halfExtents.x >> physicsValue.collider.halfExtents.y >> physicsValue.collider.halfExtents.z
                >> physicsValue.body.mass >> physicsValue.body.restitution
                >> physicsValue.body.velocity.x >> physicsValue.body.velocity.y >> physicsValue.body.velocity.z
                >> useGravity >> isStatic)) return false;
            if (useGravity < 0 || useGravity > 1 || isStatic < 0 || isStatic > 1) return false;
            physicsValue.body.useGravity = useGravity != 0;
            physicsValue.body.isStatic = isStatic != 0;
            if (version >= 8 && hasPhysics == 1) {
                if (!(file >> isRamp >> rampAxis >> rampPositive) ||
                    (isRamp != 0 && isRamp != 1) || (rampAxis != 0 && rampAxis != 1) ||
                    (rampPositive != 0 && rampPositive != 1)) return false;
                physicsValue.isRamp = isRamp != 0;
                physicsValue.rampRiseAxis = rampAxis == 0 ? RampAxis::X : RampAxis::Z;
                physicsValue.rampRisesTowardPositive = rampPositive != 0;
            }
        }
        if (version >= 7) {
            if (!(file >> hasScript) || (hasScript != 0 && hasScript != 1)) return false;
            if (hasScript == 1 &&
                !(file >> std::quoted(scriptValue.assetPath) >> scriptEnabled)) return false;
            if (scriptEnabled != 0 && scriptEnabled != 1) return false;
            scriptValue.enabled = scriptEnabled != 0;
        }
        if (version >= 9) {
            if (!(file >> hasCamera) || (hasCamera != 0 && hasCamera != 1)) return false;
            if (hasCamera == 1 && !(file >> cameraValue.verticalFovDegrees >> cameraValue.nearPlane
                                      >> cameraValue.farPlane >> cameraPrimary)) return false;
            if (cameraPrimary != 0 && cameraPrimary != 1) return false;
            cameraValue.primary = cameraPrimary != 0;
            if (!(file >> hasLight) || (hasLight != 0 && hasLight != 1)) return false;
            if (hasLight == 1 && !(file >> lightValue.color.r >> lightValue.color.g
                                      >> lightValue.color.b >> lightValue.intensity)) return false;
        }

        if (version >= 10) {
            if (!(file >> hasTerrain) || (hasTerrain != 0 && hasTerrain != 1)) return false;
            if (hasTerrain == 1) {
                if (!(file >> terrainValue.width >> terrainValue.depth >> terrainValue.cellSize
                          >> terrainValue.origin.x >> terrainValue.origin.y >> terrainSampleCount) ||
                    terrainSampleCount > 1'048'576 ||
                    terrainSampleCount != static_cast<std::uint64_t>(terrainValue.width) * terrainValue.depth) return false;
                terrainValue.samples.resize(static_cast<std::size_t>(terrainSampleCount));
                for (float& sample : terrainValue.samples) if (!(file >> sample)) return false;
            }
        }

        if (version >= 11) {
            if (!(file >> hasInteractable) || (hasInteractable != 0 && hasInteractable != 1)) return false;
            if (hasInteractable == 1 &&
                !(file >> interactableEnabled >> std::quoted(interactableValue.prompt) >> interactableValue.maxDistance)) return false;
            if (interactableEnabled != 0 && interactableEnabled != 1) return false;
            interactableValue.enabled = interactableEnabled != 0;
        }
        if (version >= 12) {
            if (!(file >> hasInventory) || (hasInventory != 0 && hasInventory != 1)) return false;
            if (hasInventory == 1) {
                if (!(file >> inventoryStackCount) || inventoryStackCount > 32) return false;
                inventoryValue.stacks.resize(static_cast<std::size_t>(inventoryStackCount));
                for (InventoryStack& stack : inventoryValue.stacks) {
                    std::uint64_t quantity = 0;
                    if (!(file >> std::quoted(stack.itemId) >> quantity) || quantity > 9999) return false;
                    stack.quantity = static_cast<std::uint32_t>(quantity);
                }
            }
        }
        if (version >= 13) {
            if (!(file >> hasHealth) || (hasHealth != 0 && hasHealth != 1)) return false;
            if (hasHealth == 1 && !(file >> healthValue.current >> healthValue.maximum)) return false;
        }

        if (id == InvalidEntity || !validName(entityName) ||
            !finiteTransform(transformValue) || !validMeshAssetPath(meshAsset) ||
            (hasMaterial == 1 && !validMaterial(materialValue)) ||
            (hasScript == 1 && !validScriptAssetPath(scriptValue.assetPath)) ||
            (hasCamera == 1 && !validCamera(cameraValue)) ||
            (hasLight == 1 && !validDirectionalLight(lightValue)) ||
            (hasTerrain == 1 && !validTerrain(terrainValue)) ||
            (hasInteractable == 1 && !validInteractable(interactableValue)) ||
            (hasInventory == 1 && !validInventory(inventoryValue)) ||
            (hasHealth == 1 && !validHealth(healthValue)) ||
            !seenIds.insert(id).second ||
            (version >= 2 && id >= savedNextId)) {
            return false;
        }

        loaded.alive_.push_back(id);
        loaded.names_.emplace(id, NameComponent{entityName});
        loaded.transforms_.emplace(id, TransformComponent{transformValue});
        if (!meshAsset.empty()) loaded.meshes_.emplace(id, MeshComponent{meshAsset, meshVisible != 0});
        if (hasMaterial == 1) loaded.materials_.emplace(id, materialValue);
        if (hasPhysics == 1 && !loaded.setPhysics(id, physicsValue)) return false;
        if (hasScript == 1 && !loaded.setScript(id, scriptValue)) return false;
        if (hasCamera == 1 && !loaded.setCamera(id, cameraValue)) return false;
        if (hasLight == 1 && !loaded.setDirectionalLight(id, lightValue)) return false;
        if (hasTerrain == 1 && !loaded.setTerrain(id, terrainValue)) return false;
        if (hasInteractable == 1 && !loaded.setInteractable(id, interactableValue)) return false;
        if (hasInventory == 1 && !loaded.setInventory(id, inventoryValue)) return false;
        if (hasHealth == 1 && !loaded.setHealth(id, healthValue)) return false;
        if (id >= loaded.nextId_) loaded.nextId_ = id + 1;
    }

    if (version >= 2) loaded.nextId_ = savedNextId;

    // Reject truncated or malformed trailing data instead of partially accepting it.
    file >> std::ws;
    if (!file.eof()) return false;

    *this = std::move(loaded);
    return true;
}
}
