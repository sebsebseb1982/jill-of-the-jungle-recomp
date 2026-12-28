#pragma once

#include "game/host.h"

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

// A machine without screen, sound or real time: the clock only advances when the game waits.
class HeadlessHost : public jill::Host {
public:
    void present(const jill::Screen::Page& page, const jill::Palette& palette) override {
        last_page = page;
        last_palette = palette;
        ++presented;
    }
    std::uint32_t ticks() override { return clock; }
    void wait_tick() override {
        ++clock;
        if (clock > limit) {
            throw jill::QuitRequested{};
        }
    }
    void wait_retrace() override {}
    bool key_pressed() override { return !keys.empty() && clock >= keys.front().first; }
    int read_key() override {
        const int key = keys.front().second;
        keys.pop_front();
        return key;
    }
    jill::HeldKeys held_keys() override { return held; }
    bool widescreen() const override { return wide; }
    void set_widescreen(bool enabled) override { wide = enabled; }
    bool smooth_pixels() const override { return smooth; }
    void set_smooth_pixels(bool enabled) override { smooth = enabled; }
    int picture_width() const override { return wide ? width : jill::Screen::kWidth; }
    jill::Updates updates() const override { return tools; }
    std::optional<bool> automatic_updates() const override { return automatic; }
    void set_automatic_updates(bool enabled) override { automatic = enabled; }
    void open_address(const std::string& url) override { opened = url; }
    jill::AudioSettings audio() const override { return settings; }
    void set_audio(const jill::AudioSettings& value) override { settings = value; }
    void play_speaker(std::span<const jill::SpeakerStep> steps) override {
        ++speaker_sounds;
        last_sound = steps.size();
    }
    void play_sound(std::span<const std::uint8_t> samples) override {
        ++sounds;
        last_sound = samples.size();
    }
    bool sound_playing() override { return false; }
    void enable_sound(bool enabled) override { sound_enabled = enabled; }
    void play_song(std::span<const std::byte>) override { ++songs; }
    bool song_playing() override { return songs != 0; }
    std::optional<std::vector<std::byte>> load_user_file(const std::string& name) override {
        const auto found = files.find(name);
        return found == files.end() ? std::nullopt : std::optional(found->second);
    }
    void save_user_file(const std::string& name, std::span<const std::byte> data) override {
        files[name] = {data.begin(), data.end()};
    }

    void type_at(std::uint32_t tick, int key) { keys.emplace_back(tick, key); }

    std::uint32_t clock = 0;
    std::uint32_t limit = UINT32_MAX;
    std::deque<std::pair<std::uint32_t, int>> keys; // typed once the clock reaches the tick
    jill::HeldKeys held;
    std::map<std::string, std::vector<std::byte>> files;
    jill::Screen::Page last_page{};
    jill::Palette last_palette{};
    int presented = 0;
    jill::AudioSettings settings;
    bool wide = false;
    bool smooth = false;
    int width = 432; // as for a 16:9 window
    jill::Updates tools;
    std::optional<bool> automatic;
    std::string opened; // the last address
    bool sound_enabled = true;
    int sounds = 0;
    int speaker_sounds = 0;
    int songs = 0;
    std::size_t last_sound = 0;
};
