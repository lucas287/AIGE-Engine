#include "aige/scripting/LuaRuntime.hpp"
#include "aige/core/Log.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/physics/PhysicsWorld.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <limits>
#include <lua.hpp>

namespace aige {
namespace {
bool removeItemFromEntity(Scene& scene, EntityId entity, const char* itemId, lua_Integer quantity) {
    if (!scene.exists(entity) || !itemId || quantity <= 0 || quantity > 9999) return false;
    const std::string itemKey(itemId);
    if (itemKey.empty() || itemKey.size() > 63 ||
        !std::all_of(itemKey.begin(), itemKey.end(), [](unsigned char ch) {
            return std::isalnum(ch) != 0 || ch == '_' || ch == '-';
        })) return false;
    const InventoryComponent* current = scene.inventory(entity);
    if (!current) return false;
    InventoryComponent updated = *current;
    auto found = std::find_if(updated.stacks.begin(), updated.stacks.end(),
        [&itemKey](const InventoryStack& stack) { return stack.itemId == itemKey; });
    if (found == updated.stacks.end() || found->quantity < static_cast<std::uint32_t>(quantity))
        return false;
    found->quantity -= static_cast<std::uint32_t>(quantity);
    if (found->quantity == 0) updated.stacks.erase(found);
    if (updated.stacks.empty()) return scene.removeInventory(entity);
    return scene.setInventory(entity, updated);
}
bool addItemToEntity(Scene& scene, EntityId entity, const char* itemId, lua_Integer quantity) {
    if (!scene.exists(entity) || !itemId || quantity <= 0 || quantity > 9999) return false;
    const std::string itemKey(itemId);
    if (itemKey.empty() || itemKey.size() > 63 ||
        !std::all_of(itemKey.begin(), itemKey.end(), [](unsigned char ch) {
            return std::isalnum(ch) != 0 || ch == '_' || ch == '-';
        })) return false;
    InventoryComponent updated = scene.inventory(entity) ? *scene.inventory(entity) : InventoryComponent{};
    auto found = std::find_if(updated.stacks.begin(), updated.stacks.end(),
        [&itemKey](const InventoryStack& stack) { return stack.itemId == itemKey; });
    if (found == updated.stacks.end()) {
        if (updated.stacks.size() >= 32) return false;
        updated.stacks.push_back({itemKey, static_cast<std::uint32_t>(quantity)});
    } else {
        if (found->quantity > 9999u - static_cast<std::uint32_t>(quantity)) return false;
        found->quantity += static_cast<std::uint32_t>(quantity);
    }
    return scene.setInventory(entity, updated);
}
LuaRuntime* runtimeFromLua(lua_State* state) {
    return static_cast<LuaRuntime*>(lua_touserdata(state, lua_upvalueindex(1)));
}
std::string normalizeKey(const char* key) {
    std::string normalized;
    if (!key) return normalized;
    for (unsigned char ch : std::string(key)) {
        if (std::isalnum(ch)) normalized.push_back(static_cast<char>(std::tolower(ch)));
    }
    return normalized;
}
std::string normalizeControl(const char* control) {
    if (!control) return {};
    std::string value(control);
    std::string prefix = "key:";
    if (value.size() >= 6) {
        std::string possiblePrefix = value.substr(0, 6);
        for (char& ch : possiblePrefix) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (possiblePrefix == "mouse:") {
            prefix = "mouse:";
            value.erase(0, 6);
        }
    }
    if (prefix == "key:" && value.size() >= 4) {
        std::string possiblePrefix = value.substr(0, 4);
        for (char& ch : possiblePrefix) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (possiblePrefix == "key:") value.erase(0, 4);
    }
    const std::string normalized = normalizeKey(value.c_str());
    return normalized.empty() ? std::string{} : prefix + normalized;
}
}


LuaRuntime::~LuaRuntime() {
    if (state_) {
        lua_close(state_);
        state_ = nullptr;
    }
}


bool LuaRuntime::bindEntity(Scene& scene, EntityId entity) {
    if (!state_ || !scene.exists(entity) || !scene.transform(entity)) {
        lastError_ = "Cannot bind Lua runtime to an invalid scene entity.";
        return false;
    }
    boundScene_ = &scene;
    boundEntity_ = entity;

    lua_newtable(state_);
    const auto addFunction = [this](const char* name, lua_CFunction function) {
        lua_pushlightuserdata(state_, this);
        lua_pushcclosure(state_, function, 1);
        lua_setfield(state_, -2, name);
    };
    addFunction("get_name", &LuaRuntime::luaGetName);
    addFunction("get_position", &LuaRuntime::luaGetPosition);
    addFunction("get_position_by_name", &LuaRuntime::luaGetPositionByName);
    addFunction("find_nearest_mesh_entity", &LuaRuntime::luaFindNearestMeshEntity);
    addFunction("find_nearest_health_entity", &LuaRuntime::luaFindNearestHealthEntity);
    addFunction("find_nearest_interactable", &LuaRuntime::luaFindNearestInteractable);
    addFunction("add_item", &LuaRuntime::luaAddItem);
    addFunction("remove_item", &LuaRuntime::luaRemoveItem);
    addFunction("add_item_to", &LuaRuntime::luaAddItemTo);
    addFunction("get_item_count", &LuaRuntime::luaGetItemCount);
    addFunction("has_health", &LuaRuntime::luaHasHealth);
    addFunction("get_health", &LuaRuntime::luaGetHealth);
    addFunction("get_max_health", &LuaRuntime::luaGetMaxHealth);
    addFunction("damage", &LuaRuntime::luaDamage);
    addFunction("damage_entity", &LuaRuntime::luaDamageEntity);
    addFunction("heal", &LuaRuntime::luaHeal);
    addFunction("set_position", &LuaRuntime::luaSetPosition);
    addFunction("set_mesh_visible", &LuaRuntime::luaSetMeshVisible);
    addFunction("set_interactable_enabled", &LuaRuntime::luaSetInteractableEnabled);
    addFunction("set_rotation_by_name", &LuaRuntime::luaSetRotationByName);
    addFunction("get_rotation", &LuaRuntime::luaGetRotation);
    addFunction("set_rotation", &LuaRuntime::luaSetRotation);
    addFunction("get_scale", &LuaRuntime::luaGetScale);
    addFunction("set_scale", &LuaRuntime::luaSetScale);
    addFunction("translate", &LuaRuntime::luaTranslate);
    lua_setglobal(state_, "entity");

    lastError_.clear();
    return true;
}

void LuaRuntime::bindPhysicsWorld(PhysicsWorld& physicsWorld) {
    if (!state_ || !boundScene_ || boundEntity_ == InvalidEntity) return;
    physicsWorld_ = &physicsWorld;
    lua_newtable(state_);
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaIsGrounded, 1);
    lua_setfield(state_, -2, "is_grounded");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaJump, 1);
    lua_setfield(state_, -2, "jump");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaMoveCharacter, 1);
    lua_setfield(state_, -2, "move_character");
    lua_setglobal(state_, "physics");
}

