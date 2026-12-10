#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace aige {

class RecentProjects {
public:
    static constexpr std::size_t MaxProjects = 10;

    bool load(const std::filesystem::path& filePath);
    bool save(const std::filesystem::path& filePath) const;
    void add(const std::filesystem::path& projectConfigPath);
    const std::vector<std::filesystem::path>& entries() const { return entries_; }

private:
    std::vector<std::filesystem::path> entries_;
};

} // namespace aige
