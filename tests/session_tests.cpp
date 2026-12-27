// Plays short scripted sessions through the real menus: new game, save, restore, help, quit.
#include "check.h"
#include "core/data.h"
#include "game/episode.h"
#include "game/game.h"
#include "game/speaker_macro.h"
#include "headless_host.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

constexpr int kSkipped = 77;

class ScriptedHost : public HeadlessHost {
public:
    jill::HeldKeys held_keys() override {
        jill::HeldKeys state;
        state.right = clock >= right_from && clock < right_to;
        return state;
    }
    void play_speaker(std::span<const jill::SpeakerStep> steps) override {
        HeadlessHost::play_speaker(steps);
        tunes.emplace_back(steps.begin(), steps.end());
    }
    std::optional<bool> fullscreen() const override { return full; }
    void set_fullscreen(bool enabled) override { full = enabled; }
    std::optional<bool> full;
    std::vector<std::vector<jill::SpeakerStep>> tunes;
    std::uint32_t right_from = 0;
    std::uint32_t right_to = 0;
};

struct Position {
    int x = 0;
    int y = 0;
    bool operator==(const Position&) const = default;
};

void type_text(ScriptedHost& host, std::uint32_t tick, const std::string& text) {
    for (const char c : text) {
        host.type_at(tick, static_cast<unsigned char>(c));
    }
}

void test_save_and_restore(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    host.type_at(100, 'P');
    host.type_at(200, 'S');
    type_text(host, 210, "\rABC\r");
    host.right_from = 230;
    host.right_to = 260;
    host.type_at(300, 'R');
    host.type_at(310, key::kEnter);
    host.type_at(350, key::kF1);
    host.type_at(360, key::kEscape);
    host.type_at(400, 'Q');
    host.type_at(410, 'Y');
    host.type_at(440, key::kEscape); // Quit, in the main menu

    Position saved;
    Position walked;
    Position restored;
    int last_tick = 0;
    Game game(episode, host);
    game.on_tick = [&](const Game& state) {
        const Position now{state.object(0).x, state.object(0).y};
        if (host.clock <= 200) {
            saved = now;
        } else if (host.clock <= 299) {
            walked = now;
        } else if (host.clock >= 330 && restored == Position{}) {
            restored = now;
        }
        last_tick = static_cast<int>(host.clock);
    };
    game.run(); // returning at all shows that every prompt could be left

    CHECK(host.clock < host.limit);
    CHECK(host.keys.empty());
    CHECK(last_tick >= 400);
    CHECK(walked != saved);
    CHECK(restored == saved);

    const std::string prefix = episode.exe().text("_savepfx");
    CHECK(host.files.contains(prefix + ".0"));
    CHECK(host.files.contains(prefix + "m.0"));
    const auto& board = host.files.at(prefix + ".0");
    CHECK(serialize_board(parse_board(board)) == board);
    bool named = false;
    for (const auto& [name, data] : host.files) {
        if (name.ends_with(".cfg")) {
            named = parse_configuration(data).slot_names[0] == "ABC";
        }
    }
    CHECK(named);
}

// Every entry of the main menu must come back to the menu.
void test_menu_pages(const jill::Episode& episode) {
    using namespace jill;
    for (const char entry : episode.exe().text("_menu2")) {
        if (entry == 'P' || entry == 'Q') {
            continue;
        }
        ScriptedHost host;
        host.limit = 20000;
        host.type_at(100, static_cast<unsigned char>(entry));
        // Leaves each page in turn, then the menu itself, where Escape means Quit.
        for (std::uint32_t tick = 200; tick < 1000; tick += 50) {
            host.type_at(tick, key::kEscape);
        }
        Game game(episode, host);
        game.run();
        CHECK(host.clock >= 200);
        CHECK(host.clock < 1000);
        CHECK(host.files.empty());
    }
}

