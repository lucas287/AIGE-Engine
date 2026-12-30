#include "aige/project/Project.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <system_error>
#include <utility>

namespace aige {
namespace {

void setError(std::string* output, const std::string& message) {
    if (output) *output = message;
}

bool validProjectName(const std::string& name) {
    if (name.empty() || name.size() > 127 || name.back() == ' ' || name.back() == '.') return false;
    for (unsigned char ch : name) {
        if (ch < 32 || ch == '<' || ch == '>' || ch == ':' || ch == '"' ||
            ch == '/' || ch == '\\\\' || ch == '|' || ch == '?' || ch == '*') return false;
    }
    std::string deviceName = name.substr(0, name.find('.'));
    std::transform(deviceName.begin(), deviceName.end(), deviceName.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    if (deviceName == "CON" || deviceName == "PRN" || deviceName == "AUX" || deviceName == "NUL")
        return false;
    if (deviceName.size() == 4 &&
        (deviceName.rfind("COM", 0) == 0 || deviceName.rfind("LPT", 0) == 0) &&
        deviceName[3] >= '1' && deviceName[3] <= '9') return false;
    return true;
}

bool validRelativeScenePath(const std::string& value) {
    if (value.empty()) return false;
    const std::filesystem::path path(value);
    if (path.is_absolute() || path.has_root_name() || path.has_root_directory()) return false;
    for (const auto& part : path) {
        if (part == "..") return false;
    }
    return path.extension() == ".aige";
}

} // namespace

bool Project::create(
    const std::filesystem::path& directory,
    const std::string& name,
    Project& output,
    std::string* error
) {
    if (directory.empty() || !validProjectName(name)) {
        setError(error, "Invalid project directory or name.");
        return false;
    }

    std::error_code ec;
    const auto root = std::filesystem::absolute(directory, ec).lexically_normal();
    if (ec) {
        setError(error, "Could not resolve project directory: " + ec.message());
        return false;
    }

    const bool configExists = std::filesystem::exists(root / ConfigFileName, ec);
    if (ec) {
        setError(error, "Could not inspect project directory: " + ec.message());
        return false;
    }
    if (configExists) {
        setError(error, "AIGE project already exists in this directory.");
        return false;
    }

    std::filesystem::create_directories(root / "Assets", ec);
    if (ec) {
        setError(error, "Could not create Assets directory: " + ec.message());
        return false;
    }
    std::filesystem::create_directories(root / "Scenes", ec);
    if (ec) {
        setError(error, "Could not create Scenes directory: " + ec.message());
        return false;
    }
    std::filesystem::create_directories(root / "Scripts", ec);
    if (ec) {
        setError(error, "Could not create Scripts directory: " + ec.message());
        return false;
    }

    Project created;
    created.name_ = name;
    created.rootPath_ = root;
    if (!created.save(error)) return false;

    output = std::move(created);
    return true;
}

bool Project::createInParent(
    const std::filesystem::path& parentDirectory,
    const std::string& name,
    Project& output,
    std::string* error
) {
    if (parentDirectory.empty() || !validProjectName(name)) {
        setError(error, "Invalid project parent directory or name.");
        return false;
    }

    std::error_code ec;
    const auto parent = std::filesystem::absolute(parentDirectory, ec).lexically_normal();
    if (ec || !std::filesystem::is_directory(parent, ec) || ec) {
        setError(error, "Project parent directory does not exist or is inaccessible.");
        return false;
    }

    const auto projectDirectory = parent / name;
    if (!std::filesystem::create_directory(projectDirectory, ec)) {
        if (!ec) {
            setError(error, "A folder with this project name already exists. Choose another name or location.");
        } else {
            setError(error, "Could not reserve project destination: " + ec.message());
        }
        return false;
    }

    if (create(projectDirectory, name, output, error)) return true;

    std::error_code cleanupError;
    std::filesystem::remove_all(projectDirectory, cleanupError);
    return false;
}

bool Project::open(
    const std::filesystem::path& path,
    Project& output,
    std::string* error
) {
    if (path.empty()) {
        setError(error, "Project path is empty.");
        return false;
    }

    std::error_code ec;
    const auto candidate = std::filesystem::absolute(path, ec).lexically_normal();
    if (ec) {
        setError(error, "Could not resolve project path: " + ec.message());
        return false;
    }
    const auto config = std::filesystem::is_directory(candidate, ec)
        ? candidate / ConfigFileName
        : candidate;
    if (ec || !std::filesystem::is_regular_file(config, ec) || ec) {
        setError(error, "Project configuration file was not found.");
        return false;
    }

    std::ifstream file(config);
    std::string signature;
    int version = 0;
    std::string nameKey;
    std::string projectName;
    std::string sceneKey;
    std::string defaultScene;
    if (!(file >> signature >> version) || signature != "AIGE_PROJECT" || version != 1 ||
        !(file >> nameKey >> std::quoted(projectName)) || nameKey != "name" ||
        !(file >> sceneKey >> std::quoted(defaultScene)) || sceneKey != "default_scene") {
        setError(error, "Project configuration is invalid or unsupported.");
        return false;
    }
    file >> std::ws;
    if (!file.eof() || !validProjectName(projectName) ||
        !validRelativeScenePath(defaultScene)) {
        setError(error, "Project configuration contains invalid values.");
        return false;
    }

    Project opened;
    opened.name_ = std::move(projectName);
    opened.rootPath_ = config.parent_path();
    opened.defaultScene_ = std::move(defaultScene);

    if (!std::filesystem::is_directory(opened.assetsPath(), ec) || ec ||
        !std::filesystem::is_directory(opened.scenesPath(), ec) || ec ||
        !std::filesystem::is_directory(opened.scriptsPath(), ec) || ec) {
        setError(error, "Project is missing Assets, Scenes or Scripts directory.");
        return false;
    }

    output = std::move(opened);
    return true;
}

bool Project::save(std::string* error) const {
    if (rootPath_.empty() || !validProjectName(name_) ||
        !validRelativeScenePath(defaultScene_)) {
        setError(error, "Project contains invalid settings.");
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(rootPath_, ec);
    if (ec) {
        setError(error, "Could not create project directory: " + ec.message());
        return false;
    }

    const std::filesystem::path temporary = configPath().string() + ".tmp";
    const std::filesystem::path backup = configPath().string() + ".bak";
    {
        std::ofstream file(temporary, std::ios::out | std::ios::trunc);
        if (!file) {
            setError(error, "Could not write project configuration.");
            return false;
        }
        file << "AIGE_PROJECT 1\n";
        file << "name " << std::quoted(name_) << '\n';
        file << "default_scene " << std::quoted(defaultScene_) << '\n';
        file.flush();
        if (!file.good()) {
            file.close();
            std::filesystem::remove(temporary, ec);
            setError(error, "Failed while writing project configuration.");
            return false;
        }
    }

    ec.clear();
    const bool hadOriginal = std::filesystem::exists(configPath(), ec);
    if (ec) {
        const std::string message = ec.message();
        std::filesystem::remove(temporary, ec);
        setError(error, "Could not inspect existing project configuration: " + message);
        return false;
    }
    if (hadOriginal) {
        std::filesystem::remove(backup, ec);
        ec.clear();
        std::filesystem::rename(configPath(), backup, ec);
        if (ec) {
            const std::string message = ec.message();
            std::filesystem::remove(temporary, ec);
            setError(error, "Could not back up project configuration: " + message);
            return false;
        }
    }

    ec.clear();
    std::filesystem::rename(temporary, configPath(), ec);
    if (ec) {
        const std::string message = ec.message();
        if (hadOriginal) {
            std::error_code restoreError;
            std::filesystem::rename(backup, configPath(), restoreError);
        }
        std::filesystem::remove(temporary, ec);
        setError(error, "Could not finalize project configuration: " + message);
        return false;
    }

    if (hadOriginal) std::filesystem::remove(backup, ec);
    return true;
}

bool Project::setName(const std::string& name) {
    if (!validProjectName(name)) return false;
    name_ = name;
    return true;
}

bool Project::setDefaultScene(const std::string& relativePath) {
    if (!validRelativeScenePath(relativePath)) return false;
    defaultScene_ = relativePath;
    return true;
}

} // namespace aige
