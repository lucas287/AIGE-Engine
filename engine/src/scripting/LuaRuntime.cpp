#include "aige/scripting/LuaRuntime.hpp"
#include "aige/core/Log.hpp"
#include "aige/scene/Scene.hpp"
#include <cmath>
#include <cctype>
#include <lua.hpp>

namespace aige {
namespace {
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
    addFunction("get_position", &LuaRuntime::luaGetPosition);
    addFunction("set_position", &LuaRuntime::luaSetPosition);
    addFunction("get_rotation", &LuaRuntime::luaGetRotation);
    addFunction("set_rotation", &LuaRuntime::luaSetRotation);
    addFunction("get_scale", &LuaRuntime::luaGetScale);
    addFunction("set_scale", &LuaRuntime::luaSetScale);
    addFunction("translate", &LuaRuntime::luaTranslate);
    lua_setglobal(state_, "entity");

    lastError_.clear();
    return true;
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

void LuaRuntime::clearInputKeys() {
    pressedKeys_.clear();
    justPressedKeys_.clear();
    justReleasedKeys_.clear();
    pressedMouseButtons_.clear();
    justPressedMouseButtons_.clear();
    justReleasedMouseButtons_.clear();
}

void LuaRuntime::endInputFrame() {
    justPressedKeys_.clear();
    justReleasedKeys_.clear();
    justPressedMouseButtons_.clear();
    justReleasedMouseButtons_.clear();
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

int LuaRuntime::luaGetMousePosition(lua_State* state) {
    auto* runtime = runtimeFromLua(state);
    lua_pushnumber(state, runtime ? runtime->mouseX_ : 0.0f);
    lua_pushnumber(state, runtime ? runtime->mouseY_ : 0.0f);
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
