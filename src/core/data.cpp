#include "core/data.h"

#include "core/sha256.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <stdexcept>

namespace jill {
namespace {

constexpr std::array<std::string_view, 3> kExecutableHashes = {
    "8573cb9cb0f633a5670560d658bfa1bc85b8523331e8f476ef4b64151a030351",
    "b3ad6b7affa79a6ad655ccad1971c202ea7f16d4ff42b7c3141338e411e15d10",
    "dcd514bde1d08068e314d6c7a821d364faba43db0ffabb909f7f2d1755bf6c28",
};

bool is_level_name(const std::string& lower_name, int episode) {
    const std::string extension = ".jn" + std::to_string(episode);
    if (lower_name.size() <= extension.size() ||
        lower_name.compare(lower_name.size() - extension.size(), extension.size(), extension) != 0) {
        return false;
    }
    const std::string stem = lower_name.substr(0, lower_name.size() - extension.size());
    if (stem == "intro" || stem == "map") {
        return true;
    }
    return !stem.empty() && std::all_of(stem.begin(), stem.end(), [](unsigned char value) {
        return std::isdigit(value) != 0;
    });
}

} // namespace

std::string ascii_lower(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const unsigned char value : text) {
        result.push_back(value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : static_cast<char>(value));
    }
    return result;
}

DataDirectory::DataDirectory(const std::filesystem::path& root) : root_(root) {
    if (!std::filesystem::is_directory(root_)) {
        throw std::invalid_argument("Data root is not a directory: " + root_.string());
    }
    for (const auto& entry : std::filesystem::directory_iterator(root_)) {
        if (entry.is_regular_file()) {
            entries_.emplace(ascii_lower(entry.path().filename().string()), entry.path());
        }
    }
}

const std::filesystem::path* DataDirectory::find(std::string_view name) const {
    const auto iterator = entries_.find(ascii_lower(name));
    return iterator == entries_.end() ? nullptr : &iterator->second;
}

const std::map<std::string, std::filesystem::path>& DataDirectory::entries() const noexcept {
    return entries_;
}

const std::filesystem::path& DataDirectory::root() const noexcept {
    return root_;
}

bool EpisodeStatus::ready() const noexcept {
    const bool has_numeric_level = std::any_of(level_files.begin(), level_files.end(), [this](const std::string& name) {
        const std::string lower = ascii_lower(name);
        const std::string extension = ".jn" + std::to_string(number);
        if (lower.size() <= extension.size()) {
            return false;
        }
        const std::string stem = lower.substr(0, lower.size() - extension.size());
        return !stem.empty() && std::all_of(stem.begin(), stem.end(), [](unsigned char value) {
            return std::isdigit(value) != 0;
        });
    });
    return supported_version && missing_files.empty() && has_numeric_level;
}

bool DataReport::any_ready() const noexcept {
    return std::any_of(episodes.begin(), episodes.end(), [](const EpisodeStatus& episode) {
        return episode.ready();
    });
}

std::string_view expected_executable_sha256(int episode) {
    if (episode < 1 || episode > 3) {
        return {};
    }
    return kExecutableHashes[static_cast<std::size_t>(episode - 1)];
}

std::string_view launcher_sha256() {
    return "b6711c00cff1d9962725816af70f43307e45f5fe4258a304fe3066ffc45c6153";
}

DataReport inspect_data_directory(const std::filesystem::path& root) {
    DataReport report;
    report.root = root;
    report.directory_found = std::filesystem::is_directory(root);
    report.episodes.resize(3);
    for (std::size_t index = 0; index < report.episodes.size(); ++index) {
        report.episodes[index].number = static_cast<int>(index + 1);
    }
    if (!report.directory_found) {
        report.errors.push_back("Data directory not found: " + root.string());
        return report;
    }

    try {
        const DataDirectory directory(root);
        for (auto& status : report.episodes) {
            const std::string suffix = std::to_string(status.number);
            const std::string executable_name = "jjfile" + suffix + ".exe";
            const std::array<std::string, 5> core_files = {
                executable_name,
                "jill" + suffix + ".sha",
                "jill" + suffix + ".vcl",
                "jill" + suffix + ".cfg",
                "jill.dma",
            };
            for (const auto& name : core_files) {
                if (directory.find(name) == nullptr) {
                    status.missing_files.push_back(name);
                }
            }

            if (const auto* executable = directory.find(executable_name)) {
                status.executable_found = true;
                try {
                    status.executable_sha256 = sha256_file(*executable);
                    status.supported_version = status.executable_sha256 == expected_executable_sha256(status.number);
                } catch (const std::exception& error) {
                    report.errors.push_back(error.what());
                }
            }

            for (const auto& [lower_name, path] : directory.entries()) {
                if (is_level_name(lower_name, status.number)) {
                    status.level_files.push_back(path.filename().string());
                }
            }
            std::sort(status.level_files.begin(), status.level_files.end());
        }
    } catch (const std::exception& error) {
        report.errors.push_back(error.what());
    }
    return report;
}

} // namespace jill
