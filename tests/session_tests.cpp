// Plays short scripted sessions through the real menus: new game, save, restore, help, quit.
#include "check.h"
#include "core/archive.h"
#include "core/data.h"
#include "core/sha256.h"
#include "game/episode.h"
#include "game/game.h"
#include "game/launcher.h"
#include "game/speaker_macro.h"
#include "headless_host.h"
#include "update_fixtures.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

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
    std::string key_name(jill::Action action) const override { return chosen[static_cast<std::size_t>(action)]; }
    void capture_key(jill::Action action) override { chosen[static_cast<std::size_t>(action)] = "Z"; }
    void reset_keys() override { chosen.fill(""); }
    std::array<std::string, jill::kActionCount> chosen;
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

// Left and right change a volume and stop at its ends; they still move the cursor on the other lines.
void test_volume_options(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    auto type = [&, tick = 100U](std::initializer_list<int> keys) mutable {
        for (const int key : keys) {
            host.type_at(tick, key);
            tick += 5;
        }
    };
    type({key::kF2, key::kDown, key::kRight, key::kLeft, key::kLeft, key::kLeft});                // music: 70
    type({key::kDown, key::kRight, key::kLeft, key::kEnter, key::kEnter, key::kEnter, key::kLeft}); // sounds: 90, 100, 0, 10... then 0
    type({key::kLeft, 'S', 'S', 'Q', 'Q'}); // to the speaker and back
    Game game(episode, host);
    game.run();
    CHECK(host.keys.empty());
    CHECK(host.settings.music_volume == 70);
    CHECK(host.settings.sound_volume == 0);
    CHECK(host.settings.music == AudioDevice::kSoundBlaster);
    CHECK(host.settings.sounds == AudioDevice::kSoundBlaster);
    CHECK(host.sounds == 7); // each change of the sounds is heard, on the device just chosen
    CHECK(host.speaker_sounds == 1);
}

// The width of the picture changes at once, in the main menu and in play, without moving Jill.
void test_widescreen(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    host.type_at(100, key::kF2);
    host.type_at(110, 'W');
    host.type_at(120, 'P');
    host.type_at(130, 'Q');
    host.type_at(150, 'P');
    host.right_from = 210;
    host.right_to = 240;
    host.type_at(300, key::kF2);
    host.type_at(310, 'W');
    host.type_at(330, 'W');
    host.type_at(350, 'W');
    host.type_at(360, 'Q');
    host.type_at(400, 'Q');
    host.type_at(410, 'Y');
    host.type_at(440, key::kEscape);
    int wide = 0;
    int narrow = 0;
    Position before;
    Position after;
    Game game(episode, host);
    game.on_tick = [&](const Game& state) {
        const bool matches = host.last_page.pixels.size() == static_cast<std::size_t>(host.last_page.width) * Screen::kHeight;
        CHECK(matches);
        wide += host.clock < 300 && host.last_page.width == host.width;
        narrow += host.clock > 370 && host.last_page.width == Screen::kWidth;
        (host.clock < 300 ? before : after) = {state.object(0).x, state.object(0).y};
    };
    game.run();
    CHECK(host.keys.empty());
    CHECK(!host.wide);
    CHECK(host.smooth);
    CHECK(wide > 50);
    CHECK(narrow > 20);
    CHECK(before == after);
}

// Another window shape, in each place that waits: the next picture has the new width.
void test_resizing(const jill::Episode& episode) {
    using namespace jill;
    class ResizedHost : public ScriptedHost {
    public:
        int picture_width() const override {
            return clock < 100 ? 320 : clock < 150 ? 432 : clock < 230 ? 576 : clock < 270 ? 320 : 848;
        }
    };
    ResizedHost host;
    host.limit = 3000;
    host.type_at(160, 'P');
    host.type_at(250, key::kF2);
    host.type_at(290, 'C');
    host.type_at(300, 'Q');
    host.type_at(310, 'Q');
    host.type_at(330, 'Q');
    host.type_at(340, 'Y');
    host.type_at(370, key::kEscape);
    int seen = 0;
    Game game(episode, host);
    game.on_tick = [&](const Game&) {
        seen += host.last_page.width == host.picture_width();
        CHECK(host.last_page.pixels.size() == static_cast<std::size_t>(host.last_page.width) * Screen::kHeight);
    };
    game.run();
    CHECK(host.keys.empty());
    CHECK(host.last_page.width == 848);
    CHECK(seen > 60);
}

// Any key or button ends the title at once, and pressing it again does nothing in the menu.
void test_skip_title(const jill::Episode& episode) {
    using namespace jill;
    class ButtonHost : public ScriptedHost {
    public:
        HeldKeys held_keys() override {
            HeldKeys state;
            state.shift = button && clock >= 10 && clock < 14;
            return state;
        }
        void play_song(std::span<const std::byte> song) override {
            ScriptedHost::play_song(song);
            title_end = title_end == 0 ? clock : title_end;
        }
        bool button = false;
        std::uint32_t title_end = 0;
    };
    for (const bool button : {false, true}) {
        ButtonHost host;
        host.button = button;
        host.limit = 200;
        if (!button) {
            host.type_at(10, key::kMenu);
            host.type_at(10, key::kMenu);
        }
        host.type_at(100, key::kEscape); // quits, in the main menu only
        Game game(episode, host);
        game.run();
        CHECK(host.title_end == 10);
        CHECK(host.keys.empty());
        CHECK(host.clock >= 100 && host.clock < 110);
    }
}