int LuaRuntime::luaIsGrounded(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const bool grounded = runtime && runtime->physicsWorld_ && runtime->boundScene_ &&
        runtime->physicsWorld_->isGrounded(*runtime->boundScene_, runtime->boundEntity_);
    lua_pushboolean(state, grounded);
    return 1;
}

int LuaRuntime::luaMoveCharacter(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const float x = static_cast<float>(luaL_checknumber(state, 1));
    const float z = static_cast<float>(luaL_checknumber(state, 2));
    if (!std::isfinite(x) || !std::isfinite(z))
        return luaL_error(state, "character movement must be finite");
    const bool moved = runtime && runtime->physicsWorld_ && runtime->boundScene_ &&
        runtime->physicsWorld_->moveCharacter(*runtime->boundScene_, runtime->boundEntity_,
                                               {x, 0.0f, z});
    lua_pushboolean(state, moved);
    return 1;
}

int LuaRuntime::luaJump(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const float upwardSpeed = static_cast<float>(luaL_checknumber(state, 1));
    if (!std::isfinite(upwardSpeed) || upwardSpeed <= 0.0f)
        return luaL_error(state, "jump speed must be finite and greater than zero");
    const bool jumped = runtime && runtime->physicsWorld_ && runtime->boundScene_ &&
        runtime->physicsWorld_->jump(*runtime->boundScene_, runtime->boundEntity_, upwardSpeed);
    if (jumped) {
        const RigidBody* body = runtime->physicsWorld_->rigidBody(runtime->boundEntity_);
        const PhysicsComponent* stored = runtime->boundScene_->physics(runtime->boundEntity_);
        if (body && stored) {
            PhysicsComponent updated = *stored;
            updated.body.velocity = body->velocity;
            runtime->boundScene_->setPhysics(runtime->boundEntity_, updated);
        }
    }
    lua_pushboolean(state, jumped);
    return 1;
}

int LuaRuntime::luaGetName(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    if (!runtime || !runtime->boundScene_)
        return luaL_error(state, "scene is not bound to this Lua runtime");
    const NameComponent* component = runtime->boundScene_->name(runtime->boundEntity_);
    if (!component)
        return luaL_error(state, "bound entity has no name");
    lua_pushlstring(state, component->value.data(), component->value.size());
    return 1;
}

int LuaRuntime::luaGetPosition(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const auto& v = component->value.position;
    lua_pushnumber(state, v.x); lua_pushnumber(state, v.y); lua_pushnumber(state, v.z);
    return 3;
}

int LuaRuntime::luaGetPositionByName(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* requestedName = luaL_checkstring(state, 1);
    if (!runtime || !runtime->boundScene_)
        return luaL_error(state, "scene is not bound to this Lua runtime");

    EntityId match = InvalidEntity;
    for (const EntityId id : runtime->boundScene_->entities()) {
        const NameComponent* name = runtime->boundScene_->name(id);
        if (!name || name->value != requestedName) continue;
        if (match != InvalidEntity)
            return luaL_error(state, "entity name is ambiguous: %s", requestedName);
        match = id;
    }
    if (match == InvalidEntity)
        return luaL_error(state, "entity not found: %s", requestedName);

    const TransformComponent* transform = runtime->boundScene_->transform(match);
    if (!transform) return luaL_error(state, "entity has no transform: %s", requestedName);
    const glm::vec3& position = transform->value.position;
    lua_pushnumber(state, position.x);
    lua_pushnumber(state, position.y);
    lua_pushnumber(state, position.z);
    return 3;
}

