#include "game/game.h"

#include "game/speaker_macro.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace jill {
namespace {

constexpr const char* kTemporaryBoard = "temp";
constexpr int kMacroSeed = 12345;

int to_upper(int key) {
    return key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key;
}

} // namespace

Game::Game(const Episode& episode, Host& host) : episode_(episode), host_(host), screen_(episode.shapes()) {
    const auto palette = episode_.exe().bytes("_vgapal", 0, palette_.size());
    std::transform(palette.begin(), palette.end(), palette_.begin(), [](std::byte value) { return std::to_integer<std::uint8_t>(value); });
    for (std::size_t i = 0; i < inv_first_.size(); ++i) {
        inv_first_[i] = episode_.exe().word("_inv_first", i);
    }
    load_configuration();
    setup_windows();
    init_info();
    init_board();
    init_objects();
}

// ---- Time and picture --------------------------------------------------------------------------

void Game::present() {
    host_.present(screen_.visible(), shown_palette_);
}

void Game::wait_tick() {
    present();
    host_.wait_tick();
}

void Game::page_flip() {
    screen_.flip();
    present();
}

bool Game::fade(bool in, bool can_skip) {
    for (int step = 0; step < 32; ++step) {
        if (can_skip && any_input()) {
            return false;
        }
        const int level = in ? step * 2 : 63 - step * 2;
        for (std::size_t i = 0; i < palette_.size(); ++i) {
            shown_palette_[i] = static_cast<std::uint8_t>((palette_[i] * level) >> 6);
        }
        present();
        host_.wait_retrace();
    }
    return true;
}

void Game::fade_in() {
    sound(1, 0x16);
    fade(true);
}

void Game::fade_out() {
    sound(1, 0x15);
    fade(false);
}

// ---- Controls ----------------------------------------------------------------------------------

void Game::check_control(bool held, bool opens_menu) {
    host_.use_player_keys(held || paused_);
    if (macro_playing_) {
        read_macro();
        return;
    }
    dx1_ = 0;
    dy1_ = 0;
    // Arrow keys count as typed keys in menus only; in play they are read as held keys below.
    while (true) {
        key_ = host_.key_pressed() ? host_.read_key() : 0;
        const bool arrow = key_ == key::kUp || key_ == key::kDown || key_ == key::kLeft || key_ == key::kRight;
        if (arrow && held) {
            continue;
        }
        if (key_ == key::kMenu && !opens_menu) {
            key_ = key::kEnter;
        }
        if (arrow) {
            dx1_ = (key_ == key::kRight) - (key_ == key::kLeft);
            dy1_ = (key_ == key::kDown) - (key_ == key::kUp);
        }
        break;
    }
    const HeldKeys keys = host_.held_keys();
    fire1_ = keys.shift;
    fire2_ = keys.alt;
    if (held) {
        dx1_ = keys.right - keys.left;
        dy1_ = keys.down - keys.up;
    }
    // A button that was consumed stays silent until it is released.
    if (fire1_ == 0) {
        fire1off_ = 0;
    } else {
        fire1_ ^= fire1off_;
    }
    if (fire2_ == 0) {
        fire2off_ = 0;
    } else {
        fire2_ ^= fire2off_;
    }
}

bool Game::any_input() {
    check_control(false);
    return key_ != 0 || fire1_ != 0 || fire2_ != 0;
}

void Game::discard_input() {
    while (host_.key_pressed()) {
        host_.read_key();
    }
    host_.held_keys();
    key_ = 0;
    fire1off_ = 1;
    fire2off_ = 1;
}

void Game::check_control_tick(bool held, bool opens_menu) {
    host_.use_player_keys(held || paused_);
    while (host_.ticks() == control_clock_) {
        wait_tick();
    }
    control_clock_ = host_.ticks();
    check_control(held, opens_menu);
}

void Game::stop_macro() {
    macro_playing_ = false;
    macro_.clear();
    macro_position_ = 0;
    seed_ = kMacroSeed;
}

void Game::play_macro(const std::string& name) {
    stop_macro();
    macro_aborted_ = false;
    if (auto data = episode_.load(name)) {
        macro_ = std::move(*data);
        macro_playing_ = true;
        gamecount_ = 0;
    }
}

