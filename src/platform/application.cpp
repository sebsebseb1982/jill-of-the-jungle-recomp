#include "platform/application.h"

#include "core/data.h"
#include "core/self_update.h"
#include "core/update_checker.h"
#include "core/version.h"
#include "game/episode.h"
#include "game/game.h"
#include "game/launcher.h"
#include "platform/http_get.h"
#include "platform/sdl_host.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>

namespace jill {
namespace {

int parse_integer(const std::string& text, const std::string& option) {
    std::size_t consumed = 0;
    const int value = std::stoi(text, &consumed);
    if (consumed != text.size()) {
        throw std::invalid_argument("Invalid integer for " + option + ": " + text);
    }
    return value;
}

AudioDevice parse_device(const std::string& text, const std::string& option) {
    if (const auto device = parse_audio_device(text)) {
        return *device;
    }
    throw std::invalid_argument("Unknown device for " + option + ": " + text);
}

const EpisodeStatus& select_episode(const DataReport& report, int requested) {
    if (requested != 0) {
        const auto iterator = std::find_if(report.episodes.begin(), report.episodes.end(), [requested](const EpisodeStatus& episode) {
            return episode.number == requested;
        });
        if (iterator == report.episodes.end() || !iterator->ready()) {
            throw std::runtime_error("Episode " + std::to_string(requested) + " is missing, incomplete, or unsupported");
        }
        return *iterator;
    }
    const auto iterator = std::find_if(report.episodes.begin(), report.episodes.end(), [](const EpisodeStatus& episode) {
        return episode.ready();
    });
    if (iterator == report.episodes.end()) {
        throw std::runtime_error("No supported and complete Jill episode found in " + report.root.string());
    }
    return *iterator;
}

void print_data_report(const DataReport& report) {
    std::cout << "Data directory: " << report.root << '\n';
    for (const auto& error : report.errors) {
        std::cerr << "Error: " << error << '\n';
    }
    for (const auto& episode : report.episodes) {
        std::cout << "Episode " << episode.number << ": "
                  << (episode.supported_version ? "supported" : "unsupported or absent")
                  << ", " << episode.level_files.size() << " level/map file(s), "
                  << (episode.ready() ? "ready" : "incomplete") << '\n';
        for (const auto& missing : episode.missing_files) {
            std::cout << "  missing: " << missing << '\n';
        }
    }
}

// Exercises the window, the renderer and the clock without any game data.
[[noreturn]] void show_test_picture(SdlHost& host) {
    Screen::Page page{};
    Palette palette{};
    for (std::size_t i = 0; i < page.pixels.size(); ++i) {
        page.pixels[i] = static_cast<std::uint8_t>(i % Screen::kWidth);
    }
    for (std::size_t i = 0; i < palette.size(); ++i) {
        palette[i] = static_cast<std::uint8_t>(i / 3 / 4);
    }
    while (true) { // the host leaves after the requested number of frames
        host.present(page, palette);
        host.wait_retrace();
    }
}

// Everything that uses the network, which nothing does before the player agrees.
class UpdateTools {
public:
    explicit UpdateTools(const ApplicationOptions& options) {
        const std::filesystem::path directory = options.executable.parent_path();
        if (!directory.empty() && clean_after_update(directory) != 0) {
            std::cerr << "Warning: files of the previous version are still in use\n";
        }
        const char* suffix = platform_archive_suffix();
        if (options.offline || options.frames != 0 || suffix == nullptr) {
            return;
        }
        const auto fetch = [](const std::string& url) { return http_get(url); };
        checker_.emplace(fetch, kVersion);
        if (!checker_->supported()) {
            checker_.reset();
            return;
        }
        if (directory.empty() || !install_dir_writable(directory)) {
            return;
        }
        const auto download = [](const std::string& url, const std::filesystem::path& file, std::uint64_t size,
                                 const std::function<bool(std::uint64_t)>& progress) { return http_download(url, file, size, progress); };
        try {
            updater_.emplace(UpdateHooks{fetch, download}, directory, options.executable.filename().string(), suffix);
        } catch (const std::system_error&) { // a name that the code page of Windows does not have
        }
    }

