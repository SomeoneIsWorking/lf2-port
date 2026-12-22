#ifndef LF2_NETPLAY_START_STATE_H
#define LF2_NETPLAY_START_STATE_H

#include "guest_memory.h"
#include "host_state.h"

#include <cstdint>
#include <vector>

namespace lf2::netplay {

// This game as it stood after loading, before its first frame with a player. Both players of a
// session go back to their own, so they start equal and neither takes the other's memory.
class StartState {
  public:
    static StartState take();
    // The game is as it was at `take`, except for its random numbers, which follow `seed`, and its
    // calendar, which is every session's, and its view width, which is the held one,
    // and the players' own keys and names, which it clears. No rollback state may be running.
    void enter(std::uint32_t seed) const;

  private:
    struct Page {
        std::uint32_t address = 0;
        // Where its bytes start in `bytes_`, or kZero.
        std::uint32_t offset = 0;
    };
    static constexpr std::uint32_t kZero = 0xffffffffU;

    HostState host_;
    GuestMappingState mapping_{};
    // In address order.
    std::vector<Page> pages_;
    std::vector<std::uint8_t> bytes_;
};

} // namespace lf2::netplay

#endif