void Game::read_macro() {
    if (host_.key_pressed()) {
        const int pressed = host_.read_key();
        if (macro_abort_ == 0 || (macro_abort_ == 1 && pressed == key::kEscape)) {
            stop_macro();
            macro_aborted_ = true;
        }
    }
    key_ = 0;
    if (macro_position_ == 0) {
        dx1_ = 0;
        dy1_ = 0;
        fire1_ = 0;
        fire2_ = 0;
        macro_time_ = gamecount_;
        macro_delay_ = 0;
    }
    if (!macro_playing_) {
        return;
    }
    if (macro_delay_ <= Word(gamecount_ - macro_time_)) {
        const auto next = [this] {
            return macro_position_ < macro_.size() ? static_cast<int>(static_cast<signed char>(macro_[macro_position_++])) : 0;
        };
        const int changes = next();
        if ((changes & 1) != 0) {
            dx1_ = next();
        }
        if ((changes & 2) != 0) {
            dy1_ = next();
        }
        if ((changes & 4) != 0) {
            fire1_ = next();
        }
        if ((changes & 8) != 0) {
            fire2_ = next();
        }
        if ((changes & 16) != 0) {
            key_ = next();
        }
        macro_delay_ = next();
        if (macro_delay_ < 0) {
            macro_delay_ = next() * 0x80 + (macro_delay_ & 0x7F);
        }
    }
    if (macro_position_ >= macro_.size()) {
        stop_macro();
    }
}

// ---- Sound -------------------------------------------------------------------------------------

void Game::sound(int priority, int number) {
    if (number < 0) {
        return;
    }
    if (host_.audio().sounds == AudioDevice::kSpeaker) {
        if (number < static_cast<int>(SoundFile::kSequences) && (sound_priority_ <= priority || !host_.sound_playing())) {
            const auto& macro = episode_.sounds().sequences[static_cast<std::size_t>(number)];
            if (!macro.empty()) {
                host_.play_speaker(expand_speaker_macro(episode_.exe(), macro));
                sound_priority_ = priority;
            }
        }
        return;
    }
    if (number >= static_cast<int>(SoundFile::kSounds)) {
        return;
    }
    if (const int other = episode_.exe().byte("_mirrortab", static_cast<std::size_t>(number)); other != 0) {
        number = other;
    }
    if (number >= static_cast<int>(SoundFile::kSounds) || !sound_on_) {
        return;
    }
    const auto& samples = episode_.sounds().sounds[static_cast<std::size_t>(number)];
    if (!samples.empty() && (sound_priority_ <= priority || !host_.sound_playing())) {
        host_.play_sound(samples);
        sound_priority_ = priority;
    }
}

void Game::play_song(const std::string& name) {
    if (const auto song = episode_.load(name)) {
        host_.play_song(*song);
    }
}

// Names of songs carry a prefix: '*' plays now, '#' only when nothing plays, '&' runs a macro.
void Game::start_song(const std::string& command) {
    const std::string name = command.substr(1);
    if (command[0] == '&') {
        macro_abort_ = 2;
        play_macro(name);
    } else if (command[0] == '*' || !host_.song_playing()) {
        play_song(name);
    }
}

// ---- Files -------------------------------------------------------------------------------------

// Saves come from the user directory first, then from the original game directory.
std::vector<std::byte> Game::read_file(const std::string& name) const {
    if (auto data = host_.load_user_file(name)) {
        return std::move(*data);
    }
    if (auto data = episode_.load(name)) {
        return std::move(*data);
    }
    return {};
}

bool Game::load_board(const std::string& name) {
    const auto data = name == kTemporaryBoard ? temp_board_ : read_file(name);
    if (data.empty()) {
        return false;
    }
    Board board = parse_board(data);
    init_objects();
    curlevel_ = name;
    bd_ = board.cells;
    numobjs_ = static_cast<int>(std::min<std::size_t>(board.objects.size(), objs_.size()));
    std::move(board.objects.begin(), board.objects.begin() + numobjs_, objs_.begin());
    pl_ = board.player;
    pl_.inventory_count = std::clamp<int>(pl_.inventory_count, 0, PlayerRecord::kInventory);
    return true;
}