int LuaRuntime::luaAddItem(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* itemId = lua_tostring(state, 1);
    const lua_Integer quantity = lua_tointeger(state, 2);
    const bool added = runtime && runtime->boundScene_ &&
        runtime->boundScene_->exists(runtime->boundEntity_) &&
        addItemToEntity(*runtime->boundScene_, runtime->boundEntity_, itemId, quantity);
    lua_pushboolean(state, added);
    return 1;
}

int LuaRuntime::luaRemoveItem(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* itemId = lua_tostring(state, 1);
    const lua_Integer quantity = lua_tointeger(state, 2);
    const bool removed = runtime && runtime->boundScene_ &&
        runtime->boundScene_->exists(runtime->boundEntity_) &&
        removeItemFromEntity(*runtime->boundScene_, runtime->boundEntity_, itemId, quantity);
    lua_pushboolean(state, removed);
    return 1;
}

int LuaRuntime::luaAddItemTo(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const lua_Integer entityValue = lua_tointeger(state, 1);
    const char* itemId = lua_tostring(state, 2);
    const lua_Integer quantity = lua_tointeger(state, 3);
    if (!runtime || !runtime->boundScene_ || entityValue <= 0 ||
        static_cast<unsigned long long>(entityValue) >
            static_cast<unsigned long long>(std::numeric_limits<EntityId>::max())) {
        lua_pushboolean(state, false);
        return 1;
    }
    lua_pushboolean(state, addItemToEntity(*runtime->boundScene_,
        static_cast<EntityId>(entityValue), itemId, quantity));
    return 1;
}

int LuaRuntime::luaGetItemCount(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* itemId = luaL_checkstring(state, 1);
    const InventoryComponent* value = runtime && runtime->boundScene_
        ? runtime->boundScene_->inventory(runtime->boundEntity_) : nullptr;
    std::uint32_t quantity = 0;
    if (value) {
        const auto found = std::find_if(value->stacks.begin(), value->stacks.end(),
            [itemId](const InventoryStack& stack) { return stack.itemId == itemId; });
        if (found != value->stacks.end()) quantity = found->quantity;
    }
    lua_pushinteger(state, static_cast<lua_Integer>(quantity));
    return 1;
}

int LuaRuntime::luaHasHealth(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const bool hasHealth = runtime && runtime->boundScene_ &&
        runtime->boundScene_->health(runtime->boundEntity_) != nullptr;
    lua_pushboolean(state, hasHealth);
    return 1;
}

int LuaRuntime::luaGetHealth(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const HealthComponent* value = runtime && runtime->boundScene_
        ? runtime->boundScene_->health(runtime->boundEntity_) : nullptr;
    lua_pushnumber(state, value ? value->current : 0.0);
    return 1;
}

int LuaRuntime::luaGetMaxHealth(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const HealthComponent* value = runtime && runtime->boundScene_
        ? runtime->boundScene_->health(runtime->boundEntity_) : nullptr;
    lua_pushnumber(state, value ? value->maximum : 0.0);
    return 1;
}

int LuaRuntime::luaDamage(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const double amount = luaL_checknumber(state, 1);
    auto* value = runtime && runtime->boundScene_
        ? runtime->boundScene_->health(runtime->boundEntity_) : nullptr;
    if (!value || !std::isfinite(amount) || amount <= 0.0 || amount > 1000000.0) { lua_pushnumber(state, 0.0); return 1; }
    const float applied = std::min(value->current, static_cast<float>(amount));
    value->current -= applied;
    lua_pushnumber(state, applied);
    return 1;
}

int LuaRuntime::luaDamageEntity(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const lua_Integer targetValue = luaL_checkinteger(state, 1);
    const double amount = luaL_checknumber(state, 2);
    if (!runtime || !runtime->boundScene_ || targetValue <= 0 ||
        targetValue > static_cast<lua_Integer>(std::numeric_limits<EntityId>::max()) ||
        !std::isfinite(amount) || amount <= 0.0 || amount > 1000000.0) {
        lua_pushnumber(state, 0.0);
        return 1;
    }
    const EntityId target = static_cast<EntityId>(targetValue);
    if (target == runtime->boundEntity_ || !runtime->boundScene_->exists(target)) {
        lua_pushnumber(state, 0.0);
        return 1;
    }
    HealthComponent* health = runtime->boundScene_->health(target);
    if (!health) {
        lua_pushnumber(state, 0.0);
        return 1;
    }
    const float applied = std::min(health->current, static_cast<float>(amount));
    health->current -= applied;
    lua_pushnumber(state, applied);
    return 1;
}

