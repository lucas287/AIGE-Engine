#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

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

std::string quote(const std::string& value) {
#ifdef _WIN32
    std::string result = "\"";
    for (const char ch : value) {
        if (ch == '"') result += '\\';
        result += ch;
    }
    result += '"';
    return result;
#else
    std::string result = "'";
    for (const char ch : value) {
        if (ch == '\'') result += "'\\''";
        else result += ch;
    }
    result += "'";
    return result;
#endif
}

int run(const std::string& runner, const std::string& arguments,
        const fs::path& outputPath, std::string& output) {
    const std::string command = quote(runner) + arguments + " > " +
        quote(outputPath.string()) + " 2>&1";
    const int status = std::system(command.c_str());
    std::ifstream stream(outputPath, std::ios::binary);
    output.assign(std::istreambuf_iterator<char>(stream),
                  std::istreambuf_iterator<char>());
#ifdef _WIN32
    return status;
#else
    return status == -1 ? status : (status >> 8);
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
    const fs::path outputPath = root / "runner-output.txt";
    std::string output;

    const int missingArguments = run(runner, "", outputPath, output);
    check(missingArguments == 2 &&
          output.find("Usage: aige_project_validation_runner") != std::string::npos,
          "runner rejects missing project arguments with usage guidance");

    const int tooFewFrames = run(runner, " " + quote(root.string()) + " 60",
                                 outputPath, output);
    check(tooFewFrames == 1 &&
          output.find("requires at least 120 frames") != std::string::npos,
          "runner rejects frame counts below the playable-validation minimum");

    const int missingProject = run(runner, " " + quote((root / "does-not-exist").string()) +
                                   " 120", outputPath, output);
    check(missingProject == 1 &&
          output.find("\"status\":\"failed\"") != std::string::npos &&
          output.find("Could not open project") != std::string::npos,
          "runner reports a missing project as a structured validation failure");

    fs::remove_all(root, ec);
    if (failures != 0) {
        std::cerr << failures << " runner contract test(s) failed.\n";
        return 1;
    }
    std::cout << "All project validation runner contract tests passed.\n";
    return 0;
}