Board Game::snapshot() const {
    Board board;
    board.cells = bd_;
    board.objects.assign(objs_.begin(), objs_.begin() + numobjs_);
    board.player = pl_;
    return board;
}

void Game::load_configuration() {
    const auto data = read_file("jill" + std::to_string(episode_.number()) + ".cfg");
    configuration_ = Configuration{};
    if (data.size() >= Configuration::kSize) {
        configuration_ = parse_configuration(data);
    } else {
        configuration_.settings[0] = 1;
    }
}

void Game::save_configuration() {
    host_.save_user_file("jill" + std::to_string(episode_.number()) + ".cfg", serialize_configuration(configuration_));
}

// ---- Status panels -----------------------------------------------------------------------------

void Game::bottom_message(std::string text, int color) {
    botmsg_ = std::move(text);
    botcol_ = color;
    bottime_ = 80;
    statmodflg_ |= kDirty;
}

void Game::once_message(bool& first, std::string_view text, int color) {
    if (first) {
        first = false;
        bottom_message(std::string(text), color);
    }
}

void Game::update_bottom_message() {
    if (!botmsg_.empty() && bottime_-- < 1) {
        botmsg_.clear();
        statmodflg_ |= kDirty;
    }
}

void Game::draw_game_window() {
    screen_.clear(mainvp_);
    screen_.draw_window(window_);
    for (Viewport* viewport : {&cmdvp_, &statvp_, &gamevp_}) {
        screen_.font_color(*viewport, 7, 8);
        screen_.clear(*viewport);
    }
    screen_.font_color(window_.border, episode_.exe().word("_xbordercol"), -1);
    screen_.title_center(window_, episode_.exe().text("_v_title"));
    screen_.title_bottom(window_, "INVENTORY");
    screen_.title_top(window_, "CONTROLS");
}

void Game::draw_keys() {
    const auto show = [this](std::string_view jump, std::string_view use, int color) {
        screen_.font_color(cmdvp_, color, 8);
        screen_.print(cmdvp_, 0x25, 10, 2, jump);
        screen_.print(cmdvp_, 0x21, 0x13, 2, use);
    };
    constexpr std::string_view kBlank = "       ";
    const int page = screen_.draw_page(); // the names of special moves flash with the page flips
    switch (obj(0).kind) {
    case kPlayer:
        show("JUMP   ", count_inventory(kItemBlade) != 0 ? std::string_view("BLADE  ") : count_inventory(kItemKnife) != 0 ? std::string_view("KNIFE  ") : kBlank, 7);
        break;
    case kJillBird: show("FLAP   ", "FIRE   ", 7 - page * 4); break;
    case kJillFrog: show("HOP    ", "LEAP   ", 7 - page * 4); break;
    case kJillFish: show("SWIM   ", "SHOOT  ", 7 - page * 6); break;
    case kTiny:
    case kJillSpider: show(kBlank, kBlank, 7); break;
    default: break;
    }
}

void Game::draw_commands() {
    screen_.font_color(cmdvp_, 4, 8);
    screen_.clear(cmdvp_);
    screen_.print(cmdvp_, 0, 0x21, 1, "____________");
    screen_.print(cmdvp_, 5, 2, 2, episode_.exe().text("_v_movename"));
    screen_.font_color(cmdvp_, 5, 8);
    const auto show_key = [this](Action action, int shape, int y) { // a picture of the original key, or a name
        constexpr std::size_t kRoom = 5;
        const std::string name = host_.key_name(action);
        if (name.empty()) {
            screen_.shape(cmdvp_, shape, 2, y);
            return;
        }
        std::string_view shown = name;
        for (const std::string_view side : {"LEFT ", "RIGHT ", "KEYPAD "}) { // "CTRL" says more than "LEFT"
            if (shown.starts_with(side)) {
                shown.remove_prefix(side.size());
            }
        }
        screen_.print(cmdvp_, 2, y + 1, 2, shown.substr(0, kRoom));
    };
    show_key(Action::kJump, 0x600, 9);
    show_key(Action::kThrow, 0x601, 0x12);
    screen_.shape(cmdvp_, 0x609, 2, 0x1B);
    screen_.font_color(cmdvp_, 7, 8);
    screen_.print(cmdvp_, 0x1E, 0x1C, 2, "Help");
    static constexpr std::array<std::pair<const char*, const char*>, 5> kCommands = {
        {{"N", "NOISE"}, {"Q", "QUIT"}, {"S", "SAVE"}, {"R", "RESTORE"}, {"T", "TURTLE"}}};
    screen_.font_color(cmdvp_, 3, 8);
    for (std::size_t i = 0; i < kCommands.size(); ++i) {
        screen_.print(cmdvp_, 1, 0x2B + static_cast<int>(i) * 8, 1, kCommands[i].first);
    }
    screen_.font_color(cmdvp_, 2, 8);
    for (std::size_t i = 0; i < kCommands.size(); ++i) {
        screen_.print(cmdvp_, 14, 0x2C + static_cast<int>(i) * 8, 2, kCommands[i].second);
    }
    draw_keys();
    draw_stats();
    statmodflg_ |= kDirty;
}

