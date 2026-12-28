#pragma once

#include "core/formats.h"
#include "engine/screen.h"
#include "game/episode.h"
#include "game/host.h"
#include "game/kinds.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace jill {

// The game of the three episodes, which share the same code and differ only by their data. Control
// flow, arithmetic and random number consumption follow the original so that its demos replay.
class Game {
public:
    static constexpr int kDemos = 3;

    Game(const Episode& episode, Host& host);

    void run();             // title, menu, game; returns when the player quits
    void run_demo(int demo); // one recorded demo, without the menu
    int choose_episode(const DataReport& report); // number, or 0 to quit; for a set of several episodes
    void show_ordering_info(); // for the choice of the original launcher
    void ask_updates(); // whether to look for updates, once; nothing goes online before
    void show_board(const std::string& name); // draws one board, for inspection

    // Called at the end of every game tick; used by tests and tools.
    std::function<void(const Game&)> on_tick;

    int game_count() const noexcept { return gamecount_; }
    const std::string& board_name() const noexcept { return curlevel_; }
    const PlayerRecord& player() const noexcept { return pl_; }
    const Object& object(int index) const { return objs_.at(static_cast<std::size_t>(index)); }
    int object_count() const noexcept { return numobjs_; }
    const Screen& screen() const noexcept { return screen_; }

private:
    enum Message : int { kDraw, kTouch, kUpdate, kTrigger, kTriggerOff, kTriggerOn };
    enum State : int { kStand, kNone, kJump, kClimbing, kBegin, kDie };
    enum Ouch : int { kHurt, kDrown, kBurn };

    static constexpr int kDirty = 0xC000; // one bit per page
    static constexpr int kMaximumObjects = 0x100;
    static constexpr int kMaximumOnScreen = 0xC0;
    static constexpr int kMapLevel = 0x7F;
    static constexpr int kViewColumns = 15; // cells across the original view, the last one cut in half

    struct CellInfo {
        int shape = 0x4700;
        int flags = 0x4006;
    };

    // board.cpp: cells, objects, collisions, inventory
    int random();
    int cell(int x, int y) const;
    int cell_code(int x, int y) const { return cell(x, y) & 0x3FFF; }
    void set_cell(int x, int y, int value);
    void mark_cell(int x, int y);
    void mark_all_cells();
    const CellInfo& cell_info(int raw) const;
    int cell_flags(int x, int y) const;
    void init_info();
    void init_objects();
    void init_board();
    int add_object(int kind, int x, int y);
    Object& last_object() { return objs_[static_cast<std::size_t>(numobjs_ - 1)]; }
    Object& obj(int n) { return objs_[static_cast<std::size_t>(n)]; }
    const Object& obj(int n) const { return objs_[static_cast<std::size_t>(n)]; }
    static const KindInfo& kind_of(const Object& object);
    void kill_object(int n);
    void player_kill(int n);
    int count_objects(int kind) const;
    void note_modified(int n);
    void set_object_size(int n);
    int find_checkpoint(int level) const;
    void move_object(int n, int x, int y);
    bool stand_floor(int n, int dx, int dy) const;
    int can_do(int n, int x, int y, int mask) const;
    int object_do(int n, int x, int y, int mask) const;
    int try_move(int n, int x, int y);
    bool try_move_y(int n, int x, int y);
    bool just_move(int n, int x, int y);
    bool fish_do(int n, int x, int y);
    bool crawl(int n, int dx, int dy);
    // Shots live as long as they are seen. A recorded demo only knows the original view.
    const Viewport& seen() const { return recorded_ ? view_ : gamevp_; }
    bool on_screen(int n) const;
    bool is_shown(const Object& o) const; // in the picture, whatever the rules say
    void seek_player(int n, Word& dx, Word& dy) const;
    void point_vector(int target, int from, Word& dx, Word& dy, int size) const;
    int vector_distance(int a, int b) const;
    int try_break_wall(int n, int x, int y);
    void touch_background(int n);
    void add_inventory(int item);
    bool take_inventory(int item);
    int count_inventory(int item) const;
    void init_inventory();
    void add_score(int points, int x, int y);
    void send_trigger(int id, int message, int source);
    void hit_player(int n);
    void explode1(int x, int y, int count);
    void explode2(int n);
    void ouch(int damage, int how);
    void reenter(bool died);
    void level_song();
    void purge_objects();
    void update_background();
    void update_objects(bool active);
    void set_origin();
    int picture_origin(int view_x) const;
    void refresh(bool paged);
    void scroll_paged(int dx, int dy);
    int block(int x, int y, int message);
    void draw_block(int x, int y, int raw);
    int update_block(int x, int y, int code);
    void draw_cell(int x, int y);
    void draw_board();
    void redraw_everything();
    void redraw_picture();

