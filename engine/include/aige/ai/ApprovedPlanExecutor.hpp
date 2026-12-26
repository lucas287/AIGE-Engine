#pragma once

#include "aige/ai/ApprovedPlanAction.hpp"
#include "aige/scene/Scene.hpp"

#include <string>
#include <vector>

namespace aige {

// Adds only the default camera/light components not supplied by the approved plan.
void addDefaultSceneRigForApprovedPlan(
    Scene& scene,
    const std::vector<ApprovedPlanAction>& actions
);

// Reports whether the approved plan supplies its own camera or directional light.
// The editor uses these checks to avoid inserting conflicting default rig entities.
bool approvedPlanDefinesCamera(const std::vector<ApprovedPlanAction>& actions);
bool approvedPlanDefinesDirectionalLight(const std::vector<ApprovedPlanAction>& actions);

// Performs the editor preflight without mutating the scene.
bool validateApprovedPlanTargets(
    const Scene& scene,
    const std::vector<ApprovedPlanAction>& actions,
    std::string& error
);

// Applies the same validated action batch used by the editor.
// Captures the pre-apply snapshot and restores it if any mutation fails.
bool applyApprovedPlanActions(
    Scene& scene,
    const std::vector<ApprovedPlanAction>& actions,
    SceneSnapshot& before,
    EntityId& lastCreated,
    std::string& error
);

} // namespace aige
