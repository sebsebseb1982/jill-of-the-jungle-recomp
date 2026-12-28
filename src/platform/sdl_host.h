#pragma once

#include "audio/mixer.h"
#include "engine/smoother.h"
#include "game/host.h"

#include <SDL.h>

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// "soundblaster", "speaker" or "off", in the settings file and on the command line.
const char* audio_device_name(AudioDevice device);
std::optional<AudioDevice> parse_audio_device(std::string_view name);

struct HostOptions {
    std::filesystem::path user_directory; // saves and settings
    bool fullscreen = false;
    bool hidden = false;
    int frames = 0; // quit after this many images, 0 for no limit
    std::optional<AudioDevice> music;  // override the remembered settings
    std::optional<AudioDevice> sounds;
    Updates updates;
};

// Runs the game in an SDL2 window, with the keyboard or a game controller.
class SdlHost final : public Host {
public:
    explicit SdlHost(const HostOptions& options);
    ~SdlHost() override;
    SdlHost(const SdlHost&) = delete;
    SdlHost& operator=(const SdlHost&) = delete;

    void set_title(const std::string& title);

    void present(const Screen::Page& page, const Palette& palette) override;
    std::uint32_t ticks() override;
    void wait_tick() override;
    void wait_retrace() override;

    bool key_pressed() override;
    int read_key() override;
    HeldKeys held_keys() override;
    void set_text_entry(bool enabled, std::size_t maximum) override;

    std::optional<bool> fullscreen() const override;
    void set_fullscreen(bool enabled) override;

    bool widescreen() const override { return widescreen_; }
    void set_widescreen(bool enabled) override;
    bool smooth_pixels() const override { return smooth_pixels_; }
    void set_smooth_pixels(bool enabled) override;
    int picture_width() const override;

    void use_player_keys(bool enabled) override;
    std::string key_name(Action action) const override;
    void capture_key(Action action) override { capturing_ = action; }
    bool capturing_key() override { return capturing_.has_value(); }
    void reset_keys() override;

    Updates updates() const override { return options_.updates; }
    std::optional<bool> automatic_updates() const override { return automatic_updates_; }
    void set_automatic_updates(bool enabled) override;
    void open_address(const std::string& url) override;

    AudioSettings audio() const override { return audio_settings_; }
    void set_audio(const AudioSettings& settings) override;
    void play_sound(std::span<const std::uint8_t> samples) override;
    void play_speaker(std::span<const SpeakerStep> steps) override;
    bool sound_playing() override;
    void enable_sound(bool enabled) override;
    void play_song(std::span<const std::byte> song) override;
    bool song_playing() override;

    std::optional<std::vector<std::byte>> load_user_file(const std::string& name) override;
    void save_user_file(const std::string& name, std::span<const std::byte> data) override;

private:
    struct Deleter {
        void operator()(SDL_Window* window) const { SDL_DestroyWindow(window); }
        void operator()(SDL_Renderer* renderer) const { SDL_DestroyRenderer(renderer); }
        void operator()(SDL_Texture* texture) const { SDL_DestroyTexture(texture); }
        void operator()(SDL_GameController* controller) const { SDL_GameControllerClose(controller); }
    };
    template <typename T>
    using Handle = std::unique_ptr<T, Deleter>;

    // Ends SDL after every handle below has been released.
    struct Library {
        Library();
        ~Library() { SDL_Quit(); }
    };

    struct Typed {
        int key = 0;
        bool chosen = false; // by a key that means something else in play
    };

    struct Button { // of the controller, seen as a direction key
        bool held = false;
        double repeat_at = 0;
    };

    double seconds() const;
    void pump();
    void pause(double until);
    void open_controller();
    void on_key(const SDL_KeyboardEvent& event);
    void on_text(const char* text);
    void type(int key) { keys_.push_back({key, false}); }
    void bind(SDL_Scancode code);
    bool is_chosen(SDL_Scancode code) const;
    std::optional<Action> action_of(SDL_Scancode code) const;
    void on_button(int button);
    void on_entry_button(int button);
    void update_directions();
    void redraw();
    void load_settings();
    void save_settings();
    std::filesystem::path user_path(const std::string& name) const;

    Library library_;
    HostOptions options_;
    Handle<SDL_Window> window_;
    Handle<SDL_Renderer> renderer_;
    Handle<SDL_Texture> image_;
    Handle<SDL_Texture> enlarged_;
    int enlarged_scale_ = 0;
    std::vector<std::uint32_t> pixels_;
    Screen::Page page_; // the last picture and its colors, for the smoother
    std::array<std::uint32_t, 256> colors_{};
    Smoother smoother_;
    Handle<SDL_GameController> controller_;
    bool fullscreen_ = false;
    bool widescreen_ = false;
    bool smooth_pixels_ = false;
    std::optional<bool> automatic_updates_;
    int image_width_ = 0; // of the last picture
    int presented_ = 0;

    std::uint64_t clock_start_ = 0;
    std::deque<Typed> keys_;
    std::array<SDL_Scancode, kActionCount> chosen_keys_{}; // SDL_SCANCODE_UNKNOWN for the original keys
    bool player_keys_ = false;
    bool chosen_text_ = false; // the text to come is that of a chosen key
    bool ignore_text_ = false; // that key does something else than typing
    std::optional<Action> capturing_;
    SDL_Scancode captured_ = SDL_SCANCODE_UNKNOWN; // still held, maybe
    HeldKeys tapped_; // pressed since held_keys was last read
    std::array<Button, 4> directions_{}; // up, down, left, right
    bool text_entry_ = false;
    std::string entry_; // letters picked with the controller
    std::size_t entry_maximum_ = 0;

    std::unique_ptr<Mixer> mixer_;
    SDL_AudioDeviceID audio_device_ = 0;
    AudioSettings audio_settings_;
};

} // namespace jill
