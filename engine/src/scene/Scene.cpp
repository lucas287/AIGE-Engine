#include "aige/scene/Scene.hpp"
#include <algorithm>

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
bool Scene::exists(EntityId id) const {
    return std::find(alive_.begin(), alive_.end(), id) != alive_.end();
}
std::vector<EntityId> Scene::entities() const { return alive_; }
TransformComponent* Scene::transform(EntityId id) {
    auto it = transforms_.find(id);
    return it == transforms_.end() ? nullptr : &it->second;
}
const NameComponent* Scene::name(EntityId id) const {
    auto it = names_.find(id);
    return it == names_.end() ? nullptr : &it->second;
}
}
