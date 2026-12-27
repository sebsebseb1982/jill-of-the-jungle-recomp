#include "game/game.h"

#include <algorithm>
#include <stdexcept>

namespace jill {
namespace {

int to_upper(int key) {
    return key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key;
}

int count_lines(std::string_view text) {
    return static_cast<int>(std::count(text.begin(), text.end(), '\r'));
}

struct Line {
    int color = 7;
    std::string text;
};

// Lines end with a carriage return and may start with a digit that selects their color.
Line text_line(std::string_view text, int number) {
    constexpr std::size_t kMaximum = 77;
    Line line;
    std::size_t at = 0;
    for (int skipped = 0; skipped < number && at < text.size(); ++at) {
        skipped += text[at] == '\r';
    }
    while (at < text.size() && text[at] >= 0 && text[at] < ' ' && text[at] != '\r') {
        ++at;
    }
    if (at < text.size() && text[at] >= '0' && text[at] <= '7') {
        line.color = text[at++] - '0';
    }
    for (; at < text.size() && text[at] != '\r' && line.text.size() < kMaximum; ++at) {
        line.text.push_back(text[at]);
    }
    return line;
}

int width(std::string_view text, int character) {
    return static_cast<int>(text.size()) * character;
}

} // namespace

void Game::setup_windows() {
    window_ = Screen::make_window(0, 0, 0x13, 10, 4, 5, 1);
    scrnxs_ = 15;
    scrnys_ = 11;
}

void Game::run() {
    please_wait();
    play_song(episode_.exe().text("_xintrosong"));
    fade_out();
    screen_.set_page_mode(true);
    draw_game_window();
    page_flip();
    screen_.set_page_mode(false);
    fade_in();
    main_menu();
    fade_out();
}

void Game::please_wait() {
    const auto& exe = episode_.exe();
    screen_.set_page_mode(true);
    Window window = Screen::make_window(6, 0x38, 11, 3, 0, 0, 2);
    screen_.draw_window(window);
    screen_.font_color(window.inner, 15, -1);
    screen_.print(window.inner, 0x20, 3, 2, "A NEW RELEASE FROM");
    screen_.print(window.inner, 0x1E, 10, 1, exe.text("_v_publisher"));
    screen_.print(window.inner, 0x30, 0x20, 2, "PRODUCED BY");
    screen_.print(window.inner, 0x30, 0x27, 2, exe.text("_v_producer"));
    screen_.font_color(window.inner, 2, -1);
    const std::string title = exe.text("_v_title");
    screen_.print(window.inner, (window.inner.xl - width(title, 8)) / 2, 0x15, 1, title);
    screen_.font_color(mainvp_, 1, 0);
    screen_.print(mainvp_, 0x40, 0xA0, 2, "NOW LOADING, PLEASE WAIT...");
    page_flip();
    screen_.set_page_mode(false);
    fade(true);
    // Loading takes no time today: hold the title for a moment instead.
    constexpr std::uint32_t kHold = 36;
    const std::uint32_t start = host_.ticks();
    while (host_.ticks() - start < kHold && !host_.key_pressed()) {
        wait_tick();
    }
    if (host_.key_pressed()) { // the key that skips the title must not also act in the menu
        host_.read_key();
    }
}

void Game::main_menu() {
    const auto& exe = episode_.exe();
    const std::string intro = exe.text("_introboard");
    const auto load_intro = [&] {
        if (!load_board(intro)) {
            throw std::runtime_error("Missing board: " + intro);
        }
    };
    load_intro();
    while (true) {
        screen_.set_page_mode(true);
        set_origin();
        draw_board();
        high_scores(false);
        screen_.clear(botvp_);
        screen_.font_color(statvp_, 7, 8);
        screen_.clear(statvp_);
        for (int i = 0; i < 16; ++i) { // portrait
            screen_.shape(statvp_, exe.word("_facetable") * 0x100 + i + 0x4000, (i & 3) << 4, (i >> 2) << 4);
        }
        page_flip();
        screen_.set_page_mode(false);
        const int choice = menu(exe.text("_menu1"), exe.text("_menu2"), exe.word("_menuc"), true, 0x18, 9, 8);
        const auto enter_game = [&] {
            page_flip();
            screen_.set_page_mode(false);
            fade_in();
            play(false);
            play_song(exe.text("_xintrosong"));
            load_intro();
        };
        switch (choice) {
        case 'Q':
            return;
        case 'P':
            gamecount_ = 0;
            screen_.set_page_mode(true);
            fade_out();
            draw_game_window();
            draw_commands();
            if (!load_board(exe.text("_mapboard"))) {
                throw std::runtime_error("Missing map file");
            }
            temp_board_.clear();
            pl_.level = exe.word("_xstartlevel");
            reenter(false);
            draw_board();
            enter_game();
            break;
        case 'R':
            if (load_game()) {
                screen_.set_page_mode(true);
                fade_out();
                draw_game_window();
                draw_commands();
                set_origin();
                draw_board();
                level_song();
                enter_game();
            }
            break;
        case 'E': page_view(20); break;
        case 'S': page_view(0); break;
        case 'I': text_window(1); break;
        case 'O': page_view(8); break;
        case 'C': page_view(12); break;
        case 'N': page_view(99); break;
        case key::kF2:
        case key::kMenu: options_menu(); break;
        case 'D':
            demo_loop();
            play_song(exe.text("_xintrosong"));
            load_intro();
            break;
        default: break;
        }
    }
}

bool Game::play_demo(int demo) {
    const auto& exe = episode_.exe();
    const std::size_t index = static_cast<std::size_t>(demo);
    if (!load_board(exe.far_text("_demoboard", index))) {
        return false;
    }
    pl_.level = static_cast<signed char>(exe.byte("_demolvl", index));
    reenter(false);
    draw_board();
    page_flip();
    screen_.set_page_mode(false);
    fade_in();
    play_macro(exe.far_text("_demoname", index));
    if (!macro_playing_) {
        return false;
    }
    play(true);
    stop_macro();
    return !macro_aborted_;
}

void Game::run_demo(int demo) {
    screen_.set_page_mode(true);
    draw_game_window();
    draw_commands();
    macro_abort_ = 0;
    play_demo(demo);
}

// Stands for the DOS launcher, JJFILE0.EXE.
int Game::choose_episode(const DataReport& report) {
    static constexpr std::string_view kTitles[] = {"JILL OF THE JUNGLE", "JILL GOES UNDERGROUND", "JILL SAVES THE PRINCE"};
    std::string text = "7CHOOSE A VOLUME:\r";
    std::string keys;
    for (const auto& status : report.episodes) {
        if (status.ready()) {
            keys += std::to_string(status.number);
            text += std::to_string(status.number + 1) + std::string(kTitles[status.number - 1]) + "\r";
        }
    }
    text += "4QUIT\r";
    keys += 'Q';
    shown_palette_ = palette_;
    const int choice = menu(text, keys, static_cast<int>(keys.size()), false, 0x18, 10, 10);
    return choice == 'Q' ? 0 : choice - '0';
}

void Game::show_board(const std::string& name) {
    screen_.set_page_mode(true);
    draw_game_window();
    if (!load_board(name)) {
        throw std::runtime_error("Missing board: " + name);
    }
    set_origin();
    draw_board();
    page_flip();
    shown_palette_ = palette_;
}

void Game::demo_loop() {
    screen_.set_page_mode(true);
    gamecount_ = 0;
    fade_out();
    draw_game_window();
    draw_commands();
    macro_abort_ = 0;
    for (int demo = 0; true;) {
        if (!play_demo(demo)) {
            return;
        }
        ++demo;
        fade_out();
        screen_.set_page_mode(true);
        if (episode_.exe().byte("_demolvl", static_cast<std::size_t>(demo)) == 0) {
            demo = 0;
        }
    }
}

// ---- Menus and text windows --------------------------------------------------------------------

int Game::menu(const std::string& text, const std::string& keys, int count, bool timeout, int text_x, int x, int columns,
               int selected) {
    constexpr int kHeader = 1;
    constexpr std::uint32_t kIdle = 300;
    const int lines = count_lines(text);
    Window window = Screen::make_window(x, 0x40, columns, lines / 2 + 1, 0, 0, 2);
    screen_.draw_window(window);
    screen_.set_page_mode(true);
    std::uint32_t last_input = host_.ticks();
    for (int i = lines - 1; i >= 0; --i) {
        const Line line = text_line(text, i);
        screen_.font_color(window.inner, line.color, -1);
        screen_.print(window.inner, (i < kHeader ? 0 : text_x) + 4, i * 8 + 8, 2, line.text);
    }
    page_flip();
    screen_.set_page_mode(false);

    const int cursor_x = (text_x - 12) & ~7;
    int drawn = selected == 0 ? 1 : 0;
    int phase = 0;
    std::uint32_t last_move = 0;
    while (true) {
        phase = (phase + 1) % 12;
        if ((phase & 1) != 0 || drawn != selected) {
            screen_.shape(window.inner, 0x4709, cursor_x, (kHeader + drawn) * 8 + 8);
            screen_.shape(window.inner, 0x201 + (phase >> 1), cursor_x, (kHeader + selected) * 8 + 8);
        }
        drawn = selected;
        check_control_tick(false, timeout);
        key_ = to_upper(key_);
        const int move = dx1_ + dy1_;
        const std::uint32_t now = host_.ticks();
        if (move != 0 && now - last_move > 1) {
            last_move = now;
            last_input = now;
            selected = std::clamp(selected + move, 0, count - 1);
        }
        if (timeout && now - last_input > kIdle) {
            return key_ = 'D';
        }
        if (timeout && (key_ == key::kF2 || key_ == key::kMenu)) {
            return key_;
        }
        if (key_ == key::kEscape) {
            if (keys.find(static_cast<char>(key::kEscape)) != std::string::npos) {
                return key_;
            }
            key_ = 'Q';
        }
        if (key_ == key::kEnter || key_ == key::kSpace || fire1_ != 0) {
            fire1off_ = 1; // so that the same press does not also make Jill jump
            return key_ = static_cast<unsigned char>(keys.at(static_cast<std::size_t>(selected)));
        }
        if (key_ >= ' ' && key_ < 0x7F && keys.find(static_cast<char>(key_)) != std::string::npos) {
            return key_;
        }
    }
}

bool Game::ask_quit() {
    sound(1, 0x16);
    return menu("7REALLY QUIT?\r4YES\r2NO\r", "YN", 2, false, 0x14, 13, 6) == 'Y';
}

// Not in the original, which chose its devices before starting.
void Game::options_menu() {
    const auto name = [](AudioDevice device) -> std::string {
        switch (device) {
        case AudioDevice::kSoundBlaster: return "SOUND BLASTER";
        case AudioDevice::kSpeaker: return "PC SPEAKER";
        default: return "OFF";
        }
    };
    int selected = 0;
    while (true) {
        AudioSettings settings = host_.audio();
        const auto fullscreen = host_.fullscreen();
        std::string text = "7OPTIONS\r2MUSIC:  " + name(settings.music) + "\r3SOUNDS: " + name(settings.sounds) +
                           "\r3MUTE SOUNDS: " + (sound_on_ ? "NO" : "YES") + "\r5SPEED: " + (turtle_ ? "SLOW" : "NORMAL") + "\r";
        std::string keys = "MSNT";
        if (fullscreen) {
            text += std::string("5FULL SCREEN: ") + (*fullscreen ? "YES" : "NO") + "\r";
            keys += 'F';
        }
        text += "4DONE\r";
        keys += 'Q';
        const int choice = menu(text, keys, static_cast<int>(keys.size()), false, 0x14, 11, 10, selected);
        selected = static_cast<int>(keys.find(static_cast<char>(choice)));
        switch (choice) {
        case 'M':
            settings.music = settings.music == AudioDevice::kSoundBlaster ? AudioDevice::kSpeaker
                             : settings.music == AudioDevice::kSpeaker    ? AudioDevice::kNone
                                                                          : AudioDevice::kSoundBlaster;
            host_.set_audio(settings);
            break;
        case 'S':
            settings.sounds = settings.sounds == AudioDevice::kSoundBlaster ? AudioDevice::kSpeaker : AudioDevice::kSoundBlaster;
            host_.set_audio(settings);
            sound(1, 0x16);
            break;
        case 'N':
            sound_on_ = !sound_on_;
            host_.enable_sound(sound_on_);
            break;
        case 'T': turtle_ = !turtle_; break;
        case 'F': host_.set_fullscreen(!*fullscreen); break;
        default: return;
        }
    }
}

// Not in the original: gives every command of the game to a controller.
int Game::pause_menu() {
    std::string text = "7PAUSE\r2CONTINUE\r3SAVE\r3RESTORE\r5OPTIONS\r5HELP\r";
    std::string keys = "\x1BSROH";
    if (obj(0).kind == kPlayer && obj(0).state == kStand && count_inventory(kItemBag) != 0) {
        text += "6DROP THE BAG\r";
        keys += 'B';
    }
    text += "4QUIT\r";
    keys += 'Q';
    switch (const int choice = menu(text, keys, static_cast<int>(keys.size()), false, 0x14, 13, 7)) {
    case key::kEscape: return 0;
    case 'O': return key::kF2;
    case 'H': return key::kF1;
    case 'B': return key::kSpace;
    default: return choice;
    }
}

void Game::print_text_line(Viewport& viewport, int y, const std::string& text, int number) {
    const Line line = text_line(text, number);
    std::string upper = line.text;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](char c) { return static_cast<char>(to_upper(static_cast<unsigned char>(c))); });
    screen_.font_color(viewport, line.color, 1);
    screen_.print(viewport, 0, y, 2, std::string(36, ' '));
    screen_.print(viewport, (viewport.xl - width(upper, 6)) >> 1, y, 2, upper);
}

