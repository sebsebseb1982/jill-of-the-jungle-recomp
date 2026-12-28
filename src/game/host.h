#pragma once

#include "audio/device.h"
#include "core/self_update.h"
#include "core/update_checker.h"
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

// What the player can give another key to. The game menus always keep the original keys.
enum class Action { kLeft, kRight, kUp, kDown, kJump, kThrow };
inline constexpr std::size_t kActionCount = 6;

// Thrown by a host to unwind the game when the user closes the application.
struct QuitRequested {};

// Thrown by the game once a newer version has replaced the program, which has to start again.
struct RestartRequested {};

// What the menus need to update the program.
struct Updates {
    UpdateChecker* checker = nullptr; // nothing when the program must stay offline
    SelfUpdater* updater = nullptr;   // nothing when it cannot replace its own files
};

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
    virtual bool widescreen() const { return false; } // fill the window, whatever its shape
    virtual void set_widescreen(bool) {}              // also remembers it
    virtual bool smooth_pixels() const { return false; } // slanted edges instead of staircases
    virtual void set_smooth_pixels(bool) {}              // also remembers it
    virtual int picture_width() const { return Screen::kWidth; } // to draw; changes with the window

    virtual void use_player_keys(bool /*enabled*/) {} // the keys below, in play; the original ones in menus
    virtual std::string key_name(Action) const { return {}; } // in capitals, or nothing for the original keys
    virtual void capture_key(Action) {} // gives the action the next key pressed; Escape cancels
    virtual bool capturing_key() { return false; }
    virtual void reset_keys() {}

    virtual Updates updates() const { return {}; }
    virtual std::optional<bool> automatic_updates() const { return std::nullopt; } // nothing until the player answers
    virtual void set_automatic_updates(bool) {}                                    // also remembers it
    virtual void open_address(const std::string& /*url*/) {}                       // in the browser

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
