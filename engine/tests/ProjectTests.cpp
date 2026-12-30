#include "aige/project/Project.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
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
    namespace fs = std::filesystem;
    const fs::path testRoot = fs::temp_directory_path() / "AIGE_ProjectTests";
    std::error_code ec;
    fs::remove_all(testRoot, ec);
    fs::create_directories(testRoot, ec);
    check(!ec, "create temporary project test directory");
    if (ec) return 1;

    aige::Project project;
    std::string error;
    const fs::path projectDir = testRoot / "MyGame";
    check(aige::Project::create(projectDir, "My Game", project, &error),
          "create project and default folders");
    check(fs::is_directory(project.assetsPath()) &&
          fs::is_directory(project.scenesPath()) &&
          fs::is_directory(project.scriptsPath()),
          "create Assets, Scenes and Scripts directories");
    check(fs::is_regular_file(project.configPath()), "write project configuration");
    check(project.name() == "My Game", "preserve project name");

    aige::Project reopened;
    check(aige::Project::open(projectDir, reopened, &error), "open project from directory");
    check(reopened.name() == "My Game" &&
          reopened.defaultScene() == "Scenes/Main.aige",
          "restore project settings");
    check(aige::Project::open(project.configPath(), reopened, &error),
          "open project from configuration file");

    check(reopened.setName("Updated Game"), "accept valid project name update");
    check(!reopened.setName(""), "reject empty project name update");
    check(reopened.name() == "Updated Game", "invalid project name does not replace current name");
    check(reopened.setDefaultScene("Scenes/Intro.aige"), "accept project-relative scene path");
    check(!reopened.setDefaultScene("../outside.aige"), "reject scene path traversal");
    check(!reopened.setDefaultScene("C:/outside.aige"), "reject absolute scene path");
    check(!reopened.setDefaultScene("Scenes/Intro.txt"), "reject unsupported scene extension");
    check(reopened.save(&error), "save updated project settings");
    aige::Project settingsReloaded;
    check(aige::Project::open(projectDir, settingsReloaded, &error), "reload edited project settings");
    check(settingsReloaded.name() == "Updated Game" &&
          settingsReloaded.defaultScene() == "Scenes/Intro.aige",
          "persist edited project name and default scene");

    aige::Project prototypeProject;
    aige::Project officialProject;
    check(aige::Project::createInParent(testRoot, "Prototype", prototypeProject, &error),
          "create first project inside shared parent folder");
    check(aige::Project::createInParent(testRoot, "Official Game", officialProject, &error),
          "create second project with a different name in the same parent folder");
    check(prototypeProject.rootPath() != officialProject.rootPath() &&
          fs::is_regular_file(prototypeProject.configPath()) &&
          fs::is_regular_file(officialProject.configPath()),
          "keep differently named projects in separate project folders");
    const fs::path occupiedDirectory = testRoot / "Already Here";
    fs::create_directory(occupiedDirectory, ec);
    std::ofstream(occupiedDirectory / "keep.txt") << "preserve";
    aige::Project occupiedProject;
    check(!aige::Project::createInParent(testRoot, "Already Here", occupiedProject, &error),
          "refuse to adopt an existing non-project folder");
    check(fs::is_regular_file(occupiedDirectory / "keep.txt"),
          "preserve files in an existing folder when project creation is rejected");

    aige::Project repeatedProject;
    check(!aige::Project::createInParent(testRoot, "Prototype", repeatedProject, &error),
          "prevent overwriting a project with the same name");
    check(!aige::Project::createInParent(testRoot, "../Outside", repeatedProject, &error),
          "reject project names that could escape the parent folder");
    check(!aige::Project::createInParent(testRoot, "CON", repeatedProject, &error),
          "reject reserved Windows device names");

    aige::Project duplicate;
    check(!aige::Project::create(projectDir, "Duplicate", duplicate, &error),
          "refuse to overwrite an existing project");

    const fs::path malformedDir = testRoot / "Malformed";
    fs::create_directories(malformedDir / "Assets", ec);
    fs::create_directories(malformedDir / "Scenes", ec);
    fs::create_directories(malformedDir / "Scripts", ec);
    {
        std::ofstream config(malformedDir / aige::Project::ConfigFileName);
        config << "AIGE_PROJECT 99\nname \"Broken\"\ndefault_scene \"Scenes/Main.aige\"\n";
    }
    check(!aige::Project::open(malformedDir, duplicate, &error),
          "reject unsupported project format version");

    fs::remove_all(testRoot, ec);
    if (failures != 0) {
        std::cerr << failures << " project test(s) failed.\n";
        return 1;
    }
    std::cout << "All project tests passed.\n";
    return 0;
}
