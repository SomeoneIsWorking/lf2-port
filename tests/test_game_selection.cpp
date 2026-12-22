#include "game_selection.h"
#include "test_environment.h"
#include "user_paths.h"

#include <cstdlib>
#include <iostream>
#include <string_view>

int main(int argc, char **argv)
{
    // Set here because Wine gives each program its own data folder as it starts.
    const char *user_data = std::getenv("LF2_TEST_USER_DATA");
    if (user_data == nullptr || !test_set_environment(TEST_USER_DATA_VARIABLE, user_data)) {
        std::cerr << "LF2_TEST_USER_DATA must name a folder\n";
        return 2;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--bring-settings") {
        char error[512];
        if (user_paths_use_directory(argv[2]) && user_paths_bring_settings(error, sizeof error)) return 0;
        std::cerr << error << "\n";
        return 1;
    }
    if ((argc == 4 || argc == 5) && std::string_view(argv[1]) == "--copy") {
        char error[512];
        if (game_selection_copy(argv[2], argv[3], argc == 5 ? argv[4] : nullptr, error, sizeof error)) return 0;
        std::cerr << error << "\n";
        return 1;
    }
    const bool staged = argc == 3 && std::string_view(argv[1]) == "--staged";
    if ((!staged && argc != 2) || (staged && argc != 3)) {
        std::cerr << "usage: test_game_selection [--staged] <selection>\n";
        return 2;
    }
    char executable[4096];
    char error[512];
    const char *selection = argv[staged ? 2 : 1];
    const int resolved =
        staged ? game_selection_resolve_staged(selection, executable, sizeof executable, error, sizeof error)
               : game_selection_resolve(selection, executable, sizeof executable, error, sizeof error);
    if (!resolved) {
        std::cerr << error << "\n";
        return 1;
    }
    std::cout << executable << "\n";
    return 0;
}
