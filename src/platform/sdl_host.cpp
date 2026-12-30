#include "platform/sdl_host.h"

#include "core/binary_reader.h"
#include "platform/exit_hotkey.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace jill {
namespace {

constexpr double kTickRate = 1193182.0 / 65536;
constexpr double kRetraceRate = 70.086;
constexpr int kAudioRate = 48000;
constexpr std::size_t kKeyBuffer = 15; // as the BIOS
constexpr int kStickThreshold = 12000;
constexpr double kRepeatDelay = 0.40;
constexpr double kRepeatPeriod = 0.10;
constexpr const char* kSettingsFile = "settings.txt";

enum Direction : std::size_t { kDirectionUp, kDirectionDown, kDirectionLeft, kDirectionRight };
constexpr std::array<int, 4> kDirectionKeys = {key::kUp, key::kDown, key::kLeft, key::kRight};

// In the order of Action, with their names in the settings file.
constexpr std::array<std::array<SDL_Scancode, 4>, kActionCount> kOriginalKeys = {{
    {SDL_SCANCODE_LEFT, SDL_SCANCODE_KP_4},
    {SDL_SCANCODE_RIGHT, SDL_SCANCODE_KP_6},
    {SDL_SCANCODE_UP, SDL_SCANCODE_KP_8},
    {SDL_SCANCODE_DOWN, SDL_SCANCODE_KP_2},
    {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT},
    {SDL_SCANCODE_LALT, SDL_SCANCODE_RALT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL},
}};
constexpr std::array<const char*, kActionCount> kKeySettings = {"key_left", "key_right", "key_up", "key_down", "key_jump", "key_throw"};

void press(HeldKeys& keys, Action action) {
    switch (action) {
    case Action::kLeft: keys.left = true; break;
    case Action::kRight: keys.right = true; break;
    case Action::kUp: keys.up = true; break;
    case Action::kDown: keys.down = true; break;
    case Action::kJump: keys.shift = true; break;
    case Action::kThrow: keys.alt = true; break;
    }
}

// Leaves the volume as it is when the file does not give a number.
void read_volume(std::string_view value, int& volume) {
    int percent = 0;
    if (std::from_chars(value.data(), value.data() + value.size(), percent).ec == std::errc{}) {
        volume = std::clamp(percent, 0, AudioSettings::kFullVolume);
    }
}

// A wide window has the shape of the screen, and the original one that of the monitors of its time.
int window_width(int height, bool wide, int display) {
    SDL_DisplayMode mode{};
    if (!wide || SDL_GetDesktopDisplayMode(display, &mode) != 0 || mode.w <= 0 || mode.h <= 0) {
        return height * 4 / 3;
    }
    return height * mode.w / mode.h;
}

std::runtime_error sdl_error(const std::string& what) { return std::runtime_error(what + ": " + SDL_GetError()); }

// Keeps the audio callback out while the mixer changes.
class AudioLock {
public:
    explicit AudioLock(SDL_AudioDeviceID device) : device_(device) {
        if (device_ != 0) {
            SDL_LockAudioDevice(device_);
        }
    }
    ~AudioLock() {
        if (device_ != 0) {
            SDL_UnlockAudioDevice(device_);
        }
    }
    AudioLock(const AudioLock&) = delete;
    AudioLock& operator=(const AudioLock&) = delete;

private:
    SDL_AudioDeviceID device_;
};

void SDLCALL fill_audio(void* mixer, Uint8* stream, int size) {
    static_cast<Mixer*>(mixer)->render({reinterpret_cast<std::int16_t*>(stream), static_cast<std::size_t>(size) / 2});
}

int extended_key(SDL_Keycode code) {
    switch (code) {
    case SDLK_UP: return key::kUp;
    case SDLK_DOWN: return key::kDown;
    case SDLK_LEFT: return key::kLeft;
    case SDLK_RIGHT: return key::kRight;
    case SDLK_PAGEUP: return key::kPageUp;
    case SDLK_PAGEDOWN: return key::kPageDown;
    case SDLK_F1: return key::kF1;
    case SDLK_F2: return key::kF2;
    case SDLK_F10: return key::kMenu;
    case SDLK_BACKSPACE: return key::kBackspace;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return key::kEnter;
    case SDLK_ESCAPE: return key::kEscape;
    default: return 0;
    }
}

} // namespace

