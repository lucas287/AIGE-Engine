#pragma once

#include "aige/core/Types.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

namespace aige {
class Scene;
class PhysicsWorld;

class ScriptSystem {
public:
    ScriptSystem();
    ~ScriptSystem();

    ScriptSystem(const ScriptSystem&) = delete;
    ScriptSystem& operator=(const ScriptSystem&) = delete;

    bool start(Scene& scene, const std::string& assetsDirectory, PhysicsWorld* physicsWorld = nullptr);
    bool validateSource(const std::string& source, std::string& error) const;
    void update(Scene& scene, float deltaSeconds);
    bool interact(Scene& scene, EntityId target, EntityId interactor);
    bool interactNearest(Scene& scene, EntityId interactor, EntityId* targetOut = nullptr,
                         std::string* promptOut = nullptr);
    void setKeyDown(const std::string& key, bool down);
    void setMouseButtonDown(const std::string& button, bool down);
    void setMousePosition(float x, float y);
    void addMouseDelta(float deltaX, float deltaY);
    void clearInputKeys();
    void endInputFrame();
    void stop();

    bool isRunning() const { return running_; }
    const std::string& lastError() const { return lastError_; }
    std::size_t activeScriptCount() const { return scripts_.size(); }

private:
    struct ScriptInstance;
    std::unordered_map<EntityId, std::unique_ptr<ScriptInstance>> scripts_;
    bool running_{false};
    std::string lastError_;
};
}
