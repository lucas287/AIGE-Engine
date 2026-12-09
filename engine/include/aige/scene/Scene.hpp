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
};

struct SceneSnapshot {
    EntityId nextId{1};
    std::vector<SceneSnapshotEntity> entities;
};

class Scene {
public:
    EntityId createEntity(const std::string& name);
    bool destroyEntity(EntityId id);
    bool renameEntity(EntityId id, const std::string& newName);
    bool exists(EntityId id) const;
    std::vector<EntityId> entities() const;
    TransformComponent* transform(EntityId id);
    const TransformComponent* transform(EntityId id) const;
    const NameComponent* name(EntityId id) const;

    bool saveToFile(const std::string& path) const;
    bool loadFromFile(const std::string& path);

    SceneSnapshot createSnapshot() const;
    bool restoreSnapshot(const SceneSnapshot& snapshot);

private:
    EntityId nextId_{1};
    std::vector<EntityId> alive_;
    std::unordered_map<EntityId, NameComponent> names_;
    std::unordered_map<EntityId, TransformComponent> transforms_;
};
}
