// The keys chosen by the player, from the events of SDL to what the game reads, without a real keyboard.
#define SDL_MAIN_HANDLED
#include "check.h"
#include "platform/sdl_host.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace jill;

void press(SDL_Scancode code, const char* text = "", bool repeated = false) {
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.state = SDL_PRESSED;
    event.key.repeat = repeated ? 1 : 0;
    event.key.keysym.scancode = code;
    event.key.keysym.sym = SDL_GetKeyFromScancode(code);
    CHECK(SDL_PushEvent(&event) == 1);
    if (*text != '\0') {
        event = {};
        event.type = SDL_TEXTINPUT;
        event.text.text[0] = *text;
        CHECK(SDL_PushEvent(&event) == 1);
    }
}

void button(SDL_GameControllerButton which, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.cbutton.button = static_cast<Uint8>(which);
    CHECK(SDL_PushEvent(&event) == 1);
}

std::vector<int> typed(SdlHost& host) {
    std::vector<int> keys;
    while (host.key_pressed()) {
        keys.push_back(host.read_key());
    }
    return keys;
}

void choose(SdlHost& host, Action action, SDL_Scancode code, const char* text = "") {
    host.use_player_keys(false);
    host.capture_key(action);
    press(code, text);
    press(code, text, true); // still held
    CHECK(typed(host).empty());
    CHECK(!host.capturing_key());
}

void test_chosen_keys(SdlHost& host) {
    CHECK(host.key_name(Action::kLeft).empty());
    choose(host, Action::kLeft, SDL_SCANCODE_A, "a");
    CHECK(host.key_name(Action::kLeft) == "A");
    host.held_keys();

    // In play, the letter moves Jill and is not typed; the original key no longer does anything.
    host.use_player_keys(true);
    press(SDL_SCANCODE_A, "a");
    CHECK(typed(host) == std::vector<int>{key::kLeft});
    CHECK(host.held_keys().left);
    press(SDL_SCANCODE_LEFT);
    CHECK(!host.held_keys().left);
    press(SDL_SCANCODE_S, "s");
    typed(host);
    press(SDL_SCANCODE_S, "s");
    CHECK(typed(host) == std::vector<int>{'s'});

    // Menus and names keep the original keys.
    host.use_player_keys(false);
    press(SDL_SCANCODE_A, "a");
    CHECK(typed(host) == std::vector<int>{'a'});
    CHECK(!host.held_keys().left);
    press(SDL_SCANCODE_LEFT);
    CHECK(typed(host) == std::vector<int>{key::kLeft});
    CHECK(host.held_keys().left);
    host.set_text_entry(true, 7);
    press(SDL_SCANCODE_A, "a");
    CHECK(typed(host) == std::vector<int>{'a'});
    host.set_text_entry(false, 0);

    // A key held while a menu closes must not become a command.
    press(SDL_SCANCODE_A, "a");
    press(SDL_SCANCODE_S, "s");
    CHECK(host.key_pressed());
    host.use_player_keys(true);
    CHECK(typed(host) == std::vector<int>{'s'});
    host.held_keys();
}

// M + Start on a handheld: both held, whatever the screen.
void test_exit_hotkey(SdlHost& host) {
    button(SDL_CONTROLLER_BUTTON_GUIDE, true);
    button(SDL_CONTROLLER_BUTTON_GUIDE, false);
    button(SDL_CONTROLLER_BUTTON_START, true);
    button(SDL_CONTROLLER_BUTTON_START, false);
    typed(host); // Start alone does not leave.
    button(SDL_CONTROLLER_BUTTON_GUIDE, true);
    button(SDL_CONTROLLER_BUTTON_START, true);
    bool left = false;
    try {
        typed(host);
    } catch (const QuitRequested&) {
        left = true;
    }
    CHECK(left);
    button(SDL_CONTROLLER_BUTTON_GUIDE, false);
    button(SDL_CONTROLLER_BUTTON_START, false);
    typed(host);
}