void Game::text_window(int number) {
    if (number < 0 || number >= static_cast<int>(SoundFile::kTexts)) {
        return;
    }
    const std::string& text = episode_.sounds().texts[static_cast<std::size_t>(number)];
    if (text.empty()) {
        return;
    }
    constexpr int kStep = 6;
    screen_.set_page_mode(true);
    Window window = Screen::make_window(gamevp_.x / 8 + 2, gamevp_.y + 16, gamevp_.xl / 16 - 3, gamevp_.yl / 16 - 4, 0, 0, 0);
    screen_.draw_window(window);
    screen_.font_color(window.inner, 7, 1);
    screen_.clear(window.inner);
    const Line title = text_line(text, 0);
    screen_.font_color(window.border, title.color, -1);
    screen_.title_center(window, title.text);
    screen_.font_color(window.inner, 7, 0);
    const int visible = window.inner.yl / kStep;
    const int lines = count_lines(text);
    if (lines <= visible) {
        int y = (window.inner.yl - (lines - 1) * kStep) / 2;
        for (int i = 1; i < lines; ++i, y += kStep) {
            print_text_line(window.inner, y, text, i);
        }
        page_flip();
        do {
            check_control_tick(true);
        } while (dx1_ != 0 || dy1_ != 0 || key_ != 0 || fire1_ != 0);
        do {
            check_control_tick(true);
        } while (key_ != key::kSpace && key_ != key::kEnter && key_ != key::kEscape && fire1_ == 0);
    } else {
        for (int i = 1; i <= visible; ++i) {
            print_text_line(window.inner, (i - 1) * kStep, text, i);
        }
        page_flip();
        screen_.set_page_mode(false);
        fire1off_ = 1;
        do {
            check_control_tick(true);
        } while (dx1_ != 0 || dy1_ != 0 || key_ != 0);
        int first = 0;
        do {
            check_control_tick(false);
            const int move = dx1_ + dy1_ + (key_ == key::kPageDown) - (key_ == key::kPageUp);
            if (move < 0 && first > 0) {
                --first;
                screen_.scroll(window.inner, 0, kStep);
                print_text_line(window.inner, 0, text, first + 1);
            } else if (move > 0 && first + visible < lines) {
                ++first;
                screen_.scroll(window.inner, 0, -kStep);
                print_text_line(window.inner, (visible - 1) * kStep, text, first + visible);
            }
        } while (key_ != key::kEnter && key_ != key::kEscape && fire1_ == 0);
        screen_.set_page_mode(true);
    }
    fire1off_ = 1;
    redraw_everything();
    key_ = 0;
}

