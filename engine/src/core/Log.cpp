#include "aige/core/Log.hpp"
#include <iostream>
namespace aige {
void log(LogLevel level, std::string_view message) {
    const char* label = level == LogLevel::Info ? "INFO" :
                        level == LogLevel::Warning ? "WARN" : "ERROR";
    std::cout << "[AIGE][" << label << "] " << message << '\n';
}
}
