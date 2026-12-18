#pragma once

#include "aige/ai/ApprovedPlanAction.hpp"

#include <istream>
#include <string>
#include <vector>

namespace aige {

// Reads the complete approved-plan document, validating its header, exact
// action count, every action payload, and the absence of trailing records.
bool readApprovedPlanDocument(
    std::istream& input,
    std::string& taskId,
    std::vector<ApprovedPlanAction>& actions,
    std::string& error
);

} // namespace aige