void Game::level_message(int level) {
    levelmsg_clock_ = host_.ticks();
    if (level < 0 || level >= 32) {
        return;
    }
    const std::string text = episode_.exe().far_text("_leveltxt", static_cast<std::size_t>(level));
    if (text.empty()) {
        return;
    }
    Window window = Screen::make_window(12, 0x30, 11, 4, 4, 0, 0);
    window.top.y = window.inner.y;
    window.top.yl = window.inner.yl;
    screen_.set_page_mode(true);
    screen_.draw_window(window);
    screen_.font_color(window.inner, 7, 1);
    screen_.clear(window.inner);
    for (int i = 0; i < 16; ++i) {
        screen_.shape(window.top, episode_.exe().word("_facetable") * 0x100 + i + 0x4000, (i & 3) << 4, (i >> 2) << 4);
    }
    const int lines = count_lines(text);
    int y = (window.inner.yl - (lines - 1) * 6) / 2;
    for (int i = 0; i < lines; ++i, y += 6) {
        const Line line = text_line(text, i);
        screen_.font_color(window.inner, line.color, 1);
        screen_.print(window.inner, (window.inner.xl - width(line.text, 6)) >> 1, y, 2, line.text);
    }
    page_flip();
    redraw_everything();
}

void Game::finish_level_message() {
    do {
        check_control_tick(false);
    } while (key_ != 0);
    while (true) {
        check_control_tick(false);
        const std::uint32_t seconds = (host_.ticks() - levelmsg_clock_) / 18;
        if (key_ == key::kEscape || key_ == key::kEnter || (seconds > 1 && (key_ != 0 || fire1_ != 0)) || seconds > 3) {
            return;
        }
    }
}

