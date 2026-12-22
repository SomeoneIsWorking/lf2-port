#include "start_state.h"

#include "dsound.h"
#include "frame_state.h"
#include "guest.h"
#include "guest_clock.h"
#include "port_entry.h"
#include "session_inputs.h"
#include "startup_init.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace lf2::netplay {
namespace {

// Every session's calendar: 2009-01-01 00:00 UTC. The game only prints it.
constexpr GuestCalendar kSessionCalendar{1230768000LL * 1000000000LL, 0};
constexpr std::array<std::uint8_t, kStatePageSize> kZeroPage{};

void add_span(std::uint32_t address, std::uint32_t size, const std::uint8_t *, void *context)
{
    if (is_media(address)) {
        return;
    }
    auto &pages = *static_cast<std::vector<std::uint32_t> *>(context);
    const std::uint32_t last = (address + size - 1) / kStatePageSize;
    for (std::uint32_t page = address / kStatePageSize; page <= last; ++page) {
        pages.push_back(page * kStatePageSize);
    }
}

// Every page the game's logic has mapped, in address order.
std::vector<std::uint32_t> logic_pages()
{
    std::vector<std::uint32_t> pages;
    guest_memory_for_each_span(add_span, &pages);
    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    return pages;
}

} // namespace

StartState StartState::take()
{
    StartState start;
    start.host_ = HostState::capture();
    start.mapping_ = guest_memory_mapping_state();
    for (const std::uint32_t address : logic_pages()) {
        const std::uint8_t *page = g_mem + address;
        if (std::memcmp(page, kZeroPage.data(), kStatePageSize) == 0) {
            start.pages_.push_back(Page{address, kZero});
            continue;
        }
        start.pages_.push_back(Page{address, static_cast<std::uint32_t>(start.bytes_.size())});
        start.bytes_.insert(start.bytes_.end(), page, page + kStatePageSize);
    }
    return start;
}

void StartState::enter(std::uint32_t seed) const
{
    auto known = pages_.begin();
    for (const std::uint32_t address : logic_pages()) {
        while (known != pages_.end() && known->address < address) {
            ++known;
        }
        // A page mapped since goes back to the zeroes it was mapped with.
        const bool kept = known != pages_.end() && known->address == address && known->offset != kZero;
        const std::uint8_t *was = kept ? bytes_.data() + known->offset : kZeroPage.data();
        if (std::memcmp(g_mem + address, was, kStatePageSize) != 0) {
            guest_memory_before_write(address, kStatePageSize);
            std::memcpy(g_mem + address, was, kStatePageSize);
        }
    }
    guest_memory_mapping_restore(mapping_);
    host_.restore();
    dsound_stop_all();
    wide_apply();
    startup_frontend_clear_controls();
    guest_clock_take_calendar(kSessionCalendar);
    port_entry_write_dates();
    crt_random_seed(crt_random_guest(), seed);
}

} // namespace lf2::netplay