const char* audio_device_name(AudioDevice device) {
    switch (device) {
    case AudioDevice::kSoundBlaster: return "soundblaster";
    case AudioDevice::kSpeaker: return "speaker";
    default: return "off";
    }
}

std::optional<AudioDevice> parse_audio_device(std::string_view name) {
    for (const auto device : {AudioDevice::kSoundBlaster, AudioDevice::kSpeaker, AudioDevice::kNone}) {
        if (name == audio_device_name(device)) {
            return device;
        }
    }
    return std::nullopt;
}

SdlHost::Library::Library() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        throw sdl_error("SDL_Init");
    }
    // A machine without sound or controllers can still play.
    for (const Uint32 part : {SDL_INIT_AUDIO, SDL_INIT_GAMECONTROLLER}) {
        if (SDL_InitSubSystem(part) != 0) {
            std::cerr << "Warning: " << SDL_GetError() << '\n';
        }
    }
    watch_exit_hotkey();
}

SdlHost::SdlHost(const HostOptions& options) : options_(options), fullscreen_(options.fullscreen), mixer_(std::make_unique<Mixer>(kAudioRate)) {
    if (options_.user_directory.empty()) {
        if (char* path = SDL_GetPrefPath(nullptr, "jill-recomp")) {
            options_.user_directory = reinterpret_cast<const char8_t*>(path); // SDL gives UTF-8
            SDL_free(path);
        }
    }
    load_settings();
    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    flags |= options.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0;
    flags |= options.hidden ? SDL_WINDOW_HIDDEN : 0;
    window_.reset(SDL_CreateWindow("Jill of the Jungle", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, window_width(720, widescreen_, 0), 720, flags));
    if (!window_) {
        throw sdl_error("SDL_CreateWindow");
    }
    for (const Uint32 kind : {SDL_RENDERER_ACCELERATED, SDL_RENDERER_SOFTWARE}) {
        renderer_.reset(SDL_CreateRenderer(window_.get(), -1, kind));
        if (renderer_) {
            break;
        }
    }
    if (!renderer_) {
        throw sdl_error("SDL_CreateRenderer");
    }
    SDL_ShowCursor(fullscreen_ ? SDL_DISABLE : SDL_ENABLE);
    open_controller();
    SDL_StartTextInput();

    mixer_->set_devices(audio_settings_);
    SDL_AudioSpec wanted{};
    wanted.freq = kAudioRate;
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 2;
    wanted.samples = 1024;
    wanted.callback = fill_audio;
    wanted.userdata = mixer_.get();
    audio_device_ = SDL_OpenAudioDevice(nullptr, 0, &wanted, nullptr, 0);
    if (audio_device_ == 0) {
        std::cerr << "Warning: no sound: " << SDL_GetError() << '\n';
    } else {
        SDL_PauseAudioDevice(audio_device_, 0);
    }
    clock_start_ = SDL_GetPerformanceCounter();
}

SdlHost::~SdlHost() {
    if (audio_device_ != 0) {
        SDL_CloseAudioDevice(audio_device_);
    }
}

void SdlHost::set_title(const std::string& title) { SDL_SetWindowTitle(window_.get(), title.c_str()); }

// ---- Picture -----------------------------------------------------------------------------------

void SdlHost::present(const Screen::Page& page, const Palette& palette) {
    for (std::size_t i = 0; i < colors_.size(); ++i) {
        std::uint32_t color = 0xFF;
        for (std::size_t j = 0; j < 3; ++j) {
            const unsigned level = palette[i * 3 + j] & 0x3FU;
            color = color << 8 | level << 2 | level >> 4;
        }
        colors_[i] = color;
    }
    if (page.width != image_width_) {
        image_.reset(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, page.width, Screen::kHeight));
        if (!image_) {
            throw sdl_error("SDL_CreateTexture");
        }
        image_width_ = page.width;
        enlarged_scale_ = 0;
    }
    pixels_.resize(page.pixels.size());
    std::transform(page.pixels.begin(), page.pixels.end(), pixels_.begin(), [&](std::uint8_t pixel) { return colors_[pixel]; });
    SDL_UpdateTexture(image_.get(), nullptr, pixels_.data(), page.width * 4);
    page_ = page;
    redraw();
    if (++presented_ == options_.frames) {
        throw QuitRequested{};
    }
}

