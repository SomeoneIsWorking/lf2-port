#include "user_paths.h"

#include <lucent/platform.h>
#include <lucent/text.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace {

namespace fs = std::filesystem;

constexpr const char *kSettings = "lf2.cfg";

// What a launcher or the Android app chose; the files go straight into it.
fs::path chosen;

fs::path path_of(std::string_view utf8)
{
    return fs::path{std::u8string{utf8.begin(), utf8.end()}};
}

std::optional<fs::path> user_directory()
{
    return chosen.empty() ? lucent::platform::user_data_directory("lf2-port") : chosen;
}

int write_path(const fs::path &path, char *output, size_t capacity, char *error, size_t error_capacity)
{
    const std::string text = lucent::text::utf8(path);
    if (text.size() >= capacity) {
        std::snprintf(error, error_capacity, "%s is longer than %zu bytes", text.c_str(), capacity - 1);
        return 0;
    }
    std::snprintf(output, capacity, "%s", text.c_str());
    return 1;
}

int user_path(const char *name, char *output, size_t capacity, int create_directory, char *error, size_t error_capacity)
{
    if (!output || capacity == 0 || !error || error_capacity == 0) return 0;
    output[0] = 0;
    error[0] = 0;
    const std::optional<fs::path> directory = user_directory();
    if (!directory) {
        std::snprintf(error, error_capacity, "cannot resolve the OS user-data directory for lf2-port");
        return 0;
    }
    std::string problem;
    if (create_directory && !lucent::platform::ensure_user_data_directory(*directory, problem)) {
        std::snprintf(error, error_capacity, "cannot create the user-data directory: %s", problem.c_str());
        return 0;
    }
    return write_path(*directory / name, output, capacity, error, error_capacity);
}

} // namespace

extern "C" int user_paths_config_file(char *output, size_t capacity, int create_directory, char *error,
                                      size_t error_capacity)
{
    return user_path(kSettings, output, capacity, create_directory, error, error_capacity);
}

extern "C" int user_paths_use_directory(const char *directory)
{
    const fs::path path = path_of(directory ? directory : "");
    if (!path.is_absolute()) return 0;
    chosen = path;
    return 1;
}

extern "C" int user_paths_bring_settings(char *error, size_t error_capacity)
{
    if (!error || error_capacity == 0) return 0;
    error[0] = 0;
    const std::optional<fs::path> own = lucent::platform::user_data_directory("lf2-port");
    std::error_code absent;
    if (chosen.empty() || !own || fs::exists(chosen / kSettings, absent) || fs::exists(chosen / "game", absent) ||
        !fs::exists(*own / kSettings, absent))
        return 1;
    std::ifstream in{*own / kSettings, std::ios::binary};
    const std::string settings{std::istreambuf_iterator<char>{in}, {}};
    std::string problem;
    if (!in || !lucent::platform::write_file_atomically(chosen / kSettings, settings, problem)) {
        std::snprintf(error, error_capacity, "the player's settings could not be copied: %s", problem.c_str());
        return 0;
    }
    return 1;
}

extern "C" int user_paths_game_directory(char *output, size_t capacity, char *error, size_t error_capacity)
{
    return user_path("game", output, capacity, 1, error, error_capacity);
}

extern "C" int user_paths_import_directory(char *output, size_t capacity, char *error, size_t error_capacity)
{
    return user_path("game-import", output, capacity, 1, error, error_capacity);
}

extern "C" int user_paths_scratch_directory(char *output, size_t capacity, char *error, size_t error_capacity)
{
    if (!user_path("scratch", output, capacity, 1, error, error_capacity)) return 0;
    std::string problem;
    if (!lucent::platform::ensure_user_data_directory(path_of(output), problem)) {
        std::snprintf(error, error_capacity, "cannot create %s: %s", output, problem.c_str());
        return 0;
    }
    return 1;
}

extern "C" int user_paths_data_directory(char *output, size_t capacity, char *error, size_t error_capacity)
{
    return user_path("", output, capacity, 1, error, error_capacity);
}
