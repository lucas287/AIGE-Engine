#include "aige/scripting/ScriptSystem.hpp"
#include "aige/scripting/LuaRuntime.hpp"
#include "aige/scene/Scene.hpp"
#include "aige/physics/PhysicsWorld.hpp"
#include "aige/core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>\n#include <limits>\n#include <glm/geometric.hpp>
#include <system_error>

namespace aige {
struct ScriptSystem::ScriptInstance {
    LuaRuntime runtime;
    bool started{false};
    bool failed{false};
};

namespace {
bool resolveScriptPath(const std::filesystem::path& root,
                       const std::string& relativePath,
                       std::filesystem::path& resolved) {
    if (root.empty() || relativePath.empty()) return false;

    const std::filesystem::path relative(relativePath);
    if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()) {
        return false;
    }
    for (const auto& part : relative) {
        if (part == "." || part == "..") return false;
    }
    if (relative.extension() != ".lua") return false;

    std::error_code error;
    const auto canonicalRoot = std::filesystem::weakly_canonical(root, error);
    if (error) return false;
    const auto candidate = std::filesystem::weakly_canonical(canonicalRoot / relative, error);
    if (error || !std::filesystem::is_regular_file(candidate, error) || error) return false;

    const auto withinRoot = std::filesystem::relative(candidate, canonicalRoot, error);
    if (error || withinRoot.empty() || withinRoot.is_absolute()) return false;
    for (const auto& part : withinRoot) {
        if (part == "..") return false;
    }
    resolved = candidate;
    return true;
}
}

ScriptSystem::ScriptSystem() = default;

ScriptSystem::~ScriptSystem() {
    stop();
}

bool ScriptSystem::validateSource(const std::string& source, std::string& error) const {
    LuaRuntime validator;
    if (!validator.initialize()) {
        error = validator.lastError();
        return false;
    }
    if (!validator.validateSource(source, "AIGE approved project script")) {
        error = validator.lastError();
        return false;
    }
    error.clear();
    return true;
}

bool ScriptSystem::start(Scene& scene, const std::string& assetsDirectory, PhysicsWorld* physicsWorld) {
    stop();
    lastError_.clear();
    if (assetsDirectory.empty()) {
        lastError_ = "Cannot start Lua scripts without an open project's Assets directory.";
        return false;
    }

    const std::filesystem::path root(assetsDirectory);
    for (EntityId id : scene.entities()) {
        const ScriptComponent* component = scene.script(id);
        if (!component || !component->enabled) continue;

        std::filesystem::path scriptPath;
        if (!resolveScriptPath(root, component->assetPath, scriptPath)) {
            lastError_ = "Invalid or unavailable Lua script for entity " + std::to_string(id) +
                ": " + component->assetPath;
            log(LogLevel::Error, lastError_);
            stop();
            return false;
        }

        auto instance = std::make_unique<ScriptInstance>();
        if (!instance->runtime.initialize() || !instance->runtime.bindEntity(scene, id) ||
            !instance->runtime.executeFile(scriptPath.string())) {
            lastError_ = "Failed to initialize script for entity " + std::to_string(id) +
                ": " + instance->runtime.lastError();
            log(LogLevel::Error, lastError_);
            stop();
            return false;
        }
        if (physicsWorld) instance->runtime.bindPhysicsWorld(*physicsWorld);
        if (!instance->runtime.callFunction("OnStart")) {
            lastError_ = "OnStart failed for entity " + std::to_string(id) +
                ": " + instance->runtime.lastError();
            log(LogLevel::Error, lastError_);
            stop();
            return false;
        }
        instance->started = true;
        scripts_.emplace(id, std::move(instance));
    }

    running_ = true;
    return true;
}

