#ifndef LF2_NETPLAY_ROLLBACK_STATE_H
#define LF2_NETPLAY_ROLLBACK_STATE_H

#include "frame_state.h"
#include "guest_memory.h"
#include "host_state.h"

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace lf2::netplay {

// Snapshots of the session state in ring slots, taken and loaded between frames: guest logic
// memory through the write journal, and the host state the guest reads. Surfaces and sound
// buffers are left out: each frame draws them again from logic. The hash is kept current from
// the pages each frame wrote.
class RollbackState {
  public:
    static constexpr int kSlots = 9;
    using PageHash = std::pair<std::uint32_t, std::uint64_t>;

    // nullptr, logged, where the write journal cannot run.
    static std::unique_ptr<RollbackState> start();
    ~RollbackState();
    RollbackState(const RollbackState &) = delete;
    RollbackState &operator=(const RollbackState &) = delete;
    RollbackState(RollbackState &&) = delete;
    RollbackState &operator=(RollbackState &&) = delete;

    void save(int slot);
    void load(int slot);
    [[nodiscard]] std::uint64_t hash();

    // Every logic page's address and hash.
    [[nodiscard]] std::vector<PageHash> page_hashes();

  private:
    RollbackState() : hash_(HashScope::Logic)
    {
    }

    struct Slot {
        bool valid = false;
        std::uint64_t mark = 0;
        GuestMappingState mapping{};
        HostState host;
    };

    void refresh_open_pages();

    std::array<Slot, kSlots> slots_{};
    StateHash hash_;
};

} // namespace lf2::netplay

#endif
