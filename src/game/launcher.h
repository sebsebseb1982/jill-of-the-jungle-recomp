#pragma once

#include "engine/screen.h"
#include "game/host.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace jill {

// The screen of JJFILE0.EXE, the program that starts one of the three episodes. Its picture is read
// from the user's own copy; without it, Game::choose_episode offers the same choice in a plain menu.
class Launcher {
public:
    static constexpr int kQuit = 0; // 1 to 3 are the episodes
    static constexpr int kOrderingInfo = 4;

    static std::optional<Launcher> find(const std::filesystem::path& data); // nothing if absent or unknown

    int choose(Host& host) const;

    Screen::Page picture(int width) const;
    Palette shades(int time, int selected) const; // time: images since the screen opened

private:
    explicit Launcher(std::span<const std::byte> executable);

    void flash(Host& host, const Screen::Page& page, const Palette& from) const;

    std::vector<std::uint8_t> pixels_;
    Palette palette_{};
};

} // namespace jill
