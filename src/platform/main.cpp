#include "platform/application.h"

#include "core/version.h"

#include <exception>
#include <iostream>

int main(int argc, char** argv) {
    try {
        const jill::ApplicationOptions options = jill::parse_application_options(argc, argv);
        if (options.show_help) {
            jill::print_application_usage(argv[0]);
            return 0;
        }
        if (options.show_version) {
            std::cout << "jill-recomp " << jill::kVersion << '\n';
            return 0;
        }
        return jill::run_application(options);
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        jill::print_application_usage(argv[0]);
        return 1;
    }
}