void test_conflicts(SdlHost& host) {
    // One of the original keys of another action: the others remain.
    choose(host, Action::kJump, SDL_SCANCODE_LCTRL);
    CHECK(host.key_name(Action::kThrow).empty());
    host.held_keys();
    host.use_player_keys(true);
    press(SDL_SCANCODE_LCTRL);
    HeldKeys keys = host.held_keys();
    CHECK(keys.shift && !keys.alt);
    press(SDL_SCANCODE_RCTRL);
    keys = host.held_keys();
    CHECK(!keys.shift && keys.alt);

    // A key already chosen: the action that loses it gets its original keys back.
    choose(host, Action::kRight, SDL_SCANCODE_A, "a");
    CHECK(host.key_name(Action::kRight) == "A");
    CHECK(host.key_name(Action::kLeft).empty());

    // Escape gives up; the keys that open the menus are refused.
    host.use_player_keys(false);
    host.capture_key(Action::kUp);
    press(SDL_SCANCODE_F2);
    CHECK(typed(host).empty());
    CHECK(host.capturing_key());
    press(SDL_SCANCODE_ESCAPE);
    CHECK(typed(host).empty());
    CHECK(!host.capturing_key());
    CHECK(host.key_name(Action::kUp).empty());
    press(SDL_SCANCODE_ESCAPE);
    CHECK(typed(host) == std::vector<int>{key::kEscape});

    // A key without a name must not be taken for "no key".
    host.use_player_keys(true);
    press(SDL_SCANCODE_UNKNOWN);
    CHECK(typed(host).empty());
    keys = host.held_keys();
    CHECK(!keys.left && !keys.right && !keys.up && !keys.down && !keys.shift && !keys.alt);
}

void test_pictures(SdlHost& host) {
    const Palette palette{};
    for (const bool smooth : {false, true, false}) {
        host.set_smooth_pixels(smooth);
        for (const int width : {Screen::kWidth, Screen::kMaximumWidth, Screen::kWidth}) {
            Screen::Page page;
            page.width = width;
            page.pixels.assign(static_cast<std::size_t>(width) * Screen::kHeight, 1);
            host.present(page, palette);
        }
    }
    // Only a wide picture follows the window, by whole cells.
    CHECK(host.picture_width() == Screen::kWidth);
    host.set_widescreen(true);
    CHECK(host.picture_width() >= Screen::kWidth);
    CHECK(host.picture_width() <= Screen::kMaximumWidth);
    CHECK((host.picture_width() - Screen::kWidth) % 16 == 0);
    host.set_widescreen(false);
}

} // namespace

int main(int, char**) {
    SDL_SetMainReady();
    HostOptions options;
    options.user_directory = std::filesystem::temp_directory_path() / "jill-sdl-host-tests";
    options.hidden = true;
    const auto settings = options.user_directory / "settings.txt";
    std::filesystem::remove(settings);
    {
        SdlHost host(options);
        CHECK(!host.widescreen());
        CHECK(!host.smooth_pixels());
        test_chosen_keys(host);
        test_conflicts(host);
        test_pictures(host);
        host.set_widescreen(true);
        host.set_smooth_pixels(true);
        CHECK(host.audio() == AudioSettings{});
        host.set_audio({AudioDevice::kSpeaker, AudioDevice::kSoundBlaster, 70, 0});
    }
    {
        SdlHost host(options); // everything was remembered
        CHECK(host.widescreen());
        CHECK(host.smooth_pixels());
        CHECK(host.audio() == (AudioSettings{AudioDevice::kSpeaker, AudioDevice::kSoundBlaster, 70, 0}));
        CHECK(host.key_name(Action::kRight) == "A");
        CHECK(host.key_name(Action::kJump) == "LEFT CTRL");
        CHECK(host.key_name(Action::kLeft).empty());
        host.reset_keys();
        host.set_widescreen(false);
        host.set_smooth_pixels(false);
    }
    {
        SdlHost host(options);
        CHECK(!host.widescreen());
        CHECK(!host.smooth_pixels());
        CHECK(host.key_name(Action::kRight).empty());
        CHECK(host.key_name(Action::kJump).empty());
        test_exit_hotkey(host);
    }
    std::ofstream(settings) << "music_volume=900\nsound_volume=loud\n"; // written by hand, badly
    CHECK(SdlHost(options).audio() == AudioSettings{});
    std::filesystem::remove(settings);
    std::cout << "Keys and settings passed\n";
    return 0;
}
