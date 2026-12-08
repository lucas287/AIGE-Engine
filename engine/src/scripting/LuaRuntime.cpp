#include "aige/scripting/LuaRuntime.hpp"
#include "aige/core/Log.hpp"
#include <lua.hpp>

namespace aige {
LuaRuntime::~LuaRuntime() { if (state_) lua_close(state_); }
bool LuaRuntime::initialize() {
    state_ = luaL_newstate();
    if (!state_) return false;
    // Deliberately do not open all standard libraries. Add only safe libraries and
    // explicit AIGE bindings as the scripting API is implemented.
    luaL_requiref(state_, "_G", luaopen_base, 1); lua_pop(state_, 1);
    luaL_requiref(state_, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(state_, 1);
    luaL_requiref(state_, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(state_, 1);
    luaL_requiref(state_, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(state_, 1);
    return true;
}
bool LuaRuntime::executeFile(const std::string& path) {
    if (!state_) return false;
    if (luaL_loadfile(state_, path.c_str()) != LUA_OK ||
        lua_pcall(state_, 0, LUA_MULTRET, 0) != LUA_OK) {
        log(LogLevel::Error, lua_tostring(state_, -1));
        lua_pop(state_, 1);
        return false;
    }
    return true;
}
}