    // objects.cpp and player.cpp: one handler per kind
    using Handler = int (Game::*)(int n, int message, int z);
    static const std::array<Handler, kKindCount> kHandlers;
    int send(int n, int message, int z);
    void draw(int shape, int x, int y) { screen_.shape(gamevp_, shape, x, y); }
    int msg_null(int, int, int);
    int msg_apple(int, int, int);
    int msg_knife(int, int, int);
    int msg_bigant(int, int, int);
    int msg_fly(int, int, int);
    int msg_macrotrig(int, int, int);
    int msg_demon(int, int, int);
    int msg_inchworm(int, int, int);
    int msg_zapper(int, int, int);
    int msg_bobslug(int, int, int);
    int msg_checkpoint(int, int, int);
    int msg_paul(int, int, int);
    int msg_key(int, int, int);
    int msg_pad(int, int, int);
    int msg_wiseman(int, int, int);
    int msg_fatso(int, int, int);
    int msg_fireball(int, int, int);
    int msg_cloud(int, int, int);
    int msg_text(int, int, int);
    int msg_frog(int, int, int);
    int msg_door(int, int, int);
    int msg_falldoor(int, int, int);
    int msg_bridger(int, int, int);
    int msg_score(int, int, int);
    int msg_token(int, int, int);
    int msg_ant(int, int, int);
    int msg_phoenix(int, int, int);
    int msg_fire(int, int, int);
    int msg_switch(int, int, int);
    int msg_gem(int, int, int);
    int msg_txtmsg(int, int, int);
    int msg_boulder(int, int, int);
    int msg_expl1(int, int, int);
    int msg_expl2(int, int, int);
    int msg_stalag(int, int, int);
    int msg_snake(int, int, int);
    int msg_searock(int, int, int);
    int msg_boll(int, int, int);
    int msg_mega(int, int, int);
    int msg_bat(int, int, int);
    int msg_knight(int, int, int);
    int msg_beenest(int, int, int);
    int msg_beeswarm(int, int, int);
    int msg_crab(int, int, int);
    int msg_croc(int, int, int);
    int msg_epic(int, int, int);
    int msg_spinblad(int, int, int);
    int msg_skull(int, int, int);
    int msg_button(int, int, int);
    int msg_pac(int, int, int);
    int msg_bubble(int, int, int);
    int msg_jellyfish(int, int, int);
    int msg_badfish(int, int, int);
    int msg_elev(int, int, int);
    int msg_firebullet(int, int, int);
    int msg_fishbullet(int, int, int);
    int msg_eyes(int, int, int);
    int msg_vineclimb(int, int, int);
    int msg_flag(int, int, int);
    int msg_mapdemo(int, int, int);
    int msg_roman(int, int, int);

    int msg_player(int, int, int);
    void draw_player(const Object& o);
    void update_player_standing(int n, bool& changed, int& look);
    void update_player_climbing(int n, bool& changed);
    void update_player_jumping(int n, bool& changed);
    int update_player_dying(int n);
    void use_item(int n);
    int msg_tiny(int, int, int);
    int msg_jillfish(int, int, int);
    int msg_jillspider(int, int, int);
    int msg_jillfrog(int, int, int);
    int msg_jillbird(int, int, int);
    void transform(int item);
    void calc_scroll(int look);
    static bool state_has(int state, int flag);

    // play.cpp: input, sound, levels, status panels and the main loop
    void wait_tick();
    void present();
    void page_flip();
    bool fade(bool in, bool can_skip = false); // false if skipped
    void fade_in();
    void fade_out();
    // key::kMenu reads as Enter, except where it opens a menu.
    void check_control(bool held, bool opens_menu = false);
    bool any_input();     // key or button, just pressed
    void discard_input(); // a button still held stays silent until it is released
    void check_control_tick(bool held, bool opens_menu = false); // waits for the next clock tick first
    void play_macro(const std::string& name);
    void stop_macro();
    void read_macro();
    void sound(int priority, int number);
    void play_song(const std::string& name);
    void bottom_message(std::string text, int color);
    void once_message(bool& first, std::string_view text, int color);
    void update_bottom_message();
    std::vector<std::byte> read_file(const std::string& name) const;
    bool load_board(const std::string& name);
    Board snapshot() const;
    void load_configuration();
    void save_configuration();
    void draw_game_window();
    void draw_commands();
    void draw_keys();
    void draw_stats();
    void level_message(int level);
    void finish_level_message();
    void change_level();
    void start_song(const std::string& command);
    void play(bool demo);
    bool play_demo(int demo);

