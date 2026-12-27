#pragma once

#include "core/data.h"
#include "core/exe_image.h"
#include "core/formats.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// The read-only files of one episode, from the user's own copy of the game.
class Episode {
public:
    Episode(const std::filesystem::path& root, int number);

    int number() const noexcept { return number_; }
    const ExeImage& exe() const noexcept { return exe_; }
    const ShapeFile& shapes() const noexcept { return shapes_; }
    const SoundFile& sounds() const noexcept { return sounds_; }
    const std::vector<TileRecord>& tiles() const noexcept { return tiles_; }

    std::optional<std::vector<std::byte>> load(std::string_view name) const;

private:
    std::vector<std::byte> require(const std::string& name) const;

    DataDirectory directory_;
    int number_;
    ExeImage exe_;
    ShapeFile shapes_;
    SoundFile sounds_;
    std::vector<TileRecord> tiles_;
};

} // namespace jill
