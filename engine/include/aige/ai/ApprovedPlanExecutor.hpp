#pragma once

#include "aige/ai/ApprovedPlanAction.hpp"
#include "aige/scene/Scene.hpp"

#include <string>
#include <vector>

namespace aige {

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
