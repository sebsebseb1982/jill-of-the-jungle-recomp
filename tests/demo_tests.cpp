// Replays the demos recorded with the original game: any difference in the rules, in the order of
// updates or in the use of random numbers makes Jill miss a jump and end up somewhere else.
#include "check.h"
#include "core/data.h"
#include "game/episode.h"
#include "game/game.h"
#include "headless_host.h"

#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

constexpr int kSkipped = 77;

struct Checkpoint {
    int episode;
    int demo;
    int tick;
    int level;
    int kind;
    int x;
    int y;
};

// Positions published by an independent reimplementation (captaineos/jill-of-the-jungle-recomp), except episode 2
// demo 2. That demo was recorded with version 1.0, where knives and blades kill demons; the supported
// executable has other demon rules, so Jill dies at tick 277. With the 1.0 rules this code reaches the
// published positions (488,208 at tick 299; 784,160 at tick 699); 276 is the last common tick.
constexpr Checkpoint kExpected[] = {
    {1, 0, 1000, 101, 0, 432, 960},  {1, 0, 2000, 102, 0, 632, 732},  {1, 0, 2450, 102, 0, 672, 896},
    {1, 0, 3000, 103, 57, 600, 668}, {1, 0, 3500, 103, 57, 672, 870}, {1, 0, 4200, 103, 0, 1384, 960},
    {2, 0, 300, 3, 0, 1216, 736},    {2, 0, 700, 4, 0, 1072, 896},    {2, 1, 276, 9, 0, 360, 208},
    {2, 2, 299, 17, 0, 352, 928},    {2, 2, 699, 18, 0, 1008, 800},
    {3, 0, 400, 1, 0, 176, 58},      {3, 0, 800, 1, 0, 688, 384},     {3, 0, 1079, 1, 0, 1016, 80},
    {3, 1, 399, 5, 0, 200, 528},     {3, 1, 799, 5, 0, 104, 20},      {3, 1, 949, 5, 0, 288, 192},
    {3, 2, 399, 12, 0, 928, 734},    {3, 2, 799, 12, 0, 408, 832},    {3, 2, 933, 12, 0, 400, 832},
};

} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path root = argc > 1 ? argv[1] : "data";
    const bool trace = argc > 2 && std::strcmp(argv[2], "--trace") == 0;
    const auto report = jill::inspect_data_directory(root);
    if (!report.any_ready()) {
        std::cout << "No game data in " << root << ", skipped\n";
        return kSkipped;
    }
    int failures = 0;
    for (const auto& status : report.episodes) {
        if (!status.ready()) {
            continue;
        }
        const jill::Episode episode(root, status.number);
        const int demos = status.number == 1 ? 1 : 3;
        for (int run = 0; run < demos * 3; ++run) { // a wide picture must not change the rules
            const int demo = run / 3;
            HeadlessHost host;
            host.wide = run % 3 != 0;
            host.width = run % 3 == 1 ? 432 : 1280;
            host.limit = 20000;
            jill::Game game(episode, host);
            int checked = 0;
            int last = 0;
            game.on_tick = [&](const jill::Game& state) {
                last = state.game_count();
                const auto& player = state.object(0);
                if (trace) {
                    std::cout << status.number << ' ' << demo << ' ' << last << ' ' << state.board_name() << ' '
                              << state.player().level << ' ' << int{player.kind} << ' ' << player.x << ' ' << player.y << ' '
                              << player.state << '\n';
                }
                for (const Checkpoint& expected : kExpected) {
                    if (expected.episode == status.number && expected.demo == demo && expected.tick == last) {
                        ++checked;
                        if (state.player().level != expected.level || player.kind != expected.kind || player.x != expected.x ||
                            player.y != expected.y) {
                            ++failures;
                            std::cerr << "Episode " << status.number << " demo " << demo + 1 << " tick " << last << ": level "
                                      << state.player().level << " kind " << int{player.kind} << " at " << player.x << ',' << player.y
                                      << ", expected level " << expected.level << " kind " << expected.kind << " at " << expected.x
                                      << ',' << expected.y << '\n';
                        }
                    }
                }
            };
            game.run_demo(demo);
            std::cout << "Episode " << status.number << " demo " << demo + 1 << (host.wide ? ", " + std::to_string(host.width) + " pixels wide: " : std::string(": ")) << last << " ticks, " << checked
                      << " positions compared\n";
        }
    }
    return failures == 0 ? 0 : 1;
}