void test_controls_menu(const jill::Episode& episode) {
    using namespace jill;
    ScriptedHost host;
    host.limit = 3000;
    host.type_at(100, key::kF2);
    host.type_at(110, 'C');
    host.type_at(120, 'J');
    host.type_at(130, 'Q');
    host.type_at(140, 'Q');
    host.type_at(150, 'P');
    host.type_at(250, key::kF2);
    host.type_at(260, 'C');
    host.type_at(270, 'O');
    host.type_at(280, 'L');
    host.type_at(290, key::kEscape);
    host.type_at(300, key::kEscape);
    host.type_at(320, 'Q');
    host.type_at(330, 'Y');
    host.type_at(360, key::kEscape);
    std::string jump;
    Game game(episode, host);
    game.on_tick = [&](const Game&) {
        if (host.clock < 250) {
            jump = host.key_name(Action::kJump);
        }
    };
    game.run();
    CHECK(host.keys.empty());
    CHECK(host.clock < host.limit);
    CHECK(jump == "Z");
    CHECK(host.key_name(Action::kJump).empty());
    CHECK(host.key_name(Action::kLeft) == "Z");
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

// The network and the clock of the updates are real: the game waits for them.
class UpdatingHost : public ScriptedHost {
public:
    explicit UpdatingHost(jill::UpdateChecker::Fetch fetch) : checker(std::move(fetch), "0.2.0") { tools.checker = &checker; }
    void wait_tick() override {
        ScriptedHost::wait_tick();
        const auto busy = [this] {
            const auto phase = tools.updater != nullptr ? tools.updater->status().phase : jill::UpdatePhase::kIdle;
            return checker.state() == jill::UpdateChecker::State::kChecking || phase == jill::UpdatePhase::kDownloading ||
                   phase == jill::UpdatePhase::kInstalling;
        };
        for (int tries = 0; tries < 2000 && busy(); ++tries) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    jill::UpdateChecker checker;
};

std::string release_answer(const std::string& version) {
    const std::string base = std::string(jill::kReleaseDownloadPrefix) + "v" + version + "/";
    const std::string archive = "jill-of-the-jungle-" + version + "-windows-x64.zip";
    return R"({"tag_name": "v)" + version + R"(", "html_url": ")" + jill::kReleasesPage + "/tag/v" + version + R"(", "assets": [{"name": ")" +
           archive + R"(", "browser_download_url": ")" + base + archive + R"("}, {"name": "SHA256SUMS", "browser_download_url": ")" + base +
           R"(SHA256SUMS"}]})";
}

void test_ask_updates(const jill::Episode& episode) {
    using namespace jill;
    int requests = 0;
    const auto fetch = [&](const std::string&) -> std::optional<std::string> {
        ++requests;
        return std::nullopt;
    };
    for (const int answer : {static_cast<int>('Y'), static_cast<int>('N'), key::kEscape}) {
        UpdatingHost host(fetch);
        host.limit = 100;
        host.type_at(10, answer);
        Game(episode, host).ask_updates();
        CHECK(host.automatic == (answer == 'Y'));
        const int presented = host.presented;
        Game(episode, host).ask_updates(); // only once
        CHECK(host.presented == presented);
    }
    ScriptedHost offline;
    Game(episode, offline).ask_updates();
    CHECK(offline.presented == 0);
    CHECK(!offline.automatic);
    CHECK(requests == 0);
}

// Found while the main menu is open, the new version joins it.
void test_updates_menu(const jill::Episode& episode) {
    using namespace jill;
    int requests = 0;
    UpdatingHost host([&](const std::string&) -> std::optional<std::string> {
        return ++requests == 1 ? std::nullopt : std::optional(release_answer("0.10.0"));
    });
    host.limit = 3000;
    host.type_at(100, 'U'); // nothing yet
    host.type_at(110, key::kF2);
    host.type_at(120, 'U');
    host.type_at(130, 'A');
    host.type_at(140, 'L'); // no answer
    host.type_at(150, 'L');
    host.type_at(160, 'L'); // offers it
    host.type_at(170, 'I'); // not possible here
    host.type_at(180, 'Q');
    host.type_at(190, 'Q');
    host.type_at(200, 'Q');
    host.type_at(210, 'U');
    host.type_at(220, 'W');
    host.type_at(240, key::kEscape);
    Game(episode, host).run();
    CHECK(host.keys.empty());
    CHECK(host.clock < host.limit);
    CHECK(requests == 2);
    CHECK(host.automatic == true);
    CHECK(host.opened == std::string(kReleasesPage) + "/tag/v0.10.0");
}

