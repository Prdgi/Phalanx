// The phalanx host: creates the first instance, registers the compiled-in
// modules, and submits the startup description as the one start command.
#include "compiled_modules.hpp"

#include <phalanx/framework.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {

std::string_view reason_name(phalanx::connect_result result) noexcept {
    switch (result) {
    case phalanx::connect_result::accepted:
        return "accepted";
    case phalanx::connect_result::unsupported_boundary:
        return "unsupported_boundary";
    case phalanx::connect_result::missing_name_or_version:
        return "missing_name_or_version";
    case phalanx::connect_result::missing_provider:
        return "missing_provider";
    case phalanx::connect_result::invalid_name:
        return "invalid_name";
    case phalanx::connect_result::name_taken:
        return "name_taken";
    }
    return "unknown reason";
}

// Prints only the fields check_module has passed by the time it gives result:
// a later field may be null, or laid out differently by another version.
void print_refusal(const phalanx_module_info& module, phalanx::connect_result result) {
    std::cerr << "phalanx: module ";
    if (result == phalanx::connect_result::missing_provider ||
        result == phalanx::connect_result::invalid_name) {
        std::cerr << '\'' << module.name << "' " << module.version << ' ';
    }
    if (result == phalanx::connect_result::invalid_name) {
        std::cerr << "from '" << module.provider << "' ";
    }
    std::cerr << "refused: " << reason_name(result) << '\n';
}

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
        const phalanx::connect_result result = phalanx::check_module(*module);
        if (result != phalanx::connect_result::accepted) {
            print_refusal(*module, result);
            return 1;
        }
        std::cout << "  module " << module->name << ' ' << module->version << '\n';
    }

    // Not built yet: create the first instance, register the modules above,
    // submit startup_description as the start command, wait for the instance
    // to stop, and stop it cleanly on Ctrl+C or SIGTERM.
    return 0;
}
