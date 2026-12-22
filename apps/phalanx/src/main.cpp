// The phalanx host: creates the first instance, registers the compiled-in
// modules, and submits the startup description as the one start command.
#include "compiled_modules.hpp"
#include "refusal.hpp"

#include <phalanx/framework.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool read_file(const char* path, std::string& text) {
    std::ifstream file{path, std::ios::binary};
    if (!file) {
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    text = buffer.str();
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: phalanx <startup-description-file>\n";
        return 2;
    }

    std::string startup_description;
    if (!read_file(argv[1], startup_description)) {
        std::cerr << "phalanx: cannot read startup description '" << argv[1] << "'\n";
        return 1;
    }

    std::cout << "phalanx " << phalanx::framework_version() << '\n';
    for (const phalanx_module_info* module : phalanx::host::compiled_modules()) {
        const auto result = phalanx::check_module(*module);
        if (result != phalanx::connect_result::accepted) {
            std::cerr << "phalanx: " << phalanx::host::refusal_message(*module, result) << '\n';
            return 1;
        }
        std::cout << "  module " << module->name << ' ' << module->version << '\n';
    }

    // Not built yet: create the first instance, register the modules above,
    // submit startup_description as the start command, wait for the instance
    // to stop, and stop it cleanly on Ctrl+C or SIGTERM.
    return 0;
}
