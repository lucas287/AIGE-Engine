#include "aige/ai/ApprovedPlanFields.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <string>

namespace {
int failures = 0;
void check(bool condition, const char* description) {
    if (condition) std::cout << "[PASS] " << description << '\n';
    else { std::cerr << "[FAIL] " << description << '\n'; ++failures; }
}
}

int main() {
    const auto fields = aige::splitApprovedPlanFields("SET_TRANSFORM\tPlayer\t1\t\t3");
    check(fields.size() == 5 && fields[0] == "SET_TRANSFORM" &&
          fields[1] == "Player" && fields[2] == "1" && fields[3].empty() &&
          fields[4] == "3", "split tab fields while preserving empty middle fields");
    const auto trailing = aige::splitApprovedPlanFields("CREATE_ENTITY\t");
    check(trailing.size() == 2 && trailing[1].empty(),
          "preserve an empty trailing field for strict field-count validation");
    check(aige::isValidApprovedPlanLabel("Player_01"), "accept a valid entity label");
    check(!aige::isValidApprovedPlanLabel(""), "reject an empty label");
    check(!aige::isValidApprovedPlanLabel(std::string(81, 'x')),
          "reject labels longer than 80 bytes");
    check(!aige::isValidApprovedPlanLabel(std::string("bad\nlabel")),
          "reject control characters in labels");
    float parsed = 0.0f;
    check(aige::parseApprovedPlanFloat("-12.5", parsed) && parsed == -12.5f,
          "parse a finite decimal float");
    check(!aige::parseApprovedPlanFloat("1.0junk", parsed),
          "reject trailing characters after a float");
    check(!aige::parseApprovedPlanFloat(" 1.0", parsed),
          "reject leading whitespace in numeric fields");
    check(!aige::parseApprovedPlanFloat("1.0 ", parsed),
          "reject trailing whitespace in numeric fields");
    check(!aige::parseApprovedPlanFloat("", parsed),
          "reject an empty numeric field");
    check(!aige::parseApprovedPlanFloat("nan", parsed),
          "reject NaN");
    check(!aige::parseApprovedPlanFloat("inf", parsed),
          "reject infinity");
    check(!aige::parseApprovedPlanFloat("100001", parsed),
          "reject values outside the approved-plan numeric bound");
    if (failures) return 1;
    std::cout << "All approved-plan field parser tests passed.\n";
    return 0;
}
