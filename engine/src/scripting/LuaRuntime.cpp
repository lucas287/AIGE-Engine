#include "aige/scripting/LuaRuntime.hpp"
#include "aige/core/Log.hpp"
#include <lua.hpp>

namespace aige {

LuaRuntime::~LuaRuntime() {
    if (state_) {
        lua_close(state_);
        state_ = nullptr;
    }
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