// The 320x200 picture filled a 4:3 screen; a wide one fills the window. It is first enlarged by a whole factor, then stretched
// smoothly, so that pixels keep their edges without looking uneven. The smoother, if chosen, does the first step.
void SdlHost::redraw() {
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(renderer_.get(), &width, &height);
    SDL_Rect area{};
    area.w = widescreen_ ? width : std::min(width, height * 4 / 3);
    area.h = widescreen_ ? height : area.w * 3 / 4;
    area.x = (width - area.w) / 2;
    area.y = (height - area.h) / 2;

    SDL_RendererInfo info{};
    int largest = Smoother::kMaximumScale;
    if (SDL_GetRendererInfo(renderer_.get(), &info) == 0 && info.max_texture_width > 0 && image_width_ > 0) {
        largest = std::clamp(info.max_texture_width / image_width_, 1, largest);
    }
    const int scale = std::clamp((area.h + Screen::kHeight - 1) / Screen::kHeight, 1, largest);
    if (scale != enlarged_scale_) {
        enlarged_scale_ = scale;
        enlarged_.reset(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_ARGB8888,
                                          smooth_pixels_ ? SDL_TEXTUREACCESS_STREAMING : SDL_TEXTUREACCESS_TARGET,
                                          image_width_ * scale, Screen::kHeight * scale));
        if (enlarged_) {
            SDL_SetTextureScaleMode(enlarged_.get(), SDL_ScaleModeLinear);
        }
    }
    SDL_Texture* source = image_.get();
    if (enlarged_ && smooth_pixels_) {
        const auto& smoothed = smoother_.enlarge(page_, colors_, scale);
        SDL_UpdateTexture(enlarged_.get(), nullptr, smoothed.data(), image_width_ * scale * 4);
        source = enlarged_.get();
    } else if (enlarged_ && SDL_SetRenderTarget(renderer_.get(), enlarged_.get()) == 0) {
        SDL_RenderCopy(renderer_.get(), image_.get(), nullptr, nullptr);
        SDL_SetRenderTarget(renderer_.get(), nullptr);
        source = enlarged_.get();
    }
    SDL_SetRenderDrawColor(renderer_.get(), 0, 0, 0, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderer_.get());
    SDL_RenderCopy(renderer_.get(), source, nullptr, &area);
    SDL_RenderPresent(renderer_.get());
}

// Started with --fullscreen, as on a handheld, the game stays so and does not offer the choice.
std::optional<bool> SdlHost::fullscreen() const { return options_.fullscreen ? std::nullopt : std::optional(fullscreen_); }

void SdlHost::set_fullscreen(bool enabled) {
    fullscreen_ = enabled;
    SDL_SetWindowFullscreen(window_.get(), enabled ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    SDL_ShowCursor(enabled ? SDL_DISABLE : SDL_ENABLE);
}

// Pixels were 1.2 times as high as wide. The width goes by whole cells, and redraw stretches the picture
// for the rest: a few percent, or more in a window narrower than 4:3, where nothing can be cut.
int SdlHost::picture_width() const {
    constexpr int kCell = 16;
    int width = 0;
    int height = 0;
    if (!widescreen_ || SDL_GetRendererOutputSize(renderer_.get(), &width, &height) != 0 || width <= 0 || height <= 0) {
        return widescreen_ && image_width_ != 0 ? image_width_ : Screen::kWidth; // minimized, maybe
    }
    const double wanted = Screen::kHeight * 1.2 * width / height;
    const int cells = static_cast<int>(std::lround((std::min<double>(wanted, Screen::kMaximumWidth) - Screen::kWidth) / kCell));
    return Screen::kWidth + std::max(cells, 0) * kCell;
}

// The window keeps its height and its center.
void SdlHost::set_widescreen(bool enabled) {
    widescreen_ = enabled;
    save_settings();
    if (fullscreen_ || (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MAXIMIZED) != 0) {
        return;
    }
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    SDL_GetWindowPosition(window_.get(), &x, &y);
    SDL_GetWindowSize(window_.get(), &width, &height);
    int wanted = window_width(height, enabled, SDL_GetWindowDisplayIndex(window_.get()));
    int left = x + (width - wanted) / 2;
    SDL_Rect desktop{};
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window_.get()), &desktop) == 0) {
        wanted = std::min(wanted, desktop.w);
        left = std::clamp(left, desktop.x, desktop.x + desktop.w - wanted);
    }
    SDL_SetWindowSize(window_.get(), wanted, height);
    SDL_SetWindowPosition(window_.get(), left, y);
}

