#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

class DataDirectory {
public:
    explicit DataDirectory(const std::filesystem::path& root);

    const std::filesystem::path* find(std::string_view name) const;
    const std::map<std::string, std::filesystem::path>& entries() const noexcept;
    const std::filesystem::path& root() const noexcept;

private:
    std::filesystem::path root_;
    std::map<std::string, std::filesystem::path> entries_;
};

struct EpisodeStatus {
    int number = 0;
    bool executable_found = false;
    bool supported_version = false;
    std::string executable_sha256;
    std::vector<std::string> missing_files;
    std::vector<std::string> level_files;

    bool ready() const noexcept;
};

struct DataReport {
    std::filesystem::path root;
    bool directory_found = false;
    std::vector<EpisodeStatus> episodes;
    std::vector<std::string> errors;

    bool any_ready() const noexcept;
};

std::string_view expected_executable_sha256(int episode);
std::string_view launcher_sha256(); // JJFILE0.EXE, which is optional
DataReport inspect_data_directory(const std::filesystem::path& root);
std::string ascii_lower(std::string_view text);

} // namespace jill
