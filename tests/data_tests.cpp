#include "core/data.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

void check(bool condition, int line) {
    if (!condition) {
        std::cerr << "Check failed at line " << line << '\n';
        std::exit(1);
    }
}

void touch(const std::filesystem::path& path) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.put('\0');
}

} // namespace

#define CHECK(expression) check((expression), __LINE__)

int main() {
    const auto root = std::filesystem::temp_directory_path() / "jill-recomp-data-tests";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);

    for (const std::string name : {"JJFILE1.EXE", "jIlL1.ShA", "JILL1.VCL", "JILL1.CFG", "JILL.DMA", "1.JN1", "INTRO.JN1"}) {
        touch(root / name);
    }

    const jill::DataDirectory directory(root);
    CHECK(directory.find("jill1.sha") != nullptr);
    CHECK(directory.find("JILL1.SHA") != nullptr);
    CHECK(directory.find("missing.file") == nullptr);

    const jill::DataReport report = jill::inspect_data_directory(root);
    CHECK(report.directory_found);
    CHECK(report.episodes.size() == 3);
    const auto& first = report.episodes[0];
    CHECK(first.executable_found);
    CHECK(!first.supported_version);
    CHECK(first.missing_files.empty());
    CHECK(first.level_files.size() == 2);
    CHECK(!first.ready());
    CHECK(!report.any_ready());
    CHECK(jill::expected_executable_sha256(1).size() == 64);
    CHECK(jill::expected_executable_sha256(4).empty());

    const jill::DataReport missing = jill::inspect_data_directory(root / "absent");
    CHECK(!missing.directory_found);
    CHECK(!missing.errors.empty());

    std::filesystem::remove_all(root);
    std::cout << "Data tests passed\n";
    return 0;
}
