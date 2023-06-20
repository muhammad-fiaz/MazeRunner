// SPDX-License-Identifier: GPL-3.0-only
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#include "mazerunner/version.hpp"
#include "platform/terminal.hpp"
#include "storage/save.hpp"
#include "ui/app.hpp"

namespace {

void printHelp() {
    std::cout << "MazeRunner " << MAZERUNNER_VERSION << " - endless terminal maze thriller\n";
    std::cout << "Copyright (C) 2023 Muhammad Fiaz\n";
    std::cout << "Author: Muhammad Fiaz   License: GPL-3.0-only\n\n";
    std::cout << "Usage: MazeRunner [options]\n";
    std::cout << "  --help       Show this help and exit\n";
    std::cout << "  --version    Show version and exit\n";
    std::cout << "  --seed N     Start a run immediately with seed N (same seed, same mazes)\n";
    std::cout << "  --no-color   Disable colour output\n\n";
    std::cout << "Controls: WASD/arrows move, Space dash, E decoy, F wall, P/Esc pause, Q quit\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::optional<std::uint64_t> seed;
    bool noColor = false;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp();
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "MazeRunner " << MAZERUNNER_VERSION << "\n";
            return 0;
        }
        if (arg == "--no-color") {
            noColor = true;
            continue;
        }
        if (arg == "--seed") {
            if (i + 1 >= argc) {
                std::cerr << "MazeRunner: --seed needs a numeric argument\n";
                return 2;
            }
            std::string value = argv[++i];
            try {
                std::size_t used = 0;
                unsigned long long parsed = std::stoull(value, &used);
                if (used != value.size()) throw std::invalid_argument("trailing characters");
                seed = static_cast<std::uint64_t>(parsed);
            } catch (...) {
                std::cerr << "MazeRunner: invalid seed '" << value << "'\n";
                return 2;
            }
            continue;
        }
        std::cerr << "MazeRunner: unknown option '" << arg << "' (try --help)\n";
        return 2;
    }

    auto terminal = mr::Terminal::create();
    mr::SaveStore store(mr::defaultDataDir());
    mr::Settings settings = store.loadSettings();
    if (noColor) settings.color = false;

    try {
        mr::App app(*terminal, store, settings, noColor, seed);
        return app.run();
    } catch (const std::exception& ex) {
        std::cerr << "MazeRunner: fatal error: " << ex.what() << "\n";
        return 1;
    }
}
