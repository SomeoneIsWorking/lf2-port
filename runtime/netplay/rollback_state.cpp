#include "rollback_state.h"

#include "guest_journal.h"
#include "lf2_log.h"

#include <algorithm>
#include <cstdlib>

namespace lf2::netplay {
namespace {

void refresh_page(std::uint32_t address, std::uint32_t size, void *context)
{
    static_cast<StateHash *>(context)->refresh(address, size);
}

} // namespace

std::unique_ptr<RollbackState> RollbackState::start()
{
    if (!guest_journal_start([](std::uint32_t address) { return is_media(address) ? 0 : 1; })) {
        return nullptr;
    }
    return std::unique_ptr<RollbackState>(new RollbackState());
}

RollbackState::~RollbackState()
{
    guest_journal_stop();
}

void RollbackState::refresh_open_pages()
{
    guest_journal_for_each_open_page(refresh_page, &hash_);
}

void RollbackState::save(int slot)
{
    refresh_open_pages();
    Slot &saved = slots_.at(static_cast<std::size_t>(slot));
    saved.mark = guest_journal_mark();
    saved.mapping = guest_memory_mapping_state();
    saved.host = HostState::capture();
    saved.valid = true;
    std::uint64_t oldest = saved.mark;
    for (const Slot &each : slots_) {
        if (each.valid) {
            oldest = std::min(oldest, each.mark);
        }
    }
    guest_journal_release(oldest);
}

void RollbackState::load(int slot)
{
    const Slot &saved = slots_.at(static_cast<std::size_t>(slot));
    if (!saved.valid) {
        lf2_log_writef(LF2_LOG_ERROR, "rollback", "slot %d loaded before it was saved", slot);
        std::abort();
    }
    guest_journal_rewind(saved.mark, refresh_page, &hash_);
    guest_memory_mapping_restore(saved.mapping);
    saved.host.restore();
    for (Slot &each : slots_) {
        if (each.mark > saved.mark) {
            each.valid = false;
        }
    }
}

std::uint64_t RollbackState::hash()
{
    refresh_open_pages();
    return hash_.logic();
}

std::vector<RollbackState::PageHash> RollbackState::page_hashes()
{
    refresh_open_pages();
    return hash_.logic_pages();
}

} // namespace lf2::netplay