void test_install_update(const jill::Episode& episode) {
    using namespace jill;
    const std::vector<std::uint8_t> archive(std::begin(kZip), std::end(kZip));
    for (const bool damaged : {true, false}) {
        const auto directory = std::filesystem::temp_directory_path() /
                               ("jill-session-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(directory);
        const auto program = directory / "jill-recomp.exe";
        std::ofstream(program) << "old";
        const UpdateHooks hooks{
            [&](const std::string&) -> std::optional<std::string> {
                const std::string digest = damaged ? std::string(64, '0') : sha256(std::as_bytes(std::span(archive)));
                return digest + "  jill-of-the-jungle-0.3.0-windows-x64.zip\n";
            },
            [&](const std::string&, const std::filesystem::path& file, std::uint64_t, const std::function<bool(std::uint64_t)>& progress) {
                std::ofstream(file, std::ios::binary)
                    .write(reinterpret_cast<const char*>(archive.data()), static_cast<std::streamsize>(archive.size()));
                return progress(archive.size());
            }};
        bool restarted = false;
        {
            SelfUpdater updater(hooks, directory, "jill-recomp.exe", "-windows-x64.zip");
            UpdatingHost host([](const std::string&) { return std::optional(release_answer("0.3.0")); });
            host.tools.updater = &updater;
            host.checker.start();
            host.limit = 1000;
            host.type_at(100, 'U');
            host.type_at(110, 'I');
            if (damaged) {
                host.type_at(120, 'Q');
                host.type_at(140, key::kEscape);
            }
            try {
                Game(episode, host).run();
            } catch (const RestartRequested&) {
                restarted = true;
            }
            CHECK(host.keys.empty());
            CHECK(host.clock < host.limit);
        }
        CHECK(restarted != damaged);
        CHECK((std::filesystem::file_size(program) == 3) == damaged);
        std::filesystem::remove_all(directory);
    }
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

// The original choice of an episode, when its program is among the game files.
bool test_launcher(const std::filesystem::path& root) {
    using namespace jill;
    const auto launcher = Launcher::find(root);
    if (!launcher) {
        return false;
    }
    class LauncherHost : public ScriptedHost { // where time only passes with the images
    public:
        void wait_retrace() override {
            if (++images % 4 == 0) {
                wait_tick();
            }
        }
        HeldKeys held_keys() override {
            HeldKeys state;
            state.shift = clock < 20 || clock >= press_at;
            return state;
        }
        int images = 0;
        std::uint32_t press_at = UINT32_MAX;
    };
    const auto choose = [&](std::initializer_list<int> keys) {
        LauncherHost host;
        host.limit = 1000;
        std::uint32_t tick = 30;
        for (const int typed : keys) {
            host.type_at(tick += 10, typed);
        }
        host.press_at = tick + 100; // the button held at first must not count
        const int chosen = launcher->choose(host);
        CHECK(host.keys.empty());
        CHECK(host.clock >= tick);
        return chosen;
    };
    CHECK(choose({}) == 1);
    CHECK(choose({key::kEnter}) == 1);
    CHECK(choose({key::kDown, key::kMenu}) == 2);
    CHECK(choose({key::kRight, key::kDown, key::kUp, key::kDown, key::kSpace}) == 3);
    CHECK(choose({'4', key::kDown}) == Launcher::kOrderingInfo);
    CHECK(choose({'3', key::kEscape}) == Launcher::kQuit);

    // A wide picture only adds to the original one.
    const Screen::Page original = launcher->picture(Screen::kWidth);
    const Screen::Page wide = launcher->picture(576);
    CHECK(wide.pixels.size() == std::size_t{576} * Screen::kHeight);
    for (int y = 0; y < Screen::kHeight; ++y) {
        CHECK(std::equal(original.pixels.begin() + y * 320, original.pixels.begin() + (y + 1) * 320, wide.pixels.begin() + y * 576 + 128));
    }
    // Black at first; then the current choice alone has a white frame.
    const Palette black = launcher->shades(0, 1);
    CHECK(std::all_of(original.pixels.begin(), original.pixels.end(), [&](std::uint8_t color) { return black[color * 3U] == 0; }));
    const Palette shades = launcher->shades(200, 2);
    CHECK(shades[(2 * 32 + 1) * 3] == 63);
    CHECK(shades[(1 * 32 + 1) * 3] < 63);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "data";
    const auto report = jill::inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", skipped\n";
        return kSkipped;
    }
    std::cout << "Original launcher: " << (test_launcher(root) ? "passed" : "absent") << '\n';
    for (const auto& status : report.episodes) {
        if (status.ready()) {
            const jill::Episode episode(root, status.number);
            test_save_and_restore(episode);
            test_menu_pages(episode);
            test_sound_options(episode);
            test_volume_options(episode);
            test_widescreen(episode);
            test_controls_menu(episode);
            test_resizing(episode);
            test_skip_title(episode);
            test_pause_menu(episode);
            test_drop_bag(episode);
            test_checkpoint_tune(episode);
            test_episode_chooser(episode, report);
            test_ask_updates(episode);
            test_updates_menu(episode);
            test_install_update(episode);
            std::cout << "Episode " << status.number << ": sessions passed\n";
        }
    }
    return 0;
}