// Full-screen pages of the current board: credits, story, ordering information.
void Game::page_view(int page) {
    scrnxs_ = 20;
    scrnys_ = 13;
    while (true) {
        screen_.set_page_mode(true);
        fade_out();
        int found = -1;
        for (int i = 0; i < numobjs_; ++i) {
            if (obj(i).kind == kCheckpoint && obj(i).counter == page) {
                found = i;
            }
        }
        if (found < 1) {
            break;
        }
        const Viewport saved = gamevp_;
        gamevp_ = mainvp_;
        gamevp_.ox = obj(found).x;
        gamevp_.oy = obj(found).y;
        draw_board();
        page_flip();
        screen_.set_page_mode(false);
        fade_in();
        gamevp_ = saved;
        if (page == 99) {
            noise_maker();
        } else {
            const std::uint32_t start = host_.ticks();
            fire1off_ = 1;
            do {
                check_control_tick(false);
            } while ((key_ == 0 && fire1_ == 0) || host_.ticks() - start < 18);
        }
        if (obj(found).xd == 0) {
            break;
        }
        page = obj(found).xd;
    }
    fire1off_ = 1;
    scrnxs_ = 15;
    scrnys_ = 11;
    screen_.set_page_mode(true);
    fade_out();
    draw_game_window();
    draw_board();
    page_flip();
    screen_.set_page_mode(false);
    fade_in();
}