// Music and sounds are chosen separately, in the main menu and in play alike.
void test_sound_options(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    host.type_at(100, key::kF2);
    host.type_at(110, 'M');
    host.type_at(120, 'Q');
    host.type_at(150, 'P');
    host.type_at(250, key::kF2);
    host.type_at(260, 'S');
    host.type_at(270, 'M');
    host.type_at(280, 'Q');
    host.type_at(300, 'Q');
    host.type_at(310, 'Y');
    host.type_at(340, key::kEscape);
    AudioSettings after_menu;
    Game game(episode, host);
    game.on_tick = [&](const Game&) {
        if (host.clock < 250) {
            after_menu = host.settings;
        }
    };
    game.run();
    CHECK(host.keys.empty());
    CHECK(after_menu.music == AudioDevice::kSpeaker);
    CHECK(after_menu.sounds == AudioDevice::kSoundBlaster);
    CHECK(host.settings.music == AudioDevice::kNone);
    CHECK(host.settings.sounds == AudioDevice::kSpeaker);
    CHECK(host.speaker_sounds > 0);
}

// The menu of the Start button reaches every command, and stops the game meanwhile.
void test_pause_menu(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    host.full = false;
    host.type_at(20, key::kMenu); // skips the title, and nothing more
    host.type_at(100, key::kMenu); // options, in the main menu
    host.type_at(110, 'M');
    host.type_at(120, 'F');
    host.type_at(130, key::kEscape);
    host.type_at(150, 'P');
    host.type_at(250, key::kMenu);
    host.type_at(280, key::kMenu); // confirms the first entry: continue
    host.type_at(300, key::kMenu);
    host.type_at(305, key::kDown);
    host.type_at(310, key::kMenu); // save
    type_text(host, 320, "\rABC\r");
    host.type_at(340, key::kMenu);
    host.type_at(350, 'O');
    host.type_at(360, 'N');
    host.type_at(370, 'T');
    host.type_at(380, 'Q');
    host.type_at(480, key::kMenu);
    host.type_at(490, 'H');
    host.type_at(510, key::kEscape);
    host.type_at(530, key::kMenu);
    host.type_at(540, 'R');
    host.type_at(550, key::kEnter);
    host.type_at(580, key::kMenu);
    host.type_at(585, key::kEscape); // continue
    host.type_at(600, key::kMenu);
    host.type_at(610, 'Q');
    host.type_at(620, 'Y');
    host.type_at(650, key::kEscape);
    int before = 0;
    int paused = 0;
    int slow = 0;
    int last_tick = 0;
    Game game(episode, host);
    game.on_tick = [&](const Game&) {
        before += host.clock >= 200 && host.clock < 225;
        paused += host.clock > 252 && host.clock < 280;
        slow += host.clock >= 400 && host.clock < 450;
        last_tick = static_cast<int>(host.clock);
    };
    game.run();
    CHECK(host.keys.empty());
    CHECK(host.clock < host.limit);
    CHECK(host.settings.music == AudioDevice::kSpeaker);
    CHECK(host.full == true);
    CHECK(!host.sound_enabled);
    CHECK(before == 25);
    CHECK(paused == 0);
    CHECK(slow == 25);
    CHECK(last_tick >= 600);
    CHECK(host.files.contains(std::string(episode.exe().text("_savepfx")) + ".0"));
}