void Game::draw_stats() {
    screen_.font_color(cmdvp_, -7, 8);
    screen_.shape(cmdvp_, 0x60A + sound_on_, 0x35, 0x2B);
    screen_.shape(cmdvp_, 0x60A + turtle_, 0x35, 0x4B);
    screen_.font_color(statvp_, -5, pl_.ouched == 0 ? 8 : 4);
    screen_.clear(statvp_);
    screen_.print(statvp_, 2, 2, 2, "HEALTH");
    screen_.font_color(statvp_, -4, 8);
    for (int i = 0; i < pl_.health - 1; ++i) {
        screen_.shape(statvp_, 0xE2A, i * 3 + 0x2A, 2);
    }
    screen_.shape(statvp_, 0xE2B, (pl_.health - 1) * 3 + 0x28, 2);
    screen_.print(statvp_, 0x21, 10, 2, "SCORE");
    const std::string score = std::to_string(pl_.score);
    screen_.print(statvp_, 0x40 - (static_cast<int>(score.size()) * 6 + 1), 0x10, 2, score);
    screen_.font_color(statvp_, -2, 8);
    screen_.print(statvp_, 1, 10, 2, "LEVEL");
    screen_.print(statvp_, 1, 0x10, 2, pl_.level == kMapLevel ? "MAP" : std::to_string(static_cast<int>(pl_.level)));
    for (int i = 0; i < pl_.inventory_count; ++i) {
        const int item = pl_.inventory[static_cast<std::size_t>(i)];
        if (item >= 0 && item < kItemCount) {
            screen_.shape(statvp_, 0xE00 + episode_.exe().word("_inv_shape", static_cast<std::size_t>(item)), i / 3 * 14 + 1, i % 3 * 14 + 0x1A);
        }
    }
    draw_keys();
    screen_.clear(botvp_);
    screen_.font_color(botvp_, botcol_, 0);
    screen_.print(botvp_, botvp_.xl / 2 - static_cast<int>(botmsg_.size()) * 3, 2, 2, botmsg_);
}

// ---- Changing level ----------------------------------------------------------------------------

void Game::change_level() {
    const auto score = pl_.score;
    if (newlevel_[0] == '!') { // back to the map
        level_message(0);
        const int gems = count_inventory(kItemGem);
        if (!load_board(kTemporaryBoard) && !load_board(episode_.exe().text("_mapboard"))) {
            throw std::runtime_error("Missing map file");
        }
        pl_.score = Word(score); // the original only keeps 16 bits here
        temp_board_.clear();
        for (int i = 0; i < gems; ++i) {
            add_inventory(kItemGem);
        }
        newlevel_.clear();
        reenter(false);
        const int checkpoint = find_checkpoint(pl_.level);
        if (obj(checkpoint).state == 1 && gems < 1) {
            bottom_message("YOU LEFT WITHOUT FINDING A GEM!", 4);
            move_object(0, obj(checkpoint).xd, obj(checkpoint).yd);
            pl_.level = 0;
        } else {
            kill_object(checkpoint);
        }
    } else {
        const Word level = pl_.level;
        level_message(level);
        auto map = serialize_board(snapshot());
        if (!load_board(newlevel_)) {
            throw std::runtime_error("Missing level file: " + newlevel_);
        }
        temp_board_ = std::move(map);
        newlevel_.clear();
        pl_.score = Word(score);
        pl_.level = level;
        reenter(false);
    }
    finish_level_message();
}