// Seen in the next picture: the menu draws itself again.
void SdlHost::set_smooth_pixels(bool enabled) {
    smooth_pixels_ = enabled;
    enlarged_scale_ = 0; // needs another kind of texture
    save_settings();
}

// ---- Updates -----------------------------------------------------------------------------------

void SdlHost::set_automatic_updates(bool enabled) {
    automatic_updates_ = enabled;
    save_settings();
}

void SdlHost::open_address(const std::string& url) {
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (SDL_OpenURL(url.c_str()) == 0) {
        return;
    }
#endif
    std::cerr << "Warning: could not open " << url << '\n';
}

// ---- Time --------------------------------------------------------------------------------------

double SdlHost::seconds() const {
    return static_cast<double>(SDL_GetPerformanceCounter() - clock_start_) / static_cast<double>(SDL_GetPerformanceFrequency());
}

std::uint32_t SdlHost::ticks() { return static_cast<std::uint32_t>(seconds() * kTickRate); }

void SdlHost::pause(double until) {
    while (true) {
        pump();
        const double left = until - seconds();
        if (left <= 0) {
            return;
        }
        SDL_Delay(static_cast<Uint32>(std::clamp(left * 1000, 1.0, 5.0)));
    }
}

void SdlHost::wait_tick() { pause((ticks() + 1.0) / kTickRate + 1e-6); }

void SdlHost::wait_retrace() { pause(seconds() + 1 / kRetraceRate); }

// ---- Controls ----------------------------------------------------------------------------------

void SdlHost::open_controller() {
    for (int i = 0; !controller_ && i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i) == SDL_TRUE) {
            controller_.reset(SDL_GameControllerOpen(i));
        }
    }
}

void SdlHost::pump() {
    SDL_Event event{};
    while (SDL_PollEvent(&event) != 0) {
        switch (event.type) {
        case SDL_QUIT: throw QuitRequested{};
        case SDL_KEYDOWN: on_key(event.key); break;
        case SDL_TEXTINPUT: on_text(event.text.text); break;
        case SDL_CONTROLLERDEVICEADDED: open_controller(); break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (controller_ && event.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_.get()))) {
                controller_.reset();
                open_controller();
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN: on_button(event.cbutton.button); break;
        default: break;
        }
    }
    update_directions();
    while (keys_.size() > kKeyBuffer) {
        keys_.pop_back();
    }
}

// A key given to an action no longer has the meaning it had in the original game.
std::optional<Action> SdlHost::action_of(SDL_Scancode code) const {
    if (code == SDL_SCANCODE_UNKNOWN) {
        return std::nullopt;
    }
    if (player_keys_) {
        if (const auto chosen = std::find(chosen_keys_.begin(), chosen_keys_.end(), code); chosen != chosen_keys_.end()) {
            return static_cast<Action>(chosen - chosen_keys_.begin());
        }
    }
    for (std::size_t i = 0; i < kActionCount; ++i) {
        const auto& original = kOriginalKeys[i];
        if ((!player_keys_ || chosen_keys_[i] == SDL_SCANCODE_UNKNOWN) && std::find(original.begin(), original.end(), code) != original.end()) {
            return static_cast<Action>(i);
        }
    }
    return std::nullopt;
}

bool SdlHost::is_chosen(SDL_Scancode code) const {
    return code != SDL_SCANCODE_UNKNOWN && std::find(chosen_keys_.begin(), chosen_keys_.end(), code) != chosen_keys_.end();
}

void SdlHost::use_player_keys(bool enabled) {
    if (enabled && !player_keys_) { // a key held since a menu must not type its letter in play
        std::erase_if(keys_, [](const Typed& typed) { return typed.chosen; });
    }
    player_keys_ = enabled;
}