void Game::noise_maker() {
    static constexpr std::string_view kKeys = "1234567890-=QWERTYUIOP[]ASDFGHJKL;'ZXCVBNM,./\x01\x02\x03\x04\x05\x06";
    fire1off_ = 0;
    do {
        check_control_tick(false);
        key_ = to_upper(key_);
        if (key_ > 0 && key_ < 0x7F) {
            if (const auto at = kKeys.find(static_cast<char>(key_)); at != std::string_view::npos) {
                sound(1, static_cast<int>(at) + 1);
            }
        }
    } while (key_ != key::kEnter && key_ != key::kEscape);
}

// ---- High scores and saved games ---------------------------------------------------------------

void Game::high_scores(bool enter) {
    auto& scores = configuration_.scores;
    auto& names = configuration_.score_names;
    const int back = enter ? 4 : 8;
    std::size_t rank = scores.size();
    if (enter) {
        while (rank > 0 && scores[rank - 1] < pl_.score) {
            --rank;
        }
        if (rank < scores.size()) {
            std::move_backward(scores.begin() + static_cast<std::ptrdiff_t>(rank), scores.end() - 1, scores.end());
            std::move_backward(names.begin() + static_cast<std::ptrdiff_t>(rank), names.end() - 1, names.end());
            scores[rank] = pl_.score;
            names[rank].clear();
        }
    }
    screen_.font_color(cmdvp_, 5, back);
    screen_.clear(cmdvp_);
    screen_.print(cmdvp_, 0, 4, 1, "____________");
    screen_.font_color(cmdvp_, 4, back);
    screen_.print(cmdvp_, 4, 2, 2, "HI SCORES");
    screen_.font_color(cmdvp_, 2, back);
    const auto row = [](std::size_t i) { return static_cast<int>(i) * 7 + 15; };
    for (std::size_t i = 0; i < names.size(); ++i) {
        screen_.print(cmdvp_, 2, row(i), 2, names[i]);
    }
    screen_.font_color(cmdvp_, 6, back);
    for (std::size_t i = 0; i < scores.size(); ++i) {
        const std::string digits = std::to_string(scores[i]);
        for (std::size_t j = 0; j < digits.size(); ++j) {
            screen_.shape(cmdvp_, digits[j] + 0x3D0, 0x3E - width(digits, 4) + static_cast<int>(j) * 4, row(i));
        }
    }
    if (enter && rank < scores.size()) {
        screen_.font_color(cmdvp_, 7, back);
        const int room = (0x36 - width(std::to_string(scores[rank]), 4)) / 6;
        input_text(cmdvp_, 2, row(rank), 2, names[rank], static_cast<std::size_t>(std::clamp(room, 1, 9)));
        if (names[rank].empty()) {
            load_configuration();
        } else {
            save_configuration();
        }
        high_scores(false);
    }
}

