// Enters every shipped board and presses random keys: whatever happens, the game must neither fail
// nor stop, and its objects must stay in the table. Boards are entered by restoring them as saves.
#include "check.h"
#include "core/binary_reader.h"
#include "core/data.h"
#include "game/episode.h"
#include "game/game.h"
#include "headless_host.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>

namespace {

constexpr int kSkipped = 77;
constexpr std::uint32_t kTicks = 6000;

class MonkeyHost : public HeadlessHost {
public:
    explicit MonkeyHost(std::uint32_t seed) : seed_(seed) {}

    jill::HeldKeys held_keys() override {
        if (clock < 120) {
            return {};
        }
        if (clock >= change_at_) {
            change_at_ = clock + 2 + random() % 25;
            held.right = random() % 5 < 2;
            held.left = !held.right && random() % 3 == 0;
            held.up = random() % 4 == 0;
            held.down = !held.up && random() % 5 == 0;
            held.shift = random() % 2 == 0;
            held.alt = random() % 3 == 0;
            if (random() % 40 == 0) {
                static constexpr int kKeys[] = {jill::key::kEnter, 'P', 'T', 'N', 'X', 'X', 'X'};
                type_at(clock, kKeys[random() % std::size(kKeys)]);
            }
        }
        return held;
    }

private:
    std::uint32_t random() {
        seed_ = seed_ * 1103515245 + 12345;
        return seed_ >> 16 & 0x7FFF;
    }
    std::uint32_t seed_;
    std::uint32_t change_at_ = 0;
};

} // namespace

int main(int argc, char** argv) {
    using namespace jill;
    const std::filesystem::path root = argc > 1 ? argv[1] : "data";
    const auto report = inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", skipped\n";
        return kSkipped;
    }
    const DataDirectory directory(root);
    int failures = 0;
    for (const auto& status : report.episodes) {
        if (!status.ready()) {
            continue;
        }
        const Episode episode(root, status.number);
        const std::string extension = ".jn" + std::to_string(status.number);
        std::set<std::string> visited;
        int boards = 0;
        int most_objects = 0;
        for (const auto& [name, path] : directory.entries()) {
            if (!name.ends_with(extension) || name.starts_with("intro")) {
                continue;
            }
            Board board = parse_board(read_file_bytes(path));
            for (const bool wide : {false, true}) {
                MonkeyHost host(static_cast<std::uint32_t>(status.number * 1000 + boards));
                host.wide = wide;
                host.width = boards % 2 == 0 ? 432 : 1280;
                host.limit = kTicks;
                const std::string prefix = episode.exe().text("_savepfx");
                host.files[prefix + ".0"] = serialize_board(board);
                host.files[prefix + "m.0"] = *episode.load(episode.exe().text("_mapboard"));
                Configuration configuration;
                configuration.slot_names[0] = "MONKEY";
                host.files["jill" + std::to_string(status.number) + ".cfg"] = serialize_configuration(configuration);
                host.type_at(80, 'R');
                host.type_at(90, key::kEnter);
                int played = 0;
                try {
                    Game game(episode, host);
                    game.on_tick = [&](const Game& state) {
                        ++played;
                        most_objects = std::max(most_objects, state.object_count());
                        visited.insert(state.board_name());
                    };
                    game.run();
                } catch (const QuitRequested&) {
                } catch (const std::exception& error) {
                    std::cerr << name << ", tick " << host.clock << ": " << error.what() << '\n';
                    ++failures;
                }
                if (played < 3000) {
                    std::cerr << name << ": only " << played << " ticks played\n";
                    ++failures;
                }
            }
            ++boards;
        }
        std::cout << "Episode " << status.number << ": " << boards << " boards, " << visited.size() << " visited, at most " << most_objects
                  << " objects\n";
    }
    return failures == 0 ? 0 : 1;
}
