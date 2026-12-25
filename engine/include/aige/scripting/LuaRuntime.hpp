#pragma once
#include "aige/core/Types.hpp"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct lua_State;

namespace aige {
class Scene;
class PhysicsWorld;
class LuaRuntime {
public:
    LuaRuntime() = default;
    ~LuaRuntime();

    LuaRuntime(const LuaRuntime&) = delete;
    LuaRuntime& operator=(const LuaRuntime&) = delete;

    bool initialize();
    bool bindEntity(Scene& scene, EntityId entity);
    void bindPhysicsWorld(PhysicsWorld& physicsWorld);
    void setKeyDown(const std::string& key, bool down);
    void setMouseButtonDown(const std::string& button, bool down);
    void setMousePosition(float x, float y);
    void addMouseDelta(float deltaX, float deltaY);
    void clearInputKeys();
    void endInputFrame();
    bool executeFile(const std::string& path);
    bool executeString(const std::string& source, const std::string& chunkName = "AIGE script");
    bool validateSource(const std::string& source, const std::string& chunkName = "AIGE validation");
    bool callFunction(const std::string& functionName);
    bool callFunction(const std::string& functionName, float argument);
    bool callFunction(const std::string& functionName, EntityId argument);

    bool isInitialized() const { return state_ != nullptr; }
    const std::string& lastError() const { return lastError_; }

private:
    static int luaGetName(lua_State* state);
    static int luaGetPosition(lua_State* state);
    static int luaGetPositionByName(lua_State* state);
    static int luaFindNearestMeshEntity(lua_State* state);
    static int luaFindNearestHealthEntity(lua_State* state);
    static int luaFindNearestInteractable(lua_State* state);
    static int luaAddItem(lua_State* state);
    static int luaRemoveItem(lua_State* state);
    static int luaAddItemTo(lua_State* state);
    static int luaGetItemCount(lua_State* state);
    static int luaHasHealth(lua_State* state);
    static int luaGetHealth(lua_State* state);
    static int luaGetMaxHealth(lua_State* state);
    static int luaDamage(lua_State* state);
    static int luaDamageEntity(lua_State* state);
    static int luaHeal(lua_State* state);
    static int luaSetPosition(lua_State* state);
    static int luaSetMeshVisible(lua_State* state);
    static int luaSetInteractableEnabled(lua_State* state);
    static int luaSetRotationByName(lua_State* state);
    static int luaGetRotation(lua_State* state);
    static int luaSetRotation(lua_State* state);
    static int luaGetScale(lua_State* state);
    static int luaSetScale(lua_State* state);
    static int luaTranslate(lua_State* state);
    static int luaIsGrounded(lua_State* state);
    static int luaJump(lua_State* state);
    static int luaMoveCharacter(lua_State* state);
    static int luaIsKeyDown(lua_State* state);
    static int luaWasKeyPressed(lua_State* state);
    static int luaWasKeyReleased(lua_State* state);
    static int luaIsMouseButtonDown(lua_State* state);
    static int luaWasMouseButtonPressed(lua_State* state);
    static int luaWasMouseButtonReleased(lua_State* state);
    static int luaGetMousePosition(lua_State* state);
    static int luaGetMouseDelta(lua_State* state);
    static int luaBindAction(lua_State* state);
    static int luaClearAction(lua_State* state);
    static int luaIsActionDown(lua_State* state);
    static int luaWasActionPressed(lua_State* state);
    static int luaWasActionReleased(lua_State* state);
    bool actionState(const std::string& action, int state) const;
    bool reportLuaError(const char* fallbackMessage);

    lua_State* state_{nullptr};
    std::string lastError_;
    Scene* boundScene_{nullptr};
    PhysicsWorld* physicsWorld_{nullptr};
    EntityId boundEntity_{InvalidEntity};
    std::unordered_set<std::string> pressedKeys_;
    std::unordered_set<std::string> justPressedKeys_;
    std::unordered_set<std::string> justReleasedKeys_;
    std::unordered_set<std::string> pressedMouseButtons_;
    std::unordered_set<std::string> justPressedMouseButtons_;
    std::unordered_set<std::string> justReleasedMouseButtons_;
    std::unordered_map<std::string, std::vector<std::string>> actionBindings_;
    float mouseX_{0.0f};
    float mouseY_{0.0f};
    float mouseDeltaX_{0.0f};
    float mouseDeltaY_{0.0f};
};
}
