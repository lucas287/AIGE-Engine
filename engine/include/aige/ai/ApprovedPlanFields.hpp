#pragma once

#include <string>
#include <vector>

namespace aige {

// Shared lexical helpers used by the production approved-plan reader.
std::vector<std::string> splitApprovedPlanFields(const std::string& line);
bool isValidApprovedPlanLabel(const std::string& value);
bool parseApprovedPlanFloat(const std::string& value, float& output);

} // namespace aige