int LuaRuntime::luaHeal(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const double amount = luaL_checknumber(state, 1);
    auto* value = runtime && runtime->boundScene_
        ? runtime->boundScene_->health(runtime->boundEntity_) : nullptr;
    if (!value || !std::isfinite(amount) || amount <= 0.0 || amount > 1000000.0) { lua_pushnumber(state, 0.0); return 1; }
    const float applied = std::min(value->maximum - value->current, static_cast<float>(amount));
    value->current += applied;
    lua_pushnumber(state, applied);
    return 1;
}

int LuaRuntime::luaFindNearestMeshEntity(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const double maxDistanceValue = luaL_checknumber(state, 1);
    if (!std::isfinite(maxDistanceValue) || maxDistanceValue <= 0.0 ||
        maxDistanceValue > 1000000.0)
        return luaL_error(state, "interaction distance must be finite and between 0 and 1000000");

    if (!runtime || !runtime->boundScene_ || runtime->boundEntity_ == InvalidEntity) {
        lua_pushnil(state);
        lua_pushnil(state);
        lua_pushnil(state);
        return 3;
    }

    const TransformComponent* ownTransform =
        runtime->boundScene_->transform(runtime->boundEntity_);
    if (!ownTransform) {
        lua_pushnil(state);
        lua_pushnil(state);
        lua_pushnil(state);
        return 3;
    }

    const glm::vec3 origin = ownTransform->value.position;
    const float maxDistance = static_cast<float>(maxDistanceValue);
    float closestDistance = maxDistance;
    EntityId closestId = InvalidEntity;
    for (const EntityId id : runtime->boundScene_->entities()) {
        if (id == runtime->boundEntity_ || !runtime->boundScene_->mesh(id)) continue;
        const TransformComponent* transform = runtime->boundScene_->transform(id);
        const NameComponent* name = runtime->boundScene_->name(id);
        if (!transform || !name) continue;

        const float distance = glm::length(transform->value.position - origin);
        if (!std::isfinite(distance) || distance > closestDistance) continue;
        if (distance == closestDistance && closestId != InvalidEntity && id > closestId) continue;
        closestDistance = distance;
        closestId = id;
    }

    if (closestId == InvalidEntity) {
        lua_pushnil(state);
        lua_pushnil(state);
        lua_pushnil(state);
        return 3;
    }

    const NameComponent* name = runtime->boundScene_->name(closestId);
    lua_pushinteger(state, static_cast<lua_Integer>(closestId));
    lua_pushstring(state, name ? name->value.c_str() : "");
    lua_pushnumber(state, closestDistance);
    return 3;
}

int LuaRuntime::luaFindNearestHealthEntity(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const double maxDistanceValue = luaL_checknumber(state, 1);
    if (!std::isfinite(maxDistanceValue) || maxDistanceValue <= 0.0 ||
        maxDistanceValue > 1000000.0)
        return luaL_error(state, "target search distance must be finite and between 0 and 1000000");

    if (!runtime || !runtime->boundScene_ || runtime->boundEntity_ == InvalidEntity) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state);
        return 3;
    }

    const TransformComponent* ownTransform =
        runtime->boundScene_->transform(runtime->boundEntity_);
    if (!ownTransform) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state);
        return 3;
    }

    const glm::vec3 origin = ownTransform->value.position;
    const float maxDistance = static_cast<float>(maxDistanceValue);
    float closestDistance = maxDistance;
    EntityId closestId = InvalidEntity;
    for (const EntityId id : runtime->boundScene_->entities()) {
        if (id == runtime->boundEntity_ || !runtime->boundScene_->mesh(id)) continue;
        const HealthComponent* health = runtime->boundScene_->health(id);
        if (!health || !std::isfinite(health->current) || health->current <= 0.0f) continue;
        const TransformComponent* transform = runtime->boundScene_->transform(id);
        const NameComponent* name = runtime->boundScene_->name(id);
        if (!transform || !name) continue;

        const float distance = glm::length(transform->value.position - origin);
        if (!std::isfinite(distance) || distance > closestDistance) continue;
        if (distance == closestDistance && closestId != InvalidEntity && id > closestId) continue;
        closestDistance = distance;
        closestId = id;
    }

    if (closestId == InvalidEntity) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state);
        return 3;
    }

    const NameComponent* name = runtime->boundScene_->name(closestId);
    lua_pushinteger(state, static_cast<lua_Integer>(closestId));
    lua_pushstring(state, name ? name->value.c_str() : "");
    lua_pushnumber(state, closestDistance);
    return 3;
}