int Game::choose_slot(std::string_view title, std::string_view empty) {
    fire1off_ = 1;
    screen_.font_color(cmdvp_, 5, 1);
    screen_.clear(cmdvp_);
    screen_.print(cmdvp_, 0, 4, 1, "____________");
    screen_.print(cmdvp_, 0, 0x38, 1, "____________");
    screen_.font_color(cmdvp_, 4, 1);
    screen_.print(cmdvp_, 6, 2, 2, title);
    screen_.font_color(cmdvp_, 3, 1);
    const auto row = [](int i) { return i * 8 + 13; };
    for (int i = 0; i < Configuration::kSlots; ++i) {
        const std::string& name = configuration_.slot_names[static_cast<std::size_t>(i)];
        screen_.print(cmdvp_, 8, row(i), 2, std::to_string(i + 1));
        screen_.print(cmdvp_, 0x14, row(i), 2, name.empty() ? empty : std::string_view(name));
    }
    screen_.font_color(cmdvp_, 2, 1);
    screen_.print(cmdvp_, 14, 0x41, 2, "PRESS");
    screen_.print(cmdvp_, 6, 0x4D, 2, "TO ABORT");
    screen_.font_color(cmdvp_, 4, 1);
    screen_.print(cmdvp_, 12, 0x47, 2, "ESCAPE");
    screen_.font_color(cmdvp_, 7, 1);
    do {
        check_control_tick(false);
        cursor_ = (cursor_ & 7) + 1;
        screen_.print(cmdvp_, 1, row(slot_), 2, std::string(1, static_cast<char>(cursor_)));
        const std::uint32_t now = host_.ticks();
        while (host_.ticks() == now) {
            wait_tick();
        }
        screen_.print(cmdvp_, 1, row(slot_), 2, " ");
        slot_ = std::clamp(slot_ + dx1_ + dy1_, 0, Configuration::kSlots - 1);
    } while (fire1_ == 0 && key_ != key::kEnter && key_ != key::kEscape);
    fire1off_ = 1;
    return key_ == key::kEscape ? -1 : slot_;
}

