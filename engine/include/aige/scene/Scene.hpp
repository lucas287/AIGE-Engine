#pragma once
#include "aige/core/Types.hpp"
#include "aige/scene/Components.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace aige {

struct SceneSnapshotEntity {
    EntityId id{InvalidEntity};
    std::string name;
    Transform transform{};
    std::string meshAsset;
    bool meshVisible{true};
    MaterialComponent material{};
    bool hasMaterial{false};
    PhysicsComponent physics{};
    bool hasPhysics{false};
    ScriptComponent script{};
    bool hasScript{false};
    CameraComponent camera{};
    bool hasCamera{false};
    DirectionalLightComponent directionalLight{};
    bool hasDirectionalLight{false};
    TerrainComponent terrain{};
    bool hasTerrain{false};
    InteractableComponent interactable{};
    bool hasInteractable{false};
    InventoryComponent inventory{};
    bool hasInventory{false};
    HealthComponent health{};
    bool hasHealth{false};
};

struct SceneSnapshot {
    EntityId nextId{1};
    std::vector<SceneSnapshotEntity> entities;
};

class Scene {
public:
    EntityId createEntity(const std::string& name);
    EntityId duplicateEntity(EntityId source, const std::string& newName);
    bool destroyEntity(EntityId id);
    bool renameEntity(EntityId id, const std::string& newName);
    bool exists(EntityId id) const;
    std::vector<EntityId> entities() const;
    TransformComponent* transform(EntityId id);
    const TransformComponent* transform(EntityId id) const;
    const NameComponent* name(EntityId id) const;
    const MeshComponent* mesh(EntityId id) const;
    bool setMesh(EntityId id, const std::string& assetPath);
    bool setMeshVisible(EntityId id, bool visible);
    const MaterialComponent* material(EntityId id) const;
    bool setMaterial(EntityId id, const MaterialComponent& material);
    bool removeMaterial(EntityId id);
    const PhysicsComponent* physics(EntityId id) const;
    bool setPhysics(EntityId id, const PhysicsComponent& physics);
    bool removePhysics(EntityId id);
    const ScriptComponent* script(EntityId id) const;
    bool setScript(EntityId id, const ScriptComponent& script);
    bool removeScript(EntityId id);
    const CameraComponent* camera(EntityId id) const;
    bool setCamera(EntityId id, const CameraComponent& camera);
    bool removeCamera(EntityId id);
    const DirectionalLightComponent* directionalLight(EntityId id) const;
    bool setDirectionalLight(EntityId id, const DirectionalLightComponent& light);
    bool removeDirectionalLight(EntityId id);
    const TerrainComponent* terrain(EntityId id) const;
    bool setTerrain(EntityId id, const TerrainComponent& terrain);
    bool removeTerrain(EntityId id);
    const InteractableComponent* interactable(EntityId id) const;
    bool setInteractable(EntityId id, const InteractableComponent& interactable);
    bool removeInteractable(EntityId id);
    const InventoryComponent* inventory(EntityId id) const;
    bool setInventory(EntityId id, const InventoryComponent& inventory);
    bool removeInventory(EntityId id);
    HealthComponent* health(EntityId id);
    const HealthComponent* health(EntityId id) const;
    bool setHealth(EntityId id, const HealthComponent& health);
    bool removeHealth(EntityId id);

    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

    SceneSnapshot createSnapshot() const;
    bool restoreSnapshot(const SceneSnapshot& snapshot);

private:
    EntityId nextId_{1};
    std::vector<EntityId> alive_;
    std::unordered_map<EntityId, NameComponent> names_;
    std::unordered_map<EntityId, TransformComponent> transforms_;
    std::unordered_map<EntityId, MeshComponent> meshes_;
    std::unordered_map<EntityId, MaterialComponent> materials_;
    std::unordered_map<EntityId, PhysicsComponent> physics_;
    std::unordered_map<EntityId, ScriptComponent> scripts_;
    std::unordered_map<EntityId, CameraComponent> cameras_;
    std::unordered_map<EntityId, DirectionalLightComponent> directionalLights_;
    std::unordered_map<EntityId, TerrainComponent> terrains_;
    std::unordered_map<EntityId, InteractableComponent> interactables_;
    std::unordered_map<EntityId, InventoryComponent> inventories_;
    std::unordered_map<EntityId, HealthComponent> health_Components_;
};
}
