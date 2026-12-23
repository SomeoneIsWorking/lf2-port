/* The port's own updates on Linux, Windows and macOS: update.h over shared/self-update, which checks,
 * downloads, replaces and restarts. This gives it LF2's names and says when it may ask. */
#include "update.h"

#include "environment.h"
#include "hostwin.h"
#include "lf2_log.h"
#include "options.h"
#include "user_paths.h"

#include <SDL3/SDL.h>

#include <array>
#include <memory>

namespace {

constexpr const char *kReleasePage = "https://github.com/SomeoneIsWorking/lf2-port/releases/latest";

constexpr const char *kAsset =
#ifdef _WIN32
    "LF2-Port-windows-x86_64.zip";
#elif defined(__APPLE__)
    "LF2-Port-macos-arm64.zip";
#else
    "LF2-Port-x86_64.AppImage";
#endif

/* What it is called inside a ZIP. */
constexpr const char *kProgram =
#ifdef _WIN32
    "LF2-Port.exe";
#else
    "lf2";
#endif

constexpr std::array kKeys{LF2_UPDATE_KEYS};

/* tools/build/product_version.py looks for the first in a package. */
constexpr const char *kBuild =
#ifdef LF2_RELEASE_BUILD
    "release package";
#else
    "developer build";
#endif

std::unique_ptr<self_update::Updater> updater;

self_update::Options options()
{
    self_update::Options wanted;
    wanted.product = "LF2-Port";
    wanted.repository = "SomeoneIsWorking/lf2-port";
    wanted.version = LF2_VERSION;
    wanted.asset = kAsset;
    wanted.keys.assign(kKeys.begin(), kKeys.end());
    wanted.program = kProgram;
#ifdef LF2_RELEASE_BUILD
    wanted.release_build = true;
#endif
    if (const char *api = lf2_environment_get(LF2_ENV_UPDATE_API)) {
        wanted.api = api;
    }
    std::array<char, 1024> directory{};
    std::array<char, 256> error{};
    if (user_paths_data_directory(directory.data(), directory.size(), error.data(), error.size())) {
        const std::string_view utf8{directory.data()};
        wanted.state_dir = std::u8string{utf8.begin(), utf8.end()};
    } else {
        lf2_log_writef(LF2_LOG_ERROR, "update", "the day of the last check cannot be kept: %s", error.data());
    }
    return wanted;
}

} // namespace

extern "C" int update_startup(int argc, char **argv, int *code)
{
    const auto ended = self_update::startup(argc, argv, LF2_VERSION);
    *code = ended.value_or(0);
    return ended.has_value() ? 1 : 0;
}

extern "C" void update_begin(void)
{
    lf2_log_writef(LF2_LOG_INFO, "update", "Little Fighter 2 port %s, %s", LF2_VERSION, kBuild);
    if (!lf2::update::offered()) {
        return;
    }
    updater = std::make_unique<self_update::Updater>(options());
    if (opt_update_check()) {
        updater->check_quietly();
    }
}

extern "C" void update_confirm_started(void)
{
    self_update::confirm_started();
}

extern "C" int update_finish(int code)
{
    updater.reset();
    return self_update::finish(code);
}

extern "C" int update_by_system(void)
{
    return 0;
}

extern "C" void update_request(void)
{
}

namespace lf2::update {

bool offered()
{
    return !self_update::started_by_launcher();
}

self_update::Status status()
{
    return updater ? updater->status() : self_update::Status{};
}

const char *own_version()
{
    return LF2_VERSION;
}

void check_now()
{
    if (updater) {
        updater->check_now();
    }
}

void install()
{
    if (updater) {
        updater->update();
    }
}

void restart()
{
    if (updater) {
        updater->restart_when_closed();
        hostwin_request_quit();
    }
}

void open_release_page()
{
    if (!SDL_OpenURL(kReleasePage)) {
        lf2_log_writef(LF2_LOG_ERROR, "update", "%s could not be opened: %s", kReleasePage, SDL_GetError());
    }
}

} // namespace lf2::update
