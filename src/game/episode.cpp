#include "game/episode.h"

#include "core/binary_reader.h"

#include <stdexcept>

namespace jill {
namespace {
constexpr std::size_t kMaximumFile = std::size_t{4} << 20U;
}

Episode::Episode(const std::filesystem::path& root, int number)
    : directory_(root),
      number_(number),
      exe_(require("jjfile" + std::to_string(number) + ".exe")),
      shapes_(parse_shapes(require("jill" + std::to_string(number) + ".sha"))),
      sounds_(parse_sounds(require("jill" + std::to_string(number) + ".vcl"))),
      tiles_(parse_tiles(require("jill.dma"))) {}

std::optional<std::vector<std::byte>> Episode::load(std::string_view name) const {
    const auto* path = directory_.find(name);
    if (path == nullptr) {
        return std::nullopt;
    }
    return read_file_bytes(*path, kMaximumFile);
}

std::vector<std::byte> Episode::require(const std::string& name) const {
    auto data = load(name);
    if (!data) {
        throw std::runtime_error("Missing game file: " + name);
    }
    return std::move(*data);
}

} // namespace jill