    // menus.cpp
    void setup_windows();
    bool please_wait(); // false if skipped
    void main_menu();
    void demo_loop();
    void draw_menu(const std::string& text, int text_x, Window& window, int header = 1);
    // header: lines above the choices. sliders: keys of the choices that left and right change, see slide_.
    // Returns 0 when the caller has to draw everything again.
    int menu(const std::string& text, const std::string& keys, int count, bool timeout, int text_x, int x, int width, int selected = 0,
             int header = 1, std::string_view sliders = {});
    bool ask_quit();
    void draw_main_screen();
    void options_menu(bool playing);
    bool resized() const { return host_.picture_width() != screen_.width(); }
    void change_width(bool playing);
    void controls_menu(bool playing);
    int pause_menu(); // the key of the chosen command, or 0
    UpdateChecker::State update_state() const;
    void updates_menu();
    void offer_update();
    void install_update(const ReleaseInfo& release);
    void text_window(int number);
    void print_text_line(Viewport& viewport, int y, const std::string& text, int line);
    void page_view(int page);
    void show_pages(int page);
    void draw_page_sides();
    void noise_maker();
    void high_scores(bool enter);
    int choose_slot(std::string_view title, std::string_view empty);
    bool load_game();
    void save_game();
    void input_text(Viewport& viewport, int x, int y, int font, std::string& text, std::size_t maximum);

    const Episode& episode_;
    Host& host_;
    Screen screen_;
    Palette palette_{};
    Palette shown_palette_{};

    std::array<CellInfo, 600> info_{};
    std::array<std::uint16_t, Board::kColumns * Board::kRows> bd_{};
    std::array<Object, kMaximumObjects + 1> objs_{};
    int numobjs_ = 0;
    std::array<int, kMaximumOnScreen + 1> scrnobjs_{};
    int numscrnobjs_ = 0;
    PlayerRecord pl_{};
    std::uint32_t seed_ = 1;

    Window window_{};
    // The rules only know view_, the part of the board that the original showed: it decides what moves
    // and when the picture scrolls. gamevp_ is what is drawn, the same or wider by margin_ on each side.
    Viewport view_{};
    int margin_ = 0;
    std::optional<UpdateChecker::State> shown_state_; // in the current menu, which ends when it changes
    int interrupted_at_ = 0;                          // the choice of the last menu that ended so
    int slide_ = 0; // how the last menu ended: -1 by left, 1 by right, 0 by a plain choice
    Viewport& gamevp_ = window_.inner;
    Viewport& cmdvp_ = window_.top;
    Viewport& statvp_ = window_.bottom;
    Viewport botvp_{0, 0xBC, 0x140, 0xC, 0, 0, 1, 0};
    Viewport mainvp_{0, 0, 320, 200, 0, 0, 1, 0};
    int scrnxs_ = kViewColumns; // cells across gamevp_
    int scrnys_ = 11;
    int scrollxd_ = 0;
    int scrollyd_ = 0;
    int oldscrollxd_ = 0;
    int oldscrollyd_ = 0;
    int oldmovex_ = 0; // the same for the picture, which stops sooner when it is wide
    int oldmovey_ = 0;
    int statmodflg_ = 0;
    std::string botmsg_;
    int botcol_ = 0;
    int bottime_ = 0;

    Word gamecount_;
    Word lastwater_;
    int gameover_ = 0;
    bool sound_on_ = true;
    bool turtle_ = false;
    std::string newlevel_;
    std::string curlevel_;
    std::vector<std::byte> temp_board_; // the map while a level is played
    std::uint32_t levelmsg_clock_ = 0;

    int key_ = 0;
    int dx1_ = 0;
    int dy1_ = 0;
    int fire1_ = 0;
    int fire2_ = 0;
    int fire1off_ = 0;
    int fire2off_ = 0;
    std::uint32_t control_clock_ = 0;
    bool paused_ = false;
    int cursor_ = 0;
    int slot_ = 0;

    std::vector<std::byte> macro_;
    std::size_t macro_position_ = 0;
    Word macro_time_;
    Word macro_delay_;
    bool macro_playing_ = false;
    bool recorded_ = false; // a whole demo, or the ticks of a level that a macro plays
    bool macro_aborted_ = false;
    int macro_abort_ = 0; // 0: any key stops the macro, 1: only Escape, 2: nothing

    int sound_priority_ = 0;
    int fidget_ = 0;
    std::array<int, kItemCount> inv_first_{};
    bool first_apple_ = true;
    bool first_knife_ = true;
    bool first_key_ = true;
    bool first_gate_ = true;
    bool first_no_gem_ = true;
    bool first_door_ = true;
    bool first_no_key_ = true;
    bool first_switch_ = true;
    bool first_gem_ = true;
    bool first_knight_ = true;
    bool first_elevator_ = true;

    Configuration configuration_{};
};

inline int sign(int value) {
    return (value > 0) - (value < 0);
}

// Rounds down to a cell boundary, like the original's "& 0xfff0".
inline int align16(int value) {
    return value & ~15;
}

} // namespace jill
