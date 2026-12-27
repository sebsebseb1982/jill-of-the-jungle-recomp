#pragma once

#include "audio/device.h"
#include "engine/screen.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace jill {

using Palette = std::array<std::uint8_t, 768>; // 6-bit VGA components

struct HeldKeys {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool shift = false; // jump / select
    bool alt = false;   // use the current item
};

// Codes returned by Host::read_key: ASCII, or 0x80 | scan code for extended keys, as INT 16h gave them.
namespace key {
inline constexpr int kUp = 0xC8;
inline constexpr int kLeft = 0xCB;
inline constexpr int kRight = 0xCD;
inline constexpr int kDown = 0xD0;
inline constexpr int kPageUp = 0xC9;
inline constexpr int kPageDown = 0xD1;
inline constexpr int kF1 = 0xBB;
inline constexpr int kF2 = 0xBC;
inline constexpr int kMenu = 0xC4; // F10, or Start on a controller: opens a menu, or confirms inside one
inline constexpr int kBackspace = 8;
inline constexpr int kEnter = 13;
inline constexpr int kEscape = 27;
inline constexpr int kSpace = 32;
} // namespace key

// Thrown by a host to unwind the game when the user closes the application.
struct QuitRequested {};

// Everything the game needs from the machine. The original blocks in its menus and waits on the BIOS
// clock, so the game keeps that structure and the host decides what waiting means.
class Host {
public:
    virtual ~Host() = default;

    virtual void present(const Screen::Page& page, const Palette& palette) = 0;
    virtual std::uint32_t ticks() = 0; // BIOS clock, 1193182 / 65536 Hz
    virtual void wait_tick() = 0;      // returns once ticks() has advanced
    virtual void wait_retrace() = 0;   // one VGA frame, used by page flips and fades

    virtual bool key_pressed() = 0;
    virtual int read_key() = 0; // only after key_pressed()
    virtual HeldKeys held_keys() = 0;
    virtual void set_text_entry(bool /*enabled*/, std::size_t /*maximum*/) {} // maximum: letters accepted

    virtual std::optional<bool> fullscreen() const { return std::nullopt; } // nothing when there is no choice
    virtual void set_fullscreen(bool) {}

    virtual AudioSettings audio() const = 0;
    virtual void set_audio(const AudioSettings& settings) = 0; // also remembers them

    virtual void play_sound(std::span<const std::uint8_t> samples) = 0;
    virtual void play_speaker(std::span<const SpeakerStep> steps) = 0;
    virtual bool sound_playing() = 0;
    virtual void enable_sound(bool enabled) = 0;
    virtual void play_song(std::span<const std::byte> song) = 0; // repeats until replaced
    virtual bool song_playing() = 0;

    virtual std::optional<std::vector<std::byte>> load_user_file(const std::string& name) = 0;
    virtual void save_user_file(const std::string& name, std::span<const std::byte> data) = 0;
};

} // namespace jill
