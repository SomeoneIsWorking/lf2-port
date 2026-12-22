#ifndef LF2_NETPLAY_HOST_STATE_H
#define LF2_NETPLAY_HOST_STATE_H

#include "com.h"
#include "cpu.h"
#include "crt_random.h"
#include "guest_clock.h"
#include "main_loop.h"

#include <cstdint>
#include <vector>

namespace lf2::netplay {

// What a snapshot holds beside guest memory: the host state the guest reads.
struct HostState {
    X86pCpu cpu{};
    CrtRandom random{};
    GuestClockState clock{};
    MainLoopState loop{};
    std::uint32_t heap_next = 0;
    ComState com{};
    std::uint32_t vram_next = 0;
    std::uint32_t pcm_next = 0;
    // GDI handles, the message queue, the music graph and the native overrides' state.
    std::vector<std::uint8_t> sections;

    static HostState capture();
    void restore() const;
};

} // namespace lf2::netplay

#endif
