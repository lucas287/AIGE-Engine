#include "aige/scene/Scene.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <utility>

namespace aige {
EntityId Scene::createEntity(const std::string& name) {
    const EntityId id = nextId_++;
    alive_.push_back(id);
    names_.emplace(id, NameComponent{name});
    transforms_.emplace(id, TransformComponent{});
    return id;
}

bool Scene::destroyEntity(EntityId id) {
    if (!exists(id)) return false;
    std::erase(alive_, id);
    names_.erase(id);
    transforms_.erase(id);
    return true;
}

bool Scene::renameEntity(EntityId id, const std::string& newName) {
    if (!exists(id) || newName.empty() || newName.size() > 127) return false;
    if (std::all_of(newName.begin(), newName.end(),
                    [](unsigned char ch) { return std::isspace(ch) != 0; })) {
        return false;
    }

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
            snapshot.entities.push_back({id, entityName->value, entityTransform->value});
        }
    }
    return snapshot;
}

bool Scene::restoreSnapshot(const SceneSnapshot& snapshot) {
    if (snapshot.entities.size() > 100000 || snapshot.nextId == InvalidEntity) return false;

    Scene restored;
    restored.nextId_ = snapshot.nextId;
    for (const SceneSnapshotEntity& entity : snapshot.entities) {
        if (entity.id == InvalidEntity || entity.id >= snapshot.nextId ||
            entity.name.empty() || entity.name.size() > 127 || restored.exists(entity.id)) {
            return false;
        }
        restored.alive_.push_back(entity.id);
        restored.names_.emplace(entity.id, NameComponent{entity.name});
        restored.transforms_.emplace(entity.id, TransformComponent{entity.transform});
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

bool Scene::saveToFile(const std::string& path) const {
    const std::filesystem::path filePath(path);
    std::error_code error;
    if (!filePath.parent_path().empty()) {
        std::filesystem::create_directories(filePath.parent_path(), error);
        if (error) return false;
    }

    std::ofstream file(filePath, std::ios::out | std::ios::trunc);
    if (!file.is_open()) return false;

    file << "AIGE_SCENE 1\n";
    file << alive_.size() << '\n';
    file << std::setprecision(9);

    for (const EntityId id : alive_) {
        const NameComponent* entityName = name(id);
        const TransformComponent* entityTransform = nullptr;
        const auto transformIt = transforms_.find(id);
        if (transformIt != transforms_.end()) entityTransform = &transformIt->second;
        if (!entityName || !entityTransform) return false;

        const Transform& value = entityTransform->value;
        file << std::quoted(entityName->value) << ' '
             << value.position.x << ' ' << value.position.y << ' ' << value.position.z << ' '
             << value.rotationEuler.x << ' ' << value.rotationEuler.y << ' ' << value.rotationEuler.z << ' '
             << value.scale.x << ' ' << value.scale.y << ' ' << value.scale.z << '\n';
    }

    return file.good();
}

bool Scene::loadFromFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    std::string signature;
    int version = 0;
    std::size_t count = 0;
    if (!(file >> signature >> version) || signature != "AIGE_SCENE" || version != 1) {
        return false;
    }
    if (!(file >> count) || count > 100000) return false;

    Scene loaded;
    for (std::size_t i = 0; i < count; ++i) {
        std::string entityName;
        glm::vec3 position{0.0f};
        glm::vec3 rotation{0.0f};
        glm::vec3 scale{1.0f};

        if (!(file >> std::quoted(entityName)
                  >> position.x >> position.y >> position.z
                  >> rotation.x >> rotation.y >> rotation.z
                  >> scale.x >> scale.y >> scale.z)) {
            return false;
        }

        const EntityId id = loaded.createEntity(entityName);
        TransformComponent* component = loaded.transform(id);
        if (!component) return false;
        component->value.position = position;
        component->value.rotationEuler = rotation;
        component->value.scale = scale;
    }

    *this = std::move(loaded);
    return true;
}
}