std::string SdlHost::key_name(Action action) const {
    const auto index = static_cast<std::size_t>(action);
    const SDL_Scancode code = chosen_keys_[index];
    if (code == SDL_SCANCODE_UNKNOWN) {
        const auto& original = kOriginalKeys[index];
        const bool left = std::any_of(original.begin(), original.end(), [this](SDL_Scancode key) { return key != SDL_SCANCODE_UNKNOWN && !is_chosen(key); });
        return left ? "" : "NONE";
    }
    // As printed on the keyboard, unless the game has no such letter.
    std::string name = SDL_GetKeyName(SDL_GetKeyFromScancode(code));
    if (name.empty() || std::any_of(name.begin(), name.end(), [](char c) { return c < ' ' || c > '~'; })) {
        name = SDL_GetScancodeName(code);
    }
    if (name.empty()) {
        return "KEY " + std::to_string(static_cast<int>(code));
    }
    std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    return name;
}

void SdlHost::reset_keys() {
    chosen_keys_.fill(SDL_SCANCODE_UNKNOWN);
    save_settings();
}

// Another action that had the key goes back to its original ones.
void SdlHost::bind(SDL_Scancode code) {
    switch (code) {
    case SDL_SCANCODE_UNKNOWN:
    case SDL_SCANCODE_F1: // these open the menus and change the window
    case SDL_SCANCODE_F2:
    case SDL_SCANCODE_F10:
    case SDL_SCANCODE_F11: return;
    case SDL_SCANCODE_ESCAPE: break;
    default:
        std::replace(chosen_keys_.begin(), chosen_keys_.end(), code, SDL_SCANCODE_UNKNOWN);
        chosen_keys_[static_cast<std::size_t>(*capturing_)] = code;
        save_settings();
        break;
    }
    capturing_.reset();
    captured_ = code;
}

void SdlHost::on_key(const SDL_KeyboardEvent& event) {
    const SDL_Keycode code = event.keysym.sym;
    const SDL_Scancode scancode = event.keysym.scancode;
    if (capturing_) {
        ignore_text_ = true;
        if (event.repeat == 0) {
            bind(scancode);
        }
        return;
    }
    if (scancode == captured_) {
        if (event.repeat != 0) {
            return;
        }
        captured_ = SDL_SCANCODE_UNKNOWN;
    }
    if (code == SDLK_F11 || (code == SDLK_RETURN && (event.keysym.mod & KMOD_ALT) != 0)) {
        if (event.repeat == 0) {
            set_fullscreen(!fullscreen_);
        }
        return;
    }
    const auto action = action_of(scancode);
    const bool chosen = !text_entry_ && is_chosen(scancode);
    chosen_text_ = chosen;
    ignore_text_ = chosen && player_keys_;
    if (chosen && player_keys_) {
        switch (*action) {
        case Action::kLeft: type(key::kLeft); break; // moves do end a pause
        case Action::kRight: type(key::kRight); break;
        case Action::kUp: type(key::kUp); break;
        case Action::kDown: type(key::kDown); break;
        default: break;
        }
    } else if (const int typed = extended_key(code); typed != 0) {
        keys_.push_back({typed, chosen});
    }
    if (action) { // a key tapped between two game ticks must still count
        press(tapped_, *action);
    }
}

void SdlHost::on_text(const char* text) {
    if (ignore_text_) {
        return;
    }
    for (; *text != '\0'; ++text) {
        const auto code = static_cast<unsigned char>(*text);
        if (code >= 0x20 && code < 0x7F) {
            keys_.push_back({code, chosen_text_});
        }
    }
}

void SdlHost::on_button(int button) {
    if (capturing_) { // the buttons keep their meaning: this only gives up
        capturing_.reset();
        return;
    }
    if (text_entry_) {
        // update_directions already handles the pad, with the stick and the repetition.
        if (button < SDL_CONTROLLER_BUTTON_DPAD_UP || button > SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            on_entry_button(button);
        }
        return;
    }
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: tapped_.shift = true; break;
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_X: tapped_.alt = true; break;
    case SDL_CONTROLLER_BUTTON_Y: type(key::kF1); break;
    case SDL_CONTROLLER_BUTTON_START: type(key::kMenu); break;
    case SDL_CONTROLLER_BUTTON_BACK: type(key::kEscape); break;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: type(key::kF2); break;
    default: break;
    }
}