int LuaRuntime::luaFindNearestInteractable(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const double maxDistanceValue = luaL_checknumber(state, 1);
    if (!std::isfinite(maxDistanceValue) || maxDistanceValue <= 0.0 ||
        maxDistanceValue > 1000000.0)
        return luaL_error(state, "interaction distance must be finite and between 0 and 1000000");
    if (!runtime || !runtime->boundScene_ || runtime->boundEntity_ == InvalidEntity) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); return 4;
    }
    const TransformComponent* ownTransform = runtime->boundScene_->transform(runtime->boundEntity_);
    if (!ownTransform) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); return 4;
    }
    const glm::vec3 origin = ownTransform->value.position;
    const float requestedDistance = static_cast<float>(maxDistanceValue);
    float closestDistance = requestedDistance;
    EntityId closestId = InvalidEntity;
    for (const EntityId id : runtime->boundScene_->entities()) {
        if (id == runtime->boundEntity_) continue;
        const InteractableComponent* candidate = runtime->boundScene_->interactable(id);
        if (!candidate || !candidate->enabled) continue;
        const TransformComponent* transform = runtime->boundScene_->transform(id);
        const NameComponent* name = runtime->boundScene_->name(id);
        if (!transform || !name) continue;
        const float distance = glm::length(transform->value.position - origin);
        const float allowedDistance = std::min(requestedDistance, candidate->maxDistance);
        if (!std::isfinite(distance) || distance > allowedDistance) continue;
        if (distance > closestDistance ||
            (distance == closestDistance && closestId != InvalidEntity && id > closestId)) continue;
        closestDistance = distance;
        closestId = id;
    }
    if (closestId == InvalidEntity) {
        lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); lua_pushnil(state); return 4;
    }
    const NameComponent* name = runtime->boundScene_->name(closestId);
    const InteractableComponent* target = runtime->boundScene_->interactable(closestId);
    lua_pushinteger(state, static_cast<lua_Integer>(closestId));
    lua_pushstring(state, name ? name->value.c_str() : "");
    lua_pushnumber(state, closestDistance);
    lua_pushstring(state, target ? target->prompt.c_str() : "");
    return 4;
}

int LuaRuntime::luaSetMeshVisible(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    if (!runtime || !runtime->boundScene_) {
        lua_pushboolean(state, false);
        return 1;
    }

    EntityId target = runtime->boundEntity_;
    int visibleArgument = 1;
    if (lua_type(state, 1) == LUA_TSTRING) {
        const char* requestedName = lua_tostring(state, 1);
        target = InvalidEntity;
        for (const EntityId id : runtime->boundScene_->entities()) {
            const NameComponent* name = runtime->boundScene_->name(id);
            if (!name || name->value != requestedName) continue;
            if (target != InvalidEntity) {
                lua_pushboolean(state, false);
                return 1;
            }
            target = id;
        }
        visibleArgument = 2;
    }
    if (target == InvalidEntity || !runtime->boundScene_->exists(target)) {
        lua_pushboolean(state, false);
        return 1;
    }
    luaL_checktype(state, visibleArgument, LUA_TBOOLEAN);
    const bool visible = lua_toboolean(state, visibleArgument) != 0;
    lua_pushboolean(state, runtime->boundScene_->setMeshVisible(target, visible));
    return 1;
}

int LuaRuntime::luaSetInteractableEnabled(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    if (!runtime || !runtime->boundScene_ ||
        !runtime->boundScene_->exists(runtime->boundEntity_)) {
        lua_pushboolean(state, false);
        return 1;
    }
    luaL_checktype(state, 1, LUA_TBOOLEAN);
    const InteractableComponent* current =
        runtime->boundScene_->interactable(runtime->boundEntity_);
    if (!current) {
        lua_pushboolean(state, false);
        return 1;
    }
    InteractableComponent updated = *current;
    updated.enabled = lua_toboolean(state, 1) != 0;
    lua_pushboolean(state,
        runtime->boundScene_->setInteractable(runtime->boundEntity_, updated));
    return 1;
}

int LuaRuntime::luaSetRotationByName(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* requestedName = luaL_checkstring(state, 1);
    const float x = static_cast<float>(luaL_checknumber(state, 2));
    const float y = static_cast<float>(luaL_checknumber(state, 3));
    const float z = static_cast<float>(luaL_checknumber(state, 4));
    if (!runtime || !runtime->boundScene_ || !std::isfinite(x) ||
        !std::isfinite(y) || !std::isfinite(z)) {
        lua_pushboolean(state, false);
        return 1;
    }
    EntityId target = InvalidEntity;
    for (const EntityId id : runtime->boundScene_->entities()) {
        const NameComponent* name = runtime->boundScene_->name(id);
        if (!name || name->value != requestedName) continue;
        if (target != InvalidEntity) {
            lua_pushboolean(state, false);
            return 1;
        }
        target = id;
    }
    TransformComponent* transform = target != InvalidEntity
        ? runtime->boundScene_->transform(target) : nullptr;
    if (!transform) {
        lua_pushboolean(state, false);
        return 1;
    }
    transform->value.rotationEuler = {x, y, z};
    lua_pushboolean(state, true);
    return 1;
}

int LuaRuntime::luaSetPosition(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const float x = static_cast<float>(luaL_checknumber(state, 1));
    const float y = static_cast<float>(luaL_checknumber(state, 2));
    const float z = static_cast<float>(luaL_checknumber(state, 3));
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return luaL_error(state, "position values must be finite");
    component->value.position = {x, y, z};
    return 0;
}

int LuaRuntime::luaGetRotation(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const auto& v = component->value.rotationEuler;
    lua_pushnumber(state, v.x); lua_pushnumber(state, v.y); lua_pushnumber(state, v.z);
    return 3;
}

int LuaRuntime::luaSetRotation(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const float x = static_cast<float>(luaL_checknumber(state, 1));
    const float y = static_cast<float>(luaL_checknumber(state, 2));
    const float z = static_cast<float>(luaL_checknumber(state, 3));
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return luaL_error(state, "rotation values must be finite");
    component->value.rotationEuler = {x, y, z};
    return 0;
}