// ---- Main loop ---------------------------------------------------------------------------------

void Game::play(bool demo) {
    int last_key = 0;
    int repeats = 0;
    bottom_message("PRESS F1 FOR HELP!", 4);
    init_inventory();
    set_origin();
    draw_commands();
    draw_stats();
    newlevel_.clear();
    screen_.set_page_mode(true);
    level_song();
    gameover_ = 0;
    while (true) {
        if (resized()) {
            change_width(true);
            screen_.set_page_mode(true);
            redraw_everything();
        }
        if (!newlevel_.empty()) {
            if (newlevel_[0] == '*' || newlevel_[0] == '#' || newlevel_[0] == '&') {
                start_song(newlevel_);
                newlevel_.clear();
            } else {
                change_level();
            }
        }
        const std::uint32_t start = host_.ticks();
        ++gamecount_;
        recorded_ = demo || macro_playing_;
        check_control(true, true);
        key_ = to_upper(key_);
        if (key_ == key::kMenu) {
            screen_.set_page_mode(false);
            key_ = pause_menu(); // then handled below as if it had been typed
            screen_.set_page_mode(true);
            redraw_everything();
            dx1_ = dy1_ = fire1_ = fire2_ = 0; // these answered the menu
        }
        if (key_ != 0) {
            repeats = key_ == last_key ? repeats + 1 : 1;
            last_key = key_;
            if (key_ == 'X' && repeats == 3) { // the original's own cheat code
                pl_.health = 8;
                for (const int item : {kItemShield, kItemKey}) {
                    if (count_inventory(item) == 0) {
                        add_inventory(item);
                    }
                }
                last_key = 0;
                statmodflg_ |= kDirty;
            }
        }
        if (key_ == 'N') {
            sound_on_ = !sound_on_;
            host_.enable_sound(sound_on_);
            statmodflg_ |= kDirty;
        } else if (key_ == 'T') {
            turtle_ = !turtle_;
            statmodflg_ |= kDirty;
        } else if (key_ == 'P') {
            paused_ = true; // the key that ends the pause may be one that moves Jill
            do {
                check_control_tick(false);
            } while (key_ == 0 && fire1_ == 0 && fire2_ == 0 && dx1_ == 0 && dy1_ == 0);
            paused_ = false;
        }
        if (demo && count_objects(kMapDemo) == 0) {
            add_object(kMapDemo, obj(0).x, obj(0).y);
        }
        update_background();
        update_objects(true);
        update_bottom_message();
        refresh(screen_.paged());
        purge_objects();

        const int hidden = screen_.draw_page();
        switch (to_upper(key_)) {
        case 'S':
            screen_.draw_on_visible();
            save_game();
            draw_commands();
            screen_.draw_on_page(hidden);
            break;
        case 'R':
            screen_.draw_on_visible();
            load_game();
            level_song();
            draw_commands();
            screen_.draw_on_page(hidden);
            set_origin();
            redraw_everything();
            break;
        case key::kF1:
            text_window(1);
            break;
        case key::kF2:
            screen_.set_page_mode(false);
            options_menu(true);
            screen_.set_page_mode(true);
            redraw_everything();
            key_ = 0;
            break;
        case 'Q':
        case key::kEscape:
            screen_.set_page_mode(false);
            gameover_ = ask_quit();
            screen_.set_page_mode(true);
            redraw_everything();
            break;
        default:
            break;
        }
        if (demo && !macro_playing_) {
            gameover_ = 1;
        }
        if (on_tick) {
            on_tick(*this);
        }
        while (host_.ticks() - start < (turtle_ ? 2U : 1U)) {
            wait_tick();
        }
        if (gameover_ != 0) {
            key_ = 0;
            if (gameover_ == 2) {
                page_view(200);
            }
            screen_.set_page_mode(false);
            if (!demo) {
                high_scores(true);
            }
            return;
        }
    }
}

} // namespace jill
