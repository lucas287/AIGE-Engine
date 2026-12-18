#include "aige/ai/ApprovedPlanDocument.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool condition, const char* label) {
    if (condition) std::cout << "[PASS] " << label << '\n';
    else { std::cerr << "[FAIL] " << label << '\n'; ++failures; }
}

std::string document(const std::string& count, const std::string& body) {
    return "AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n" +
           count + "\n" + body;
}
}

int main() {
    using namespace aige;
    {
        std::istringstream input(document("3",
            "CREATE_SCENE\tDemo\n"
            "CREATE_ENTITY\tPlayer\n"
            "SET_TRANSFORM\\tPlayer\\t1\\t2\\t3\\t\\t\\t\\t1\\t1\\t1\\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(readApprovedPlanDocument(input, taskId, actions, error),
              "read a complete multi-action document");
        check(taskId == "task-0123456789abcdef0123456789abcdef" &&
              actions.size() == 3 && actions[0].type == "CREATE_SCENE" &&
              actions[1].name == "Player" && actions[2].target == "Player",
              "return the task id and parsed action sequence");
    }
    {
        std::istringstream input(document("2", "CREATE_ENTITY\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("menor") != std::string::npos,
              "reject a truncated action list and clear partial output");
    }
    {
        std::istringstream input(document("1",
            "CREATE_ENTITY\tPlayer\nCREATE_ENTITY\tExtra\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("extra") != std::string::npos,
              "reject undeclared trailing actions");
    }
    {
        std::istringstream input(document("1", "UNKNOWN\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty() && error.find("acao 1") != std::string::npos,
              "reject an invalid action with its one-based index");
    }
    {
        std::istringstream input(document("2",
            "CREATE_SCENE\tDemo\nCREATE_SCENE\tOther\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(!readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.empty(),
              "reject CREATE_SCENE outside the first action");
    }
    {
        std::istringstream input(document("1", "CREATE_ENTITY\tPlayer\n"));
        std::string taskId, error;
        std::vector<ApprovedPlanAction> actions;
        check(readApprovedPlanDocument(input, taskId, actions, error) &&
              actions.size() == 1,
              "accept a document ending with a single newline");
    }
    if (failures) return 1;
    std::cout << "All approved-plan document tests passed.\n";
    return 0;
}
