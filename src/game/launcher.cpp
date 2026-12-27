#include "game/launcher.h"

#include "core/binary_reader.h"
#include "core/data.h"
#include "core/sha256.h"

#include <algorithm>
#include <cstdlib>

namespace jill {
namespace {

constexpr std::size_t kPicture = 0x340 + 0x1A * 16 + 7; // after the MZ header, at 001A:0007
constexpr std::size_t kPictureSize = static_cast<std::size_t>(Screen::kWidth) * Screen::kHeight;
constexpr int kShades = 32;       // colors of the background, then of each choice
constexpr int kLogoColors = 160;  // the lines behind "Epic MegaGames"
constexpr int kLogoLength = 14;   // also the period of these lines
constexpr int kWallpaper = 8;     // period of the background
constexpr int kBright = 63;

// The original waited for the retrace before each third of the palette.
void show(Host& host, const Screen::Page& page, const Palette& palette) {
    host.present(page, palette);
    for (int i = 0; i < 3; ++i) {
        host.wait_retrace();
    }
}

int wrap(int value, int period) {
    return (value % period + period) % period;
}

} // namespace

std::optional<Launcher> Launcher::find(const std::filesystem::path& data) {
    const DataDirectory directory(data);
    const auto* path = directory.find("jjfile0.exe");
    if (path == nullptr || sha256_file(*path) != launcher_sha256()) {
        return std::nullopt;
    }
    return Launcher(read_file_bytes(*path));
}

Launcher::Launcher(std::span<const std::byte> executable) {
    const auto to_integer = [](std::byte value) { return std::to_integer<std::uint8_t>(value); };
    const auto pixels = executable.subspan(kPicture, kPictureSize);
    const auto palette = executable.subspan(kPicture + kPictureSize, palette_.size());
    pixels_.resize(pixels.size());
    std::transform(pixels.begin(), pixels.end(), pixels_.begin(), to_integer);
    std::transform(palette.begin(), palette.end(), palette_.begin(), to_integer);
}

// A wider picture continues the background, which repeats itself exactly.
Screen::Page Launcher::picture(int width) const {
    Screen::Page page;
    page.width = width;
    page.pixels.resize(static_cast<std::size_t>(width) * Screen::kHeight);
    const int margin = (width - Screen::kWidth) / 2;
    std::size_t at = 0;
    for (int y = 0; y < Screen::kHeight; ++y) {
        const std::uint8_t* row = pixels_.data() + y * Screen::kWidth;
        const bool line = row[0] >= kLogoColors;
        for (int x = -margin; x < width - margin; ++x) {
            const bool inside = x >= 0 && x < Screen::kWidth;
            page.pixels[at++] = row[inside ? x : line ? wrap(x, kLogoLength) : wrap(x, kWallpaper)];
        }
    }
    return page;
}

// Nothing is ever redrawn: each choice has its own colors. The current one pulses in a white frame, and
// the others are dimmed. At first the logo appears, then the choices, then the background.
Palette Launcher::shades(int time, int selected) const {
    Palette shades = palette_;
    const auto scale = [&shades](int color, int factor, int divisor) {
        for (int i = color * 3; i < color * 3 + 3; ++i) {
            auto& level = shades[static_cast<std::size_t>(i)];
            level = static_cast<std::uint8_t>(level * factor / divisor);
        }
    };
    const auto appear = [&](int color, int start) { scale(color, std::clamp(time - start, 0, kShades), kShades); };
    for (int choice = 1; choice <= kOrderingInfo; ++choice) {
        for (int color = choice * kShades; color < (choice + 1) * kShades; ++color) {
            if (choice == selected) {
                scale(color, std::abs((time & 15) - 8) + 24, 32);
            } else {
                scale(color, 5, 8);
            }
        }
        if (choice == selected) {
            std::fill_n(shades.begin() + (choice * kShades + 1) * 3, 3, static_cast<std::uint8_t>(kBright));
        }
    }
    for (int color = 0; color < kLogoColors; ++color) {
        const bool logo = color == 3 || color == 11;
        appear(color, logo ? 0 : color < kShades ? 2 * kShades : kShades);
    }
    for (int color = kLogoColors; color < kLogoColors + kLogoLength; ++color) {
        appear(color, 0);
    }
    return shades;
}

// To white, then to black.
void Launcher::flash(Host& host, const Screen::Page& page, const Palette& from) const {
    constexpr int kSteps = 16;
    Palette palette{};
    for (int step = kSteps; step >= 0; --step) {
        std::transform(from.begin(), from.end(), palette.begin(),
                       [step](std::uint8_t level) { return static_cast<std::uint8_t>(kBright - (kBright - level) * step / kSteps); });
        show(host, page, palette);
    }
    for (int step = kSteps - 1; step >= 0; --step) {
        palette.fill(static_cast<std::uint8_t>(step * 4));
        show(host, page, palette);
    }
}

int Launcher::choose(Host& host) const {
    static constexpr SpeakerStep kMove[] = {{5000, 1}, {10000, 1}, {SpeakerStep::kSilence, 1}};
    host.use_player_keys(false);
    host.play_song({}); // silence
    while (host.key_pressed()) {
        host.read_key();
    }
    host.held_keys();
    Screen::Page page = picture(host.picture_width());
    int selected = 1;
    bool released = false; // the button that ended an episode must not start another one
    for (int time = 0; true; time = time < 0x1000 ? time + 1 : time - 15) {
        if (const int width = host.picture_width(); width != page.width) {
            page = picture(width);
        }
        const Palette shown = shades(time, selected);
        show(host, page, shown);
        const HeldKeys held = host.held_keys();
        const bool button = held.shift || held.alt;
        bool confirmed = button && released;
        released = released || !button;
        const int before = selected;
        while (!confirmed && host.key_pressed()) {
            const int typed = host.read_key();
            switch (typed) {
            case key::kUp:
            case key::kLeft:
            case key::kPageUp: selected = std::max(selected - 1, 1); break;
            case key::kDown:
            case key::kRight:
            case key::kPageDown: selected = std::min(selected + 1, kOrderingInfo); break;
            case '1':
            case '2':
            case '3':
            case '4': selected = typed - '0'; break;
            case key::kEnter:
            case key::kSpace:
            case key::kMenu: confirmed = true; break;
            case key::kEscape: return kQuit;
            default: break;
            }
        }
        if (selected != before) {
            host.play_speaker(kMove);
        }
        if (confirmed) {
            std::vector<SpeakerStep> noise; // falls from 4000 Hz to nothing
            std::uint32_t seed = 1;
            for (int i = 1; i <= 100; ++i) {
                seed = seed * 0x08088405U + 1U;
                noise.push_back({static_cast<std::uint16_t>(2000 - i * 20 + static_cast<int>((seed >> 16U) % 2000) + 20), 1});
            }
            noise.push_back({SpeakerStep::kSilence, 1});
            host.play_speaker(noise);
            flash(host, page, shown);
            return selected;
        }
    }
}

} // namespace jill
