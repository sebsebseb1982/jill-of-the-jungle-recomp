#include "platform/application.h"

#include "core/version.h"
#include "game/host.h"
#include "platform/process.h"

#include <exception>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv) {
    const std::filesystem::path executable = jill::current_executable();
    try {
        jill::ApplicationOptions options = jill::parse_application_options(argc, argv);
        if (options.show_help) {
            jill::print_application_usage(argv[0]);
            return 0;
        }
        if (options.show_version) {
            std::cout << "jill-recomp " << jill::kVersion << '\n';
            return 0;
        }
        options.executable = executable;
        return jill::run_application(options);
    } catch (const jill::RestartRequested&) { // the window is closed by now
        if (jill::relaunch(executable, argc, argv)) {
            return 0;
        }
        std::cerr << "Error: the new version is installed, but could not be started\n";
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        jill::print_application_usage(argv[0]);
        return 1;
    }
}
