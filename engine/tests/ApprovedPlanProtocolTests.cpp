#include "aige/ai/ApprovedPlanProtocol.hpp"

#include <iostream>
#include <sstream>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) std::cout << "[PASS] " << description << '\n';
    else {
        std::cerr << "[FAIL] " << description << '\n';
        ++failures;
    }
}
}

int main() {
    {
        std::istringstream input(
            "AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n2\nCREATE_ENTITY\tPlayer\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(aige::readApprovedPlanHeader(input, taskId, count, error),
              "accept a valid approved-plan header");
        check(taskId == "task-0123456789abcdef0123456789abcdef" && count == 2,
              "return the task id and declared action count");
        std::string firstAction;
        std::getline(input, firstAction);
        check(firstAction == "CREATE_ENTITY\tPlayer",
              "leave the stream positioned at the first action");
    }
    {
        std::istringstream input("WRONG_HEADER\ntask-0123456789abcdef0123456789abcdef\n1\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error) &&
              error == "cabecalho ou identificador incorreto.",
              "reject an unknown protocol header");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789ABCDEF0123456789abcdef\n1\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject task ids containing uppercase or invalid characters");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n0\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject an empty action list");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n101\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject action counts above the 100-action limit");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n1x\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject trailing characters in the action count");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\nnot-a-number\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject non-numeric action counts");
    }

    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n100\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(aige::readApprovedPlanHeader(input, taskId, count, error) && count == 100,
              "accept the maximum allowed 100 actions");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n+1\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject a signed action count");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n 1\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject whitespace in the action count");
    }
    {
        std::istringstream input("AIGE_APPROVED_PLAN_V1\ntask-0123456789abcdef0123456789abcdef\n999999999999999999999999999999999999\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(!aige::readApprovedPlanHeader(input, taskId, count, error),
              "reject an overflowing action count");
    }

    {
        std::istringstream input(
            "AIGE_APPROVED_PLAN_V1\\r\\ntask-0123456789abcdef0123456789abcdef\\r\\n2\\r\\n");
        std::string taskId, error;
        std::size_t count = 0;
        check(aige::readApprovedPlanHeader(input, taskId, count, error) &&
              taskId == "task-0123456789abcdef0123456789abcdef" && count == 2,
              "accept Windows CRLF line endings in the approved-plan header");
    }

    if (failures != 0) {
        std::cerr << failures << " approved-plan protocol test(s) failed.\n";
        return 1;
    }
    std::cout << "All approved-plan protocol tests passed.\n";
    return 0;
}