int LuaRuntime::luaGetScale(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const auto& v = component->value.scale;
    lua_pushnumber(state, v.x); lua_pushnumber(state, v.y); lua_pushnumber(state, v.z);
    return 3;
}

int LuaRuntime::luaSetScale(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const float x = static_cast<float>(luaL_checknumber(state, 1));
    const float y = static_cast<float>(luaL_checknumber(state, 2));
    const float z = static_cast<float>(luaL_checknumber(state, 3));
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        x <= 0.0f || y <= 0.0f || z <= 0.0f)
        return luaL_error(state, "scale values must be finite and greater than zero");
    component->value.scale = {x, y, z};
    return 0;
}

void LuaRuntime::setKeyDown(const std::string& key, bool down) {
    const std::string normalized = normalizeKey(key.c_str());
    if (normalized.empty()) return;
    if (down) {
        if (pressedKeys_.insert(normalized).second) justPressedKeys_.insert(normalized);
    } else if (pressedKeys_.erase(normalized) > 0) {
        justReleasedKeys_.insert(normalized);
    }
}

void LuaRuntime::setMouseButtonDown(const std::string& button, bool down) {
    const std::string normalized = normalizeKey(button.c_str());
    if (normalized.empty()) return;
    if (down) {
        if (pressedMouseButtons_.insert(normalized).second) justPressedMouseButtons_.insert(normalized);
    } else if (pressedMouseButtons_.erase(normalized) > 0) {
        justReleasedMouseButtons_.insert(normalized);
    }
}

void LuaRuntime::setMousePosition(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y)) return;
    mouseX_ = x;
    mouseY_ = y;
}

void LuaRuntime::addMouseDelta(float deltaX, float deltaY) {
    if (!std::isfinite(deltaX) || !std::isfinite(deltaY)) return;
    mouseDeltaX_ = std::clamp(mouseDeltaX_ + deltaX, -100000.0f, 100000.0f);
    mouseDeltaY_ = std::clamp(mouseDeltaY_ + deltaY, -100000.0f, 100000.0f);
}

void LuaRuntime::clearInputKeys() {
    pressedKeys_.clear();
    justPressedKeys_.clear();
    justReleasedKeys_.clear();
    pressedMouseButtons_.clear();
    justPressedMouseButtons_.clear();
    justReleasedMouseButtons_.clear();
    mouseDeltaX_ = 0.0f;
    mouseDeltaY_ = 0.0f;
}

void LuaRuntime::endInputFrame() {
    justPressedKeys_.clear();
    justReleasedKeys_.clear();
    justPressedMouseButtons_.clear();
    justReleasedMouseButtons_.clear();
    mouseDeltaX_ = 0.0f;
    mouseDeltaY_ = 0.0f;
}

int LuaRuntime::luaIsKeyDown(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* key = luaL_checkstring(state, 1);
    const std::string normalized = normalizeKey(key);
    lua_pushboolean(state, runtime && !normalized.empty() &&
        runtime->pressedKeys_.find(normalized) != runtime->pressedKeys_.end());
    return 1;
}

int LuaRuntime::luaWasKeyPressed(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string key = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !key.empty() && runtime->justPressedKeys_.count(key) > 0);
    return 1;
}

int LuaRuntime::luaWasKeyReleased(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string key = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !key.empty() && runtime->justReleasedKeys_.count(key) > 0);
    return 1;
}

int LuaRuntime::luaIsMouseButtonDown(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const char* button = luaL_checkstring(state, 1);
    const std::string normalized = normalizeKey(button);
    lua_pushboolean(state, runtime && !normalized.empty() &&
        runtime->pressedMouseButtons_.find(normalized) != runtime->pressedMouseButtons_.end());
    return 1;
}

int LuaRuntime::luaWasMouseButtonPressed(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string button = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !button.empty() && runtime->justPressedMouseButtons_.count(button) > 0);
    return 1;
}

int LuaRuntime::luaWasMouseButtonReleased(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string button = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !button.empty() && runtime->justReleasedMouseButtons_.count(button) > 0);
    return 1;
}


bool LuaRuntime::actionState(const std::string& action, int state) const {
    const auto found = actionBindings_.find(normalizeKey(action.c_str()));
    if (found == actionBindings_.end()) return false;
    for (const std::string& control : found->second) {
        const bool mouse = control.rfind("mouse:", 0) == 0;
        const std::string key = control.substr(mouse ? 6 : 4);
        const auto& held = mouse ? pressedMouseButtons_ : pressedKeys_;
        const auto& pressed = mouse ? justPressedMouseButtons_ : justPressedKeys_;
        const auto& released = mouse ? justReleasedMouseButtons_ : justReleasedKeys_;
        const auto& selected = state == 0 ? held : state == 1 ? pressed : released;
        if (selected.find(key) != selected.end()) return true;
    }
    return false;
}

