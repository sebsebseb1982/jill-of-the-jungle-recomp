// Validates the user's own copy of the game. Skipped when no data directory is available.
#include "check.h"
#include "core/binary_reader.h"
#include "core/data.h"
#include "core/exe_image.h"
#include "core/formats.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {
constexpr int kSkipped = 77;
}

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "data";
    const jill::DataReport report = jill::inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", skipped\n";
        return kSkipped;
    }
    const jill::DataDirectory directory(root);
    const auto load = [&](const std::string& name) {
        const auto* path = directory.find(name);
        CHECK(path != nullptr);
        return jill::read_file_bytes(*path, std::size_t{1} << 20U);
    };
    std::size_t boards = 0;
    for (const auto& [name, path] : directory.entries()) {
        const std::string extension = jill::ascii_lower(path.extension().string());
        const std::string stem = jill::ascii_lower(path.stem().string());
        const bool save = stem.size() >= 7 && stem.starts_with("jn") && stem.substr(3, 4) == "save";
        if (extension == ".jn1" || extension == ".jn2" || extension == ".jn3" || extension == ".dem" ||
            stem == "temp" || save) {
            const auto bytes = jill::read_file_bytes(path, std::size_t{1} << 20U);
            if (bytes.empty()) {
                std::cout << "Empty file ignored: " << name << '\n';
                continue;
            }
            const auto written = jill::serialize_board(jill::parse_board(bytes));
            CHECK(written.size() <= bytes.size());
            if (!std::equal(written.begin(), written.end(), bytes.begin())) {
                std::cerr << "Round trip differs: " << name << '\n';
                return 1;
            }
            ++boards;
        }
    }
    std::cout << boards << " boards and saves round-trip\n";
    for (const auto& episode : report.episodes) {
        if (!episode.ready()) {
            continue;
        }
        const std::string n = std::to_string(episode.number);
        const jill::ExeImage exe(load("jjfile" + n + ".exe"));
        for (const char* symbol : {"_vgapal", "_leveltxt", "_inv_shape", "_inv_getmsg", "_fidgetseq", "_mapboard"}) {
            CHECK(exe.has_symbol(symbol));
        }
        CHECK(exe.word("_inv_shape") == 38);
        CHECK(!exe.text("_mapboard").empty());
        const auto shapes = jill::parse_shapes(load("jill" + n + ".sha"));
        CHECK(!shapes.tables[1].shapes.empty() && !shapes.tables[8].shapes.empty());
        const auto sounds = jill::parse_sounds(load("jill" + n + ".vcl"));
        CHECK(!sounds.sounds[1].empty());
        const auto configuration = load("jill" + n + ".cfg");
        CHECK(jill::serialize_configuration(jill::parse_configuration(configuration)).size() == configuration.size());
        std::cout << "Episode " << n << ": " << exe.symbol_count() << " symbols\n";
    }
    CHECK(jill::parse_tiles(load("jill.dma")).size() == 320);
    std::cout << "Asset tests passed\n";
    return 0;
}
