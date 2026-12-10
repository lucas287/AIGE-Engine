#include "aige/project/RecentProjects.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void expect(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        std::cerr << "[FAIL] " << message << '\n';
    }
}
}

int main() {
    const auto root = std::filesystem::temp_directory_path() / "aige_recent_projects_tests";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root, ec);

    aige::RecentProjects recent;
    for (int i = 0; i < 12; ++i) {
        const auto project = root / ("Project" + std::to_string(i));
        std::filesystem::create_directories(project, ec);
        std::ofstream config(project / "project.aige");
        config << "AIGE_PROJECT 1\nname \"Project\"\ndefault_scene \"Scenes/Main.aige\"\n";
        config.close();
        recent.add(project / "project.aige");
    }
    expect(recent.entries().size() == aige::RecentProjects::MaxProjects,
           "recent project list is limited to ten entries");
    expect(recent.entries().front().parent_path().filename() == "Project11",
           "newest project is first");

    const auto savedPath = root / "settings" / "recent.txt";
    expect(recent.save(savedPath), "recent projects save");
    aige::RecentProjects restored;
    expect(restored.load(savedPath), "recent projects load");
    expect(restored.entries().size() == 10, "recent projects restore ten entries");
    expect(restored.entries().front() == recent.entries().front(),
           "recent projects preserve order");

    restored.add(root / "Project11" / "project.aige");
    expect(restored.entries().front() == recent.entries().front() &&
           restored.entries().size() == 10,
           "adding existing project moves it to the top without duplication");

    std::filesystem::remove(root / "Project10" / "project.aige", ec);
    aige::RecentProjects pruned;
    expect(pruned.load(savedPath), "load list with missing project");
    expect(pruned.entries().size() == 9, "missing projects are ignored");

    std::filesystem::remove_all(root, ec);
    if (failures != 0) return 1;
    std::cout << "All recent project tests passed.\n";
    return 0;
}