// The bag of coins has no button of its own: the menu offers it to whoever carries one.
void test_drop_bag(const jill::Episode& episode) {
    using namespace jill;
    const std::string number = std::to_string(episode.number());
    const auto level = episode.load("1.jn" + number);
    CHECK(level.has_value());
    Board board = parse_board(*level);
    const auto bags = [](const Game& game) {
        int count = 0;
        for (int i = 0; i < game.object_count(); ++i) {
            count += game.object(i).kind == kToken && game.object(i).counter == kItemBag;
        }
        return count;
    };
    for (const bool carried : {false, true}) {
        board.player.health = 8;
        board.player.inventory_count = carried ? 1 : 0;
        board.player.inventory[0] = kItemBag;
        ScriptedHost host;
        host.limit = 400;
        Configuration configuration;
        configuration.slot_names[0] = "TEST";
        host.files["jill" + number + ".cfg"] = serialize_configuration(configuration);
        host.files[std::string(episode.exe().text("_savepfx")) + ".0"] = serialize_board(board);
        host.type_at(100, 'R');
        host.type_at(110, key::kEnter);
        host.type_at(200, key::kMenu);
        host.type_at(210, 'B');
        host.type_at(220, key::kEscape); // for the menu without the bag
        int before = -1;
        int after = -1;
        Game game(episode, host);
        game.on_tick = [&](const Game& state) {
            (host.clock < 200 ? before : after) = bags(state);
        };
        try {
            game.run();
        } catch (const QuitRequested&) { // the script ends inside the level
        }
        CHECK(before >= 0);
        CHECK(after == before + (carried ? 1 : 0));
    }
}

// Entering a level plays sound 5, or on the PC speaker a tune that depends on the level.
void test_checkpoint_tune(const jill::Episode& episode) {
    using namespace jill;
    const auto map = episode.load(episode.exe().text("_mapboard"));
    CHECK(map.has_value());
    Board board = parse_board(*map);
    const auto& tunes = episode.sounds().sequences;
    const auto entrance = std::find_if(board.objects.begin() + 1, board.objects.end(), [&](const Object& o) {
        return o.kind == kCheckpoint && o.counter > 0 && o.counter < 0x4E && o.counter != board.player.level && o.state != 3 &&
               !tunes[static_cast<std::size_t>(o.counter + 0x32)].empty();
    });
    CHECK(entrance != board.objects.end());
    const int level = entrance->counter;
    board.objects[0].x = entrance->x;
    board.objects[0].y = entrance->y;

    ScriptedHost host;
    host.settings.sounds = AudioDevice::kSpeaker;
    host.limit = 400;
    Configuration configuration;
    configuration.slot_names[0] = "TEST";
    host.files["jill" + std::to_string(episode.number()) + ".cfg"] = serialize_configuration(configuration);
    host.files[std::string(episode.exe().text("_savepfx")) + ".0"] = serialize_board(board);
    host.type_at(100, 'R');
    host.type_at(110, key::kEnter);
    Game game(episode, host);
    try {
        game.run();
    } catch (const QuitRequested&) { // the script ends inside the level
    }
    const auto expected = expand_speaker_macro(episode.exe(), tunes[static_cast<std::size_t>(level + 0x32)]);
    const auto same = [&](const std::vector<SpeakerStep>& tune) {
        return std::equal(tune.begin(), tune.end(), expected.begin(), expected.end(),
                          [](const SpeakerStep& a, const SpeakerStep& b) { return a.frequency == b.frequency && a.duration == b.duration; });
    };
    CHECK(std::any_of(host.tunes.begin(), host.tunes.end(), same));
    CHECK(host.sounds == 0);
}

void test_episode_chooser(const jill::Episode& episode, const jill::DataReport& report) {
    using namespace jill;
    for (const auto& status : report.episodes) {
        if (status.ready()) {
            ScriptedHost host;
            host.limit = 100;
            host.type_at(10, '0' + status.number);
            CHECK(Game(episode, host).choose_episode(report) == status.number);
        }
    }
    ScriptedHost host;
    host.limit = 100;
    host.type_at(10, key::kEscape);
    CHECK(Game(episode, host).choose_episode(report) == 0);
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "data";
    const auto report = jill::inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", skipped\n";
        return kSkipped;
    }
    for (const auto& status : report.episodes) {
        if (status.ready()) {
            const jill::Episode episode(root, status.number);
            test_save_and_restore(episode);
            test_menu_pages(episode);
            test_sound_options(episode);
            test_pause_menu(episode);
            test_drop_bag(episode);
            test_checkpoint_tune(episode);
            test_episode_chooser(episode, report);
            std::cout << "Episode " << status.number << ": sessions passed\n";
        }
    }
    return 0;
}
