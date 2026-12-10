#include "aige/project/RecentProjects.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <system_error>

namespace aige {
namespace {

std::filesystem::path normalize(const std::filesystem::path& path) {
    std::error_code ec;
    auto absolute = std::filesystem::absolute(path, ec);
    return (ec ? path : absolute).lexically_normal();
}

bool isProjectConfig(const std::filesystem::path& path) {
    std::error_code ec;
    return path.filename() == "project.aige" &&
        std::filesystem::is_regular_file(path, ec) && !ec;
}

} // namespace

void RecentProjects::add(const std::filesystem::path& projectConfigPath) {
    const auto normalized = normalize(projectConfigPath);
    if (!isProjectConfig(normalized)) return;

    entries_.erase(std::remove(entries_.begin(), entries_.end(), normalized), entries_.end());
    entries_.insert(entries_.begin(), normalized);
    if (entries_.size() > MaxProjects) entries_.resize(MaxProjects);
}

bool RecentProjects::load(const std::filesystem::path& filePath) {
    std::ifstream file(filePath);
    if (!file) {
        entries_.clear();
        return true;
    }

    std::vector<std::filesystem::path> loaded;
    std::string value;
    while (file >> std::quoted(value)) {
        const auto candidate = normalize(value);
        if (!isProjectConfig(candidate)) continue;
        if (std::find(loaded.begin(), loaded.end(), candidate) == loaded.end()) {
            loaded.push_back(candidate);
            if (loaded.size() == MaxProjects) break;
        }
    }
    if (file.bad()) return false;
    entries_ = std::move(loaded);
    return true;
}

bool RecentProjects::save(const std::filesystem::path& filePath) const {
    std::error_code ec;
    if (!filePath.parent_path().empty()) {
        std::filesystem::create_directories(filePath.parent_path(), ec);
        if (ec) return false;
    }

    auto temporary = filePath;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file) return false;
        for (const auto& entry : entries_) file << std::quoted(entry.string()) << '\n';
        file.flush();
        if (!file.good()) {
            file.close();
            std::filesystem::remove(temporary, ec);
            return false;
        }
    }

    ec.clear();
    std::filesystem::rename(temporary, filePath, ec);
    if (!ec) return true;

    // Windows does not replace an existing destination with rename.
    std::error_code removeError;
    std::filesystem::remove(filePath, removeError);
    ec.clear();
    std::filesystem::rename(temporary, filePath, ec);
    if (ec) std::filesystem::remove(temporary, removeError);
    return !ec;
}

} // namespace aige