// Names without a keyboard: up and down change the last letter, right adds one, left removes one.
void SdlHost::on_entry_button(int button) {
    static constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-!";
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: {
        std::size_t next = 0;
        if (!entry_.empty()) {
            const std::size_t step = button == SDL_CONTROLLER_BUTTON_DPAD_UP ? 1 : kLetters.size() - 1;
            next = (kLetters.find(entry_.back()) + step) % kLetters.size();
            entry_.pop_back();
            type(key::kBackspace);
        }
        entry_ += kLetters[next];
        type(static_cast<unsigned char>(entry_.back()));
        break;
    }
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        if (entry_.size() >= entry_maximum_) { // the game would refuse it too
            break;
        }
        entry_ += kLetters[0];
        type(static_cast<unsigned char>(kLetters[0]));
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_B:
        if (!entry_.empty()) {
            entry_.pop_back();
        }
        type(key::kBackspace);
        break;
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_START: type(key::kEnter); break;
    case SDL_CONTROLLER_BUTTON_BACK: type(key::kEscape); break;
    default: break;
    }
}

// The pad and the stick also type arrow keys, with the repetition of a keyboard.
void SdlHost::update_directions() {
    if (!controller_) {
        directions_.fill({});
        return;
    }
    SDL_GameController* pad = controller_.get();
    const auto pressed = [pad](SDL_GameControllerButton button) { return SDL_GameControllerGetButton(pad, button) != 0; };
    const int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    const int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    const std::array<bool, 4> held = {
        pressed(SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -kStickThreshold,
        pressed(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > kStickThreshold,
        pressed(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -kStickThreshold,
        pressed(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > kStickThreshold,
    };
    const double now = seconds();
    for (std::size_t i = 0; i < held.size(); ++i) {
        Button& button = directions_[i];
        const bool first = held[i] && !button.held;
        button.held = held[i];
        if (!held[i] || (!first && now < button.repeat_at)) {
            continue;
        }
        button.repeat_at = now + (first ? kRepeatDelay : kRepeatPeriod);
        if (text_entry_) {
            on_entry_button(SDL_CONTROLLER_BUTTON_DPAD_UP + static_cast<int>(i));
            continue;
        }
        if (first) {
            (i == kDirectionUp ? tapped_.up : i == kDirectionDown ? tapped_.down : i == kDirectionLeft ? tapped_.left : tapped_.right) = true;
        }
        type(kDirectionKeys[i]);
    }
}

bool SdlHost::key_pressed() {
    pump();
    return !keys_.empty();
}

int SdlHost::read_key() {
    const int typed = keys_.front().key;
    keys_.pop_front();
    return typed;
}

HeldKeys SdlHost::held_keys() {
    pump();
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    const auto button = [this](SDL_GameControllerButton which) {
        return controller_ && !text_entry_ && SDL_GameControllerGetButton(controller_.get(), which) != 0;
    };
    HeldKeys keys = std::exchange(tapped_, {});
    for (int i = SDL_SCANCODE_UNKNOWN + 1; i < SDL_NUM_SCANCODES; ++i) {
        if (state[i] == 0) {
            continue;
        }
        if (const auto action = action_of(static_cast<SDL_Scancode>(i))) {
            press(keys, *action);
        }
    }
    keys.up |= directions_[kDirectionUp].held;
    keys.down |= directions_[kDirectionDown].held;
    keys.left |= directions_[kDirectionLeft].held;
    keys.right |= directions_[kDirectionRight].held;
    keys.shift |= button(SDL_CONTROLLER_BUTTON_A);
    keys.alt |= button(SDL_CONTROLLER_BUTTON_B) || button(SDL_CONTROLLER_BUTTON_X);
    return keys;
}

void SdlHost::set_text_entry(bool enabled, std::size_t maximum) {
    text_entry_ = enabled;
    entry_maximum_ = maximum;
    entry_.clear();
}

// ---- Sound -------------------------------------------------------------------------------------

void SdlHost::set_audio(const AudioSettings& settings) {
    audio_settings_ = settings;
    {
        const AudioLock lock(audio_device_);
        mixer_->set_devices(settings);
    }
    save_settings();
}

void SdlHost::play_sound(std::span<const std::uint8_t> samples) {
    const AudioLock lock(audio_device_);
    mixer_->play_sound(samples);
}

void SdlHost::play_speaker(std::span<const SpeakerStep> steps) {
    const AudioLock lock(audio_device_);
    mixer_->play_speaker(steps);
}

bool SdlHost::sound_playing() {
    const AudioLock lock(audio_device_);
    return audio_device_ != 0 && mixer_->sound_playing();
}

void SdlHost::enable_sound(bool enabled) {
    const AudioLock lock(audio_device_);
    mixer_->enable_sound(enabled);
}

void SdlHost::play_song(std::span<const std::byte> song) {
    const AudioLock lock(audio_device_);
    mixer_->play_song(song);
}

bool SdlHost::song_playing() {
    const AudioLock lock(audio_device_);
    return mixer_->song_playing();
}

// ---- Files -------------------------------------------------------------------------------------

std::filesystem::path SdlHost::user_path(const std::string& name) const { return options_.user_directory / name; }

std::optional<std::vector<std::byte>> SdlHost::load_user_file(const std::string& name) {
    std::error_code error;
    if (options_.user_directory.empty() || !std::filesystem::is_regular_file(user_path(name), error)) {
        return std::nullopt;
    }
    return read_file_bytes(user_path(name));
}

// Written aside then renamed, so that a crash never leaves half a save. A failure is reported but does
// not stop the game.
void SdlHost::save_user_file(const std::string& name, std::span<const std::byte> data) {
    if (options_.user_directory.empty()) {
        std::cerr << "Warning: no directory to save " << name << '\n';
        return;
    }
    const auto target = user_path(name);
    const auto partial = user_path(name + ".tmp");
    std::error_code error;
    std::filesystem::create_directories(options_.user_directory, error);
    {
        std::ofstream stream(partial, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        stream.close();
        if (!stream) {
            std::cerr << "Warning: could not write " << partial << '\n';
            return;
        }
    }
    std::filesystem::rename(partial, target, error);
    if (error) {
        std::cerr << "Warning: could not write " << target << ": " << error.message() << '\n';
    }
}

void SdlHost::load_settings() {
    std::ifstream stream(user_path(kSettingsFile));
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const auto equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const std::string_view name = std::string_view(line).substr(0, equals);
        const std::string_view value = std::string_view(line).substr(equals + 1);
        if (name == "widescreen") {
            widescreen_ = value == "yes";
            continue;
        }
        if (name == "automatic_updates") {
            automatic_updates_ = value == "yes";
            continue;
        }
        if (name == "smooth_pixels") {
            smooth_pixels_ = value == "yes";
            continue;
        }
        if (name == "music_volume") {
            read_volume(value, audio_settings_.music_volume);
            continue;
        }
        if (name == "sound_volume") {
            read_volume(value, audio_settings_.sound_volume);
            continue;
        }
        if (const auto setting = std::find(kKeySettings.begin(), kKeySettings.end(), name); setting != kKeySettings.end()) {
            int code = 0;
            std::from_chars(value.data(), value.data() + value.size(), code);
            if (code > SDL_SCANCODE_UNKNOWN && code < SDL_NUM_SCANCODES) {
                chosen_keys_[static_cast<std::size_t>(setting - kKeySettings.begin())] = static_cast<SDL_Scancode>(code);
            }
            continue;
        }
        const auto device = parse_audio_device(value);
        if (!device) {
            continue;
        }
        if (line.starts_with("music=")) {
            audio_settings_.music = *device;
        } else if (line.starts_with("sounds=") && *device != AudioDevice::kNone) {
            audio_settings_.sounds = *device;
        }
    }
    audio_settings_.music = options_.music.value_or(audio_settings_.music);
    audio_settings_.sounds = options_.sounds.value_or(audio_settings_.sounds);
}

void SdlHost::save_settings() {
    std::string text = std::string("music=") + audio_device_name(audio_settings_.music) + "\nsounds=" +
                       audio_device_name(audio_settings_.sounds) + "\nmusic_volume=" + std::to_string(audio_settings_.music_volume) +
                       "\nsound_volume=" + std::to_string(audio_settings_.sound_volume) + "\nwidescreen=" +
                       (widescreen_ ? "yes" : "no") + "\nsmooth_pixels=" + (smooth_pixels_ ? "yes" : "no") + "\n";
    if (automatic_updates_) {
        text += std::string("automatic_updates=") + (*automatic_updates_ ? "yes" : "no") + "\n";
    }
    for (std::size_t i = 0; i < kActionCount; ++i) {
        if (chosen_keys_[i] != SDL_SCANCODE_UNKNOWN) { // SDL scancodes: a place on the keyboard
            text += std::string(kKeySettings[i]) + "=" + std::to_string(static_cast<int>(chosen_keys_[i])) + "\n";
        }
    }
    save_user_file(kSettingsFile, std::as_bytes(std::span(text)));
}

} // namespace jill
