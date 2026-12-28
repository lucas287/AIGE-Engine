#pragma once

#include "aige/ai/ApprovedPlanBatch.hpp"

#include <cstddef>
#include <istream>
#include <string>

namespace aige {

// Reads and validates the fixed header of an approved AI plan.
// On success, the stream is positioned at the first action line.
bool readApprovedPlanHeader(
    std::istream& input,
    std::string& taskId,
    std::size_t& actionCount,
    std::string& error,
    ApprovedPlanBatchIdentity* batchIdentity = nullptr
);

} // namespace aige
