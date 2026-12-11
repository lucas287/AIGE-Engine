#pragma once
#include <string>

struct lua_State;

namespace aige {
class LuaRuntime {
public:
    LuaRuntime() = default;
    ~LuaRuntime();

    LuaRuntime(const LuaRuntime&) = delete;
    LuaRuntime& operator=(const LuaRuntime&) = delete;

    bool initialize();
    bool executeFile(const std::string& path);
    bool executeString(const std::string& source, const std::string& chunkName = "AIGE script");
    bool callFunction(const std::string& functionName);
    bool callFunction(const std::string& functionName, float argument);

    bool isInitialized() const { return state_ != nullptr; }
    const std::string& lastError() const { return lastError_; }

private:
    bool reportLuaError(const char* fallbackMessage);

    lua_State* state_{nullptr};
    std::string lastError_;
};
}
