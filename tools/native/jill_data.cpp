#include "core/data.h"
#include "core/version.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

void print_usage(const char* program) {
    std::cout << "Usage:\n"
              << "  " << program << " --check-data [DIRECTORY]\n"
              << "  " << program << " --version\n";
}

int check_data(const std::filesystem::path& root) {
    const jill::DataReport report = jill::inspect_data_directory(root);
    std::cout << "Data directory: " << report.root << '\n';
    for (const auto& error : report.errors) {
        std::cerr << "Error: " << error << '\n';
    }
    for (const auto& episode : report.episodes) {
        std::cout << "Episode " << episode.number << ": ";
        if (!episode.executable_found) {
            std::cout << "executable not found\n";
        } else if (!episode.supported_version) {
            std::cout << "unrecognized executable SHA-256 " << episode.executable_sha256 << '\n';
        } else {
            std::cout << "supported executable, " << episode.level_files.size() << " level/map file(s), "
                      << (episode.ready() ? "ready" : "incomplete") << '\n';
        }
        for (const auto& missing : episode.missing_files) {
            std::cout << "  missing: " << missing << '\n';
        }
    }
    return report.any_ready() ? 0 : 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 0;
    }
    const std::string command = argv[1];
    if (command == "--version") {
        std::cout << "jill-data " << jill::kVersion << '\n';
        return 0;
    }
    if (command == "--check-data") {
        const std::filesystem::path root = argc >= 3 ? std::filesystem::path(argv[2]) : std::filesystem::path("data");
        return check_data(root);
    }
    print_usage(argv[0]);
    return 1;
}
