#include "aige/ai/ApprovedPlanFields.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace aige {

std::vector<std::string> splitApprovedPlanFields(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t separator = line.find('\t', start);
        if (separator == std::string::npos) {
            fields.emplace_back(line.substr(start));
            break;
        }
        fields.emplace_back(line.substr(start, separator - start));
        start = separator + 1;
    }
    return fields;
}

bool isValidApprovedPlanLabel(const std::string& value) {
    return !value.empty() && value.size() <= 80 &&
        std::none_of(value.begin(), value.end(), [](unsigned char ch) {
            return ch < 32 || ch == 127;
        });
}

bool parseApprovedPlanFloat(const std::string& value, float& output) {
    if (value.empty() || std::any_of(value.begin(), value.end(), [](unsigned char ch) {
            return ch == ' ' || ch == '\\t' || ch == '\\r' || ch == '\\n' ||
                   ch == '\\f' || ch == '\\v';
        })) {
        return false;
    }
    try {
        std::size_t used = 0;
        const float parsed = std::stof(value, &used);
        if (used != value.size() || !std::isfinite(parsed) || std::abs(parsed) > 100000.0f)
            return false;
        output = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace aige
