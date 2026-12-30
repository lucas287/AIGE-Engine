#pragma once

#include <filesystem>
#include <string>

namespace aige {

class Project {
public:
    static constexpr const char* ConfigFileName = "project.aige";

    static bool create(
        const std::filesystem::path& directory,
        const std::string& name,
        Project& output,
        std::string* error = nullptr
    );

    static bool createInParent(
        const std::filesystem::path& parentDirectory,
        const std::string& name,
        Project& output,
        std::string* error = nullptr
    );

    static bool open(
        const std::filesystem::path& path,
        Project& output,
        std::string* error = nullptr
    );

    bool save(std::string* error = nullptr) const;

    const std::string& name() const { return name_; }
    const std::filesystem::path& rootPath() const { return rootPath_; }
    std::filesystem::path assetsPath() const { return rootPath_ / "Assets"; }
    std::filesystem::path scenesPath() const { return rootPath_ / "Scenes"; }
    std::filesystem::path scriptsPath() const { return rootPath_ / "Scripts"; }
    std::filesystem::path configPath() const { return rootPath_ / ConfigFileName; }
    const std::string& defaultScene() const { return defaultScene_; }
    bool setName(const std::string& name);
    bool setDefaultScene(const std::string& relativePath);

private:
    std::string name_;
    std::filesystem::path rootPath_;
    std::string defaultScene_{"Scenes/Main.aige"};
};

} // namespace aige