int LuaRuntime::luaBindAction(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string action = normalizeKey(luaL_checkstring(state, 1));
    const std::string control = normalizeControl(luaL_checkstring(state, 2));
    if (!runtime) return luaL_error(state, "input runtime is unavailable");
    if (action.empty() || control.empty())
        return luaL_error(state, "action and control names cannot be empty");
    auto& bindings = runtime->actionBindings_[action];
    if (std::find(bindings.begin(), bindings.end(), control) == bindings.end())
        bindings.push_back(control);
    return 0;
}

int LuaRuntime::luaClearAction(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string action = normalizeKey(luaL_checkstring(state, 1));
    if (runtime && !action.empty()) runtime->actionBindings_.erase(action);
    return 0;
}

int LuaRuntime::luaIsActionDown(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string action = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !action.empty() && runtime->actionState(action, 0));
    return 1;
}

int LuaRuntime::luaWasActionPressed(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string action = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !action.empty() && runtime->actionState(action, 1));
    return 1;
}

int LuaRuntime::luaWasActionReleased(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    const std::string action = normalizeKey(luaL_checkstring(state, 1));
    lua_pushboolean(state, runtime && !action.empty() && runtime->actionState(action, 2));
    return 1;
}

int LuaRuntime::luaGetMousePosition(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    lua_pushnumber(state, runtime ? runtime->mouseX_ : 0.0f);
    lua_pushnumber(state, runtime ? runtime->mouseY_ : 0.0f);
    return 2;
}

int LuaRuntime::luaGetMouseDelta(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    lua_pushnumber(state, runtime ? runtime->mouseDeltaX_ : 0.0f);
    lua_pushnumber(state, runtime ? runtime->mouseDeltaY_ : 0.0f);
    return 2;
}

int LuaRuntime::luaTranslate(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    auto* component = runtime && runtime->boundScene_
        ? runtime->boundScene_->transform(runtime->boundEntity_) : nullptr;
    if (!component) return luaL_error(state, "bound entity no longer exists");
    const float x = static_cast<float>(luaL_checknumber(state, 1));
    const float y = static_cast<float>(luaL_checknumber(state, 2));
    const float z = static_cast<float>(luaL_checknumber(state, 3));
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return luaL_error(state, "translation values must be finite");
    const auto next = component->value.position + glm::vec3{x, y, z};
    if (!std::isfinite(next.x) || !std::isfinite(next.y) || !std::isfinite(next.z))
        return luaL_error(state, "resulting position must be finite");
    component->value.position = next;
    return 0;
}

bool LuaRuntime::initialize() {
    if (state_) return true;

    state_ = luaL_newstate();
    if (!state_) {
        lastError_ = "Could not create Lua state.";
        log(LogLevel::Error, lastError_);
        return false;
    }

    // Only the libraries required by ordinary gameplay scripts are opened.
    // Filesystem, operating-system and package-loading libraries remain disabled.
    luaL_requiref(state_, "_G", luaopen_base, 1);
    lua_pop(state_, 1);
    luaL_requiref(state_, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(state_, 1);
    luaL_requiref(state_, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(state_, 1);
    luaL_requiref(state_, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(state_, 1);

    // Default gameplay actions can be queried by scripts and rebound per entity.
    actionBindings_ = {
        {"moveforward", {"key:w"}},
        {"movebackward", {"key:s"}},
        {"moveleft", {"key:a"}},
        {"moveright", {"key:d"}},
        {"jump", {"key:space"}},
        {"interact", {"key:e"}},
        {"sprint", {"key:leftshift"}},
        {"attack", {"mouse:left"}}
    };

    // Input exists for every runtime, including standalone script tests.
    lua_newtable(state_);
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaIsKeyDown, 1);
    lua_setfield(state_, -2, "is_key_down");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasKeyPressed, 1);
    lua_setfield(state_, -2, "was_key_pressed");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasKeyReleased, 1);
    lua_setfield(state_, -2, "was_key_released");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaIsMouseButtonDown, 1);
    lua_setfield(state_, -2, "is_mouse_button_down");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasMouseButtonPressed, 1);
    lua_setfield(state_, -2, "was_mouse_button_pressed");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasMouseButtonReleased, 1);
    lua_setfield(state_, -2, "was_mouse_button_released");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaGetMousePosition, 1);
    lua_setfield(state_, -2, "get_mouse_position");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaGetMouseDelta, 1);
    lua_setfield(state_, -2, "get_mouse_delta");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaBindAction, 1);
    lua_setfield(state_, -2, "bind_action");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaClearAction, 1);
    lua_setfield(state_, -2, "clear_action");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaIsActionDown, 1);
    lua_setfield(state_, -2, "is_action_down");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasActionPressed, 1);
    lua_setfield(state_, -2, "was_action_pressed");
    lua_pushlightuserdata(state_, this);
    lua_pushcclosure(state_, &LuaRuntime::luaWasActionReleased, 1);
    lua_setfield(state_, -2, "was_action_released");
    lua_setglobal(state_, "input");

    // Remove base-library entry points that could load arbitrary files or code.
    lua_pushnil(state_);
    lua_setglobal(state_, "dofile");
    lua_pushnil(state_);
    lua_setglobal(state_, "loadfile");
    lua_pushnil(state_);
    lua_setglobal(state_, "load");

    lastError_.clear();
    return true;
}