void ScriptSystem::update(Scene& scene, float deltaSeconds) {
    if (!running_ || !std::isfinite(deltaSeconds) || deltaSeconds < 0.0f) return;

    for (auto& entry : scripts_) {
        const EntityId id = entry.first;
        ScriptInstance& instance = *entry.second;
        if (instance.failed || !instance.started || !scene.exists(id)) continue;

        const ScriptComponent* component = scene.script(id);
        if (!component || !component->enabled) continue;

        if (!instance.runtime.callFunction("OnUpdate", deltaSeconds)) {
            instance.failed = true;
            lastError_ = "OnUpdate failed for entity " + std::to_string(id) +
                ": " + instance.runtime.lastError();
            log(LogLevel::Error, lastError_);
        }
    }
    endInputFrame();
}

bool ScriptSystem::interact(Scene& scene, EntityId target, EntityId interactor) {
    if (!running_ || target == InvalidEntity || interactor == InvalidEntity ||
        !scene.exists(target) || !scene.exists(interactor)) return false;

    const InteractableComponent* component = scene.interactable(target);
    const ScriptComponent* script = scene.script(target);
    const auto instance = scripts_.find(target);
    if (!component || !component->enabled || !script || !script->enabled ||
        instance == scripts_.end() || !instance->second->started || instance->second->failed) {
        return false;
    }

    if (!instance->second->runtime.callFunction("OnInteract", interactor)) {
        instance->second->failed = true;
        lastError_ = "OnInteract failed for entity " + std::to_string(target) +
            ": " + instance->second->runtime.lastError();
        log(LogLevel::Error, lastError_);
        return false;
    }
    return true;
}

bool ScriptSystem::interactNearest(Scene& scene, EntityId interactor,
                                   EntityId* targetOut, std::string* promptOut) {
    if (!running_ || !scene.exists(interactor)) return false;
    const TransformComponent* origin = scene.transform(interactor);
    if (!origin) return false;

    EntityId nearest = InvalidEntity;
    float nearestDistanceSquared = std::numeric_limits<float>::max();
    std::string nearestPrompt;
    for (EntityId candidate : scene.entities()) {
        if (candidate == interactor) continue;
        const InteractableComponent* component = scene.interactable(candidate);
        const TransformComponent* transform = scene.transform(candidate);
        const ScriptComponent* script = scene.script(candidate);
        const auto instance = scripts_.find(candidate);
        if (!component || !component->enabled || !transform || !script || !script->enabled ||
            instance == scripts_.end() || !instance->second->started || instance->second->failed)
            continue;
        const glm::vec3 offset = transform->value.position - origin->value.position;
        const float distanceSquared = glm::dot(offset, offset);
        const float rangeSquared = component->maxDistance * component->maxDistance;
        if (!std::isfinite(distanceSquared) || distanceSquared > rangeSquared) continue;
        if (distanceSquared < nearestDistanceSquared ||
            (distanceSquared == nearestDistanceSquared && candidate < nearest)) {
            nearest = candidate;
            nearestDistanceSquared = distanceSquared;
            nearestPrompt = component->prompt;
        }
    }
    if (nearest == InvalidEntity) return false;
    if (!interact(scene, nearest, interactor)) return false;
    if (targetOut) *targetOut = nearest;
    if (promptOut) *promptOut = nearestPrompt;
    return true;
}

void ScriptSystem::setKeyDown(const std::string& key, bool down) {
    if (!running_) return;
    for (auto& entry : scripts_) entry.second->runtime.setKeyDown(key, down);
}

void ScriptSystem::setMouseButtonDown(const std::string& button, bool down) {
    if (!running_) return;
    for (auto& entry : scripts_) entry.second->runtime.setMouseButtonDown(button, down);
}

void ScriptSystem::setMousePosition(float x, float y) {
    if (!running_) return;
    for (auto& entry : scripts_) entry.second->runtime.setMousePosition(x, y);
}

void ScriptSystem::addMouseDelta(float deltaX, float deltaY) {
    if (!running_) return;
    for (auto& entry : scripts_) entry.second->runtime.addMouseDelta(deltaX, deltaY);
}

void ScriptSystem::endInputFrame() {
    for (auto& entry : scripts_) entry.second->runtime.endInputFrame();
}

void ScriptSystem::clearInputKeys() {
    for (auto& entry : scripts_) entry.second->runtime.clearInputKeys();
}

void ScriptSystem::stop() {
    scripts_.clear();
    running_ = false;
}
}
