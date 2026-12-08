#pragma once
#include <string>
struct lua_State;
namespace aige {
class LuaRuntime {
public:
    LuaRuntime() = default;
    ~LuaRuntime();
    bool initialize();
    bool executeFile(const std::string& path);
private:
    lua_State* state_{nullptr};
};
}