// A save is the current board plus, inside a level, the map it was entered from.
bool Game::load_game() {
    const int slot = choose_slot("LOAD GAME", "<empty>");
    if (slot < 0 || configuration_.slot_names[static_cast<std::size_t>(slot)].empty()) {
        return false;
    }
    const std::string prefix = episode_.exe().text("_savepfx");
    const std::string number = std::to_string(slot);
    auto map = read_file(prefix + "m." + number);
    if (!load_board(prefix + "." + number)) {
        return false;
    }
    temp_board_ = std::move(map);
    return true;
}

void Game::save_game() {
    const int slot = choose_slot("SAVE GAME", "");
    if (slot < 0) {
        return;
    }
    std::string name;
    input_text(cmdvp_, 0x14, slot * 8 + 13, 2, name, 7);
    if (key_ == key::kEscape || name.empty()) {
        key_ = 0;
        return;
    }
    const std::string prefix = episode_.exe().text("_savepfx");
    const std::string number = std::to_string(slot);
    configuration_.slot_names[static_cast<std::size_t>(slot)] = name;
    host_.save_user_file(prefix + "." + number, serialize_board(snapshot()));
    host_.save_user_file(prefix + "m." + number, temp_board_);
    save_configuration();
}

void Game::input_text(Viewport& viewport, int x, int y, int font, std::string& text, std::size_t maximum) {
    const int step = font == 1 ? 8 : 6;
    bool untouched = true;
    host_.set_text_entry(true, maximum);
    screen_.print(viewport, x, y, font, text);
    do {
        const int end = x + width(text, step);
        while (!host_.key_pressed()) {
            wait_tick();
            cursor_ = (cursor_ & 7) + 1;
            screen_.print(viewport, end, y, font, std::string(1, static_cast<char>(cursor_)));
        }
        screen_.print(viewport, end, y, font, " ");
        key_ = host_.read_key();
        if (key_ < 0x20 || key_ > 0x7F) {
            if ((key_ == key::kBackspace || key_ == key::kLeft) && !text.empty()) {
                text.pop_back();
            }
        } else {
            if (untouched) { // typing replaces the previous name
                screen_.print(viewport, x, y, font, std::string(text.size() + 1, ' '));
                text.clear();
            }
            if (text.size() < maximum) {
                const std::string typed(1, static_cast<char>(key_));
                screen_.print(viewport, x + width(text, step), y, font, typed);
                text += typed;
            }
        }
        untouched = false;
    } while (key_ != key::kEnter && key_ != key::kEscape);
    host_.set_text_entry(false, 0);
    fire1off_ = 1;
}

} // namespace jill
