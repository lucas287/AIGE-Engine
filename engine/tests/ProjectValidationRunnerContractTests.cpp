#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) std::cout << "[PASS] " << description << '\n';
    else {
        std::cerr << "[FAIL] " << description << '\n';
        ++failures;
    }
}

int launch(const std::string& executable, int argc, const char* const arguments[]) {
#ifdef _WIN32
    return static_cast<int>(_spawnv(_P_WAIT, executable.c_str(),
        const_cast<const char* const*>(arguments)));
#else
    const pid_t child = fork();
    if (child < 0) return -1;
    if (child == 0) {
        execv(executable.c_str(), const_cast<char* const*>(arguments));
        _exit(127);
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
#endif
}
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Expected path to aige_project_validation_runner.\n";
        return 2;
    }

    const fs::path root = fs::temp_directory_path() /
        "AIGE_ProjectValidationRunnerContractTests";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    check(!ec, "create isolated runner contract test directory");
    if (ec) return 1;

    const std::string runner = fs::absolute(argv[1]).string();

    const char* missingArguments[] = { runner.c_str(), nullptr };
    const int noArgs = launch(runner, 1, missingArguments);
    check(noArgs == 2,
          "runner rejects missing project arguments with usage exit code");

    const std::string rootString = root.string();
    const char* extraArguments[] = {
        runner.c_str(), rootString.c_str(), "120", "unexpected", nullptr
    };
    const int extraArgs = launch(runner, 4, extraArguments);
    check(extraArgs == 2,
          "runner rejects unexpected extra arguments with usage exit code");

    const char* nonNumericFrames[] = {
        runner.c_str(), rootString.c_str(), "abc", nullptr
    };
    check(launch(runner, 3, nonNumericFrames) == 1,
          "runner rejects non-numeric frame counts as validation failures");

    const char* trailingFrameCharacters[] = {
        runner.c_str(), rootString.c_str(), "120frames", nullptr
    };
    check(launch(runner, 3, trailingFrameCharacters) == 1,
          "runner rejects frame counts with trailing non-numeric characters");

    const char* zeroFrames[] = {
        runner.c_str(), rootString.c_str(), "0", nullptr
    };
    check(launch(runner, 3, zeroFrames) == 1,
          "runner rejects a zero frame count");

    const char* negativeFrames[] = {
        runner.c_str(), rootString.c_str(), "-1", nullptr
    };
    check(launch(runner, 3, negativeFrames) == 1,
          "runner rejects a negative frame count");

    const char* excessiveFrames[] = {
        runner.c_str(), rootString.c_str(), "3601", nullptr
    };
    check(launch(runner, 3, excessiveFrames) == 1,
          "runner rejects frame counts above the supported maximum");
    const char* tooFewFrames[] = { runner.c_str(), rootString.c_str(), "60", nullptr };
    const int shortRun = launch(runner, 3, tooFewFrames);
    check(shortRun == 1,
          "runner rejects frame counts below the playable-validation minimum");

    const std::string missingProject = (root / "does-not-exist").string();
    const char* missingProjectArgs[] = {
        runner.c_str(), missingProject.c_str(), "120", nullptr
    };
    const int missingRun = launch(runner, 3, missingProjectArgs);
    check(missingRun == 1,
          "runner reports a missing project as a validation failure");

    fs::remove_all(root, ec);
    if (failures != 0) {
        std::cerr << failures << " runner contract test(s) failed.\n";
        return 1;
    }
    std::cout << "All project validation runner contract tests passed.\n";
    return 0;
}