bool LuaRuntime::reportLuaError(const char* fallbackMessage) {
    const char* message = lua_tostring(state_, -1);
    lastError_ = message ? message : fallbackMessage;
    log(LogLevel::Error, lastError_);
    lua_pop(state_, 1);
    return false;
}

bool LuaRuntime::executeFile(const std::string& path) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    if (path.empty()) {
        lastError_ = "Lua script path cannot be empty.";
        return false;
    }

    const int initialStackTop = lua_gettop(state_);
    if (luaL_loadfile(state_, path.c_str()) != LUA_OK) {
        const bool result = reportLuaError("Failed to load Lua script file.");
        lua_settop(state_, initialStackTop);
        return result;
    }
    if (lua_pcall(state_, 0, 0, 0) != LUA_OK) {
        const bool result = reportLuaError("Lua script execution failed.");
        lua_settop(state_, initialStackTop);
        return result;
    }

    lua_settop(state_, initialStackTop);
    lastError_.clear();
    return true;
}

bool LuaRuntime::callFunction(const std::string& functionName) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    if (functionName.empty()) {
        lastError_ = "Lua function name cannot be empty.";
        return false;
    }
    const int initialStackTop = lua_gettop(state_);
    lua_getglobal(state_, functionName.c_str());
    if (lua_isnil(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_.clear();
        return true;
    }
    if (!lua_isfunction(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_ = "Lua callback is not a function: " + functionName;
        log(LogLevel::Error, lastError_);
        return false;
    }
    if (lua_pcall(state_, 0, 0, 0) != LUA_OK) {
        const bool result = reportLuaError("Lua callback failed.");
        lua_settop(state_, initialStackTop);
        return result;
    }
    lua_settop(state_, initialStackTop);
    lastError_.clear();
    return true;
}

bool LuaRuntime::callFunction(const std::string& functionName, float argument) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    if (functionName.empty()) {
        lastError_ = "Lua function name cannot be empty.";
        return false;
    }
    const int initialStackTop = lua_gettop(state_);
    lua_getglobal(state_, functionName.c_str());
    if (lua_isnil(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_.clear();
        return true;
    }
    if (!lua_isfunction(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_ = "Lua callback is not a function: " + functionName;
        log(LogLevel::Error, lastError_);
        return false;
    }
    lua_pushnumber(state_, static_cast<lua_Number>(argument));
    if (lua_pcall(state_, 1, 0, 0) != LUA_OK) {
        const bool result = reportLuaError("Lua callback failed.");
        lua_settop(state_, initialStackTop);
        return result;
    }
    lua_settop(state_, initialStackTop);
    lastError_.clear();
    return true;
}

bool LuaRuntime::callFunction(const std::string& functionName, EntityId argument) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    if (functionName.empty()) {
        lastError_ = "Lua function name cannot be empty.";
        return false;
    }
    const int initialStackTop = lua_gettop(state_);
    lua_getglobal(state_, functionName.c_str());
    if (lua_isnil(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_.clear();
        return true;
    }
    if (!lua_isfunction(state_, -1)) {
        lua_settop(state_, initialStackTop);
        lastError_ = "Lua callback is not a function: " + functionName;
        log(LogLevel::Error, lastError_);
        return false;
    }
    lua_pushinteger(state_, static_cast<lua_Integer>(argument));
    if (lua_pcall(state_, 1, 0, 0) != LUA_OK) {
        const bool result = reportLuaError("Lua callback failed.");
        lua_settop(state_, initialStackTop);
        return result;
    }
    lua_settop(state_, initialStackTop);
    lastError_.clear();
    return true;
}

bool LuaRuntime::validateSource(const std::string& source, const std::string& chunkName) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    const int stackTop = lua_gettop(state_);
    const int status = luaL_loadbufferx(
        state_, source.data(), source.size(), chunkName.c_str(), "t"
    );
    if (status != LUA_OK) {
        const char* message = lua_tostring(state_, -1);
        lastError_ = message ? message : "Lua source contains a syntax error.";
        lua_settop(state_, stackTop);
        return false;
    }
    lua_settop(state_, stackTop);
    lastError_.clear();
    return true;
}


bool LuaRuntime::executeString(const std::string& source, const std::string& chunkName) {
    if (!state_) {
        lastError_ = "Lua runtime is not initialized.";
        return false;
    }
    if (source.empty()) {
        lastError_ = "Lua script source cannot be empty.";
        return false;
    }

    const int initialStackTop = lua_gettop(state_);
    const char* name = chunkName.empty() ? "AIGE script" : chunkName.c_str();
    if (luaL_loadbuffer(state_, source.data(), source.size(), name) != LUA_OK) {
        const bool result = reportLuaError("Failed to compile Lua script.");
        lua_settop(state_, initialStackTop);
        return result;
    }
    if (lua_pcall(state_, 0, 0, 0) != LUA_OK) {
        const bool result = reportLuaError("Lua script execution failed.");
        lua_settop(state_, initialStackTop);
        return result;
    }

    lua_settop(state_, initialStackTop);
    lastError_.clear();
    return true;
}

}