    Updates get() { return {checker_ ? &*checker_ : nullptr, updater_ ? &*updater_ : nullptr}; }

private:
    std::optional<UpdateChecker> checker_;
    std::optional<SelfUpdater> updater_;
};

void look_for_updates(const Episode& episode, SdlHost& host) {
    Game(episode, host).ask_updates();
    if (UpdateChecker* checker = host.updates().checker; checker != nullptr && host.automatic_updates().value_or(false)) {
        checker->start();
    }
}

void play_episodes(const DataReport& report, const ApplicationOptions& options, SdlHost& host) {
    look_for_updates(Episode(report.root, select_episode(report, options.episode).number), host);
    const auto play = [&](int number, bool choose) {
        const Episode episode(report.root, number);
        host.set_title(episode.exe().text("_v_title"));
        Game game(episode, host);
        return choose ? game.choose_episode(report) : (game.run(), 0);
    };
    const auto ready = std::count_if(report.episodes.begin(), report.episodes.end(), [](const EpisodeStatus& status) { return status.ready(); });
    if (options.episode != 0 || ready == 1) {
        play(select_episode(report, options.episode).number, false);
        return;
    }
    const int first = select_episode(report, 0).number;
    const auto launcher = Launcher::find(report.root);
    const auto choose = [&] {
        if (!launcher) {
            return play(first, true);
        }
        host.set_title("Jill of the Jungle");
        while (true) {
            const int chosen = launcher->choose(host);
            if (chosen == Launcher::kQuit) {
                return 0;
            }
            if (chosen != Launcher::kOrderingInfo && report.episodes[static_cast<std::size_t>(chosen - 1)].ready()) {
                return chosen;
            }
            // The original opened its catalog, for a missing episode too.
            const Episode episode(report.root, first);
            Game(episode, host).show_ordering_info();
        }
    };
    while (const int chosen = choose()) {
        play(chosen, false);
    }
}

} // namespace

ApplicationOptions parse_application_options(int argc, char** argv) {
    ApplicationOptions options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        const auto next_value = [&]() -> std::string {
            if (index + 1 >= argc) {
                throw std::invalid_argument("Missing value after " + argument);
            }
            return argv[++index];
        };
        if (argument == "--data") {
            options.data_directory = next_value();
        } else if (argument == "--episode") {
            options.episode = parse_integer(next_value(), argument);
            if (options.episode < 1 || options.episode > 3) {
                throw std::invalid_argument("--episode must be 1, 2, or 3");
            }
        } else if (argument == "--frames") {
            options.frames = parse_integer(next_value(), argument);
            if (options.frames <= 0) {
                throw std::invalid_argument("--frames must be positive");
            }
        } else if (argument == "--saves") {
            options.save_directory = next_value();
        } else if (argument == "--music") {
            options.music = parse_device(next_value(), argument);
        } else if (argument == "--sounds") {
            options.sounds = parse_device(next_value(), argument);
            if (options.sounds == AudioDevice::kNone) {
                throw std::invalid_argument("--sounds must be soundblaster or speaker; N turns sounds off in the game");
            }
        } else if (argument == "--smoke-test") {
            options.smoke_test = true;
            if (options.frames == 0) {
                options.frames = 2;
            }
        } else if (argument == "--check-data") {
            options.check_data = true;
        } else if (argument == "--fullscreen") {
            options.fullscreen = true;
        } else if (argument == "--offline") {
            options.offline = true;
        } else if (argument == "--help" || argument == "-h") {
            options.show_help = true;
        } else if (argument == "--version") {
            options.show_version = true;
        } else {
            throw std::invalid_argument("Unknown option: " + argument);
        }
    }
    return options;
}

void print_application_usage(const char* program) {
    std::cout << "Usage: " << program << " [options]\n"
              << "  --data DIRECTORY       Original game files (default: data)\n"
              << "  --episode 1|2|3        Select an episode\n"
              << "  --music DEVICE         soundblaster, speaker or off (remembered from the F2 menu)\n"
              << "  --sounds DEVICE        soundblaster or speaker (likewise)\n"
              << "  --saves DIRECTORY      Saved games and settings (default: user data directory)\n"
              << "  --check-data           Validate files and exit\n"
              << "  --fullscreen           Start in desktop fullscreen\n"
              << "  --offline              Never look for updates\n"
              << "  --smoke-test           Render without original data and exit\n"
              << "  --frames N             Stop after N frames\n"
              << "  --version              Print the port version\n"
              << "  --help                 Show this help\n";
}

int run_application(const ApplicationOptions& options) {
    const DataReport report = inspect_data_directory(options.data_directory);
    if (options.check_data) {
        print_data_report(report);
        return report.any_ready() ? 0 : 2;
    }

    HostOptions host_options;
    host_options.user_directory = options.save_directory;
    host_options.fullscreen = options.fullscreen;
    host_options.hidden = options.smoke_test;
    host_options.frames = options.frames;
    host_options.music = options.music;
    host_options.sounds = options.sounds;

    try {
        if (options.smoke_test) {
            SdlHost host(host_options);
            show_test_picture(host);
        } else {
            select_episode(report, options.episode); // reports missing files before opening a window
            UpdateTools updates(options);
            host_options.updates = updates.get();
            SdlHost host(host_options);
            play_episodes(report, options, host);
        }
    } catch (const QuitRequested&) {
    }
    return 0;
}

} // namespace jill
