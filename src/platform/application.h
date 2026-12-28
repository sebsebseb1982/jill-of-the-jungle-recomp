#pragma once

#include "audio/device.h"

#include <filesystem>
#include <optional>
#include <string>

namespace jill {

struct ApplicationOptions {
    std::filesystem::path data_directory = "data";
    int episode = 0;
    int frames = 0;
    bool smoke_test = false;
    bool check_data = false;
    bool fullscreen = false;
    std::filesystem::path save_directory; // empty: the user's data directory
    std::optional<AudioDevice> music;
    std::optional<AudioDevice> sounds;
    bool offline = false;             // never looks for updates
    std::filesystem::path executable; // the running program, or empty if unknown
    bool show_help = false;
    bool show_version = false;
};

ApplicationOptions parse_application_options(int argc, char** argv);
// Throws RestartRequested (game/host.h) if a newer version has replaced the program.
int run_application(const ApplicationOptions& options);
void print_application_usage(const char* program);

} // namespace jill
