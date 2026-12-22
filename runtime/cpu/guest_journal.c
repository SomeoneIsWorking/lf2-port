#include "guest_journal.h"

#include "guest_memory.h"
#include "jit_executor.h"
#include "lf2_log.h"

#include <stdlib.h>

#if defined(__EMSCRIPTEN__) || defined(LF2_TEST_SPARSE_MEMORY)

int guest_journal_start(GuestSpanFilter tracked)
{
    (void)tracked;
    lf2_log_writef(LF2_LOG_WARNING, "guest-journal", "this platform has no guest write journal");
    return 0;
}
void guest_journal_stop(void)
{
}
int guest_journal_active(void)
{
    return 0;
}
uint32_t guest_journal_page_size(void)
{
    return 0;
}
void guest_journal_for_each_open_page(GuestPageVisitor visit, void *context)
{
    (void)visit;
    (void)context;
}
uint64_t guest_journal_mark(void)
{
    abort();
}
void guest_journal_rewind(uint64_t mark, GuestPageVisitor restored, void *context)
{
    (void)mark;
    (void)restored;
    (void)context;
    abort();
}
void guest_journal_release(uint64_t mark)
{
    (void)mark;
}
void guest_journal_note_write(uint32_t address, size_t size)
{
    (void)address;
    (void)size;
}
void guest_journal_track(uint32_t address, uint32_t size)
{
    (void)address;
    (void)size;
}

#else

#include "host_pages.h"

#include <stdatomic.h>
#include <string.h>

#define ADDRESS_SPACE UINT64_C(0x100000000)
/* Pre-images kept at once: the rollback window's writes, VRAM included, with room to spare. */
#define CAPACITY_BYTES (UINT64_C(256) << 20)

enum { PAGE_UNTRACKED = 0, PAGE_CLEAN = 1, PAGE_RECORDING = 2, PAGE_WRITTEN = 3 };

static int active;
static GuestSpanFilter filter;
static uint32_t page_size;
static uint32_t page_shift;
static uint64_t capacity;
static _Atomic uint8_t *page_state;
static uint8_t *images;
static uint32_t *entry_page;
/* Entries [head, tail) hold pre-images; [open, tail) are the open interval's. */
static _Atomic uint64_t tail;
static uint64_t head;
static uint64_t open_from;

static uint8_t *page_host(uint32_t page)
{
    return g_mem + ((uint64_t)page << page_shift);
}

/* Safe inside a write fault, which protects pages too. */
static void protect(uint32_t page, int writable)
{
    host_pages_protect(page_host(page), page_size, writable);
}

/* Keeps a clean page's pre-image and makes it writable. 0 for a page the journal does not track. */
static int record(uint32_t page)
{
    for (;;) {
        uint8_t state = PAGE_CLEAN;
        if (atomic_compare_exchange_strong(&page_state[page], &state, PAGE_RECORDING)) break;
        if (state == PAGE_UNTRACKED) return 0;
        if (state == PAGE_WRITTEN) return 1;
    }
    const uint64_t sequence = atomic_fetch_add(&tail, 1);
    if (sequence - head >= capacity) host_pages_fatal("guest-journal: more pages written than the journal holds\n");
    const uint64_t slot = sequence % capacity;
    memcpy(images + (slot << page_shift), page_host(page), page_size);
    entry_page[slot] = page;
    protect(page, 1);
    atomic_store(&page_state[page], PAGE_WRITTEN);
    return 1;
}

static int on_write_fault(const void *host)
{
    const uintptr_t address = (uintptr_t)host;
    const uintptr_t base = (uintptr_t)g_mem;
    return address >= base && address - base < ADDRESS_SPACE && record((uint32_t)((address - base) >> page_shift));
}

static void track_span(uint32_t address, uint32_t size, const uint8_t *host, void *context)
{
    (void)host;
    (void)context;
    guest_journal_track(address, size);
}

int guest_journal_start(GuestSpanFilter tracked)
{
    if (active) return 1;
    if (!guest_memory_ready() || !g_mem) {
        lf2_log_writef(LF2_LOG_WARNING, "guest-journal", "guest memory is not one contiguous reservation");
        return 0;
    }
    page_size = host_pages_size();
    if (!page_size) {
        lf2_log_writef(LF2_LOG_WARNING, "guest-journal", "unusable host page size");
        return 0;
    }
    page_shift = (uint32_t)__builtin_ctz(page_size);
    capacity = CAPACITY_BYTES >> page_shift;
    if (!page_state) page_state = host_pages_reserve(ADDRESS_SPACE >> page_shift);
    if (!images) images = host_pages_reserve(CAPACITY_BYTES);
    if (!entry_page) entry_page = host_pages_reserve(capacity * sizeof *entry_page);
    if (!page_state || !images || !entry_page) {
        lf2_log_writef(LF2_LOG_WARNING, "guest-journal", "cannot reserve the journal's %llu MB",
                       (unsigned long long)(CAPACITY_BYTES >> 20));
        return 0;
    }
    if (!host_pages_watch_writes(on_write_fault)) {
        lf2_log_writef(LF2_LOG_WARNING, "guest-journal", "cannot install the write fault handler");
        return 0;
    }
    filter = tracked;
    active = 1;
    guest_memory_for_each_span(track_span, NULL);
    lf2_log_writef(LF2_LOG_INFO, "guest-journal", "tracking guest writes in %u-byte pages", page_size);
    return 1;
}

void guest_journal_stop(void)
{
    if (!active) return;
    active = 0;
    for (uint64_t page = 0; page < (ADDRESS_SPACE >> page_shift); page++) {
        if (atomic_load(&page_state[page]) == PAGE_UNTRACKED) continue;
        protect((uint32_t)page, 1);
        atomic_store(&page_state[page], PAGE_UNTRACKED);
    }
    host_pages_unwatch_writes();
    head = open_from = 0;
    atomic_store(&tail, 0);
}

int guest_journal_active(void)
{
    return active;
}

uint32_t guest_journal_page_size(void)
{
    return page_size;
}

void guest_journal_track(uint32_t address, uint32_t size)
{
    if (!active || !size || !filter(address)) return;
    const uint32_t first = address >> page_shift;
    const uint32_t last = (uint32_t)(((uint64_t)address + size - 1) >> page_shift);
    /* A page an earlier span shares is already tracked, and may hold this interval's pre-image. */
    for (uint64_t page = first; page <= last; page++) {
        if (atomic_load(&page_state[page]) != PAGE_UNTRACKED) continue;
        protect((uint32_t)page, 0);
        atomic_store(&page_state[page], PAGE_CLEAN);
    }
}

void guest_journal_note_write(uint32_t address, size_t size)
{
    if (!active || !size) return;
    const uint32_t first = address >> page_shift;
    const uint32_t last = (uint32_t)(((uint64_t)address + size - 1) >> page_shift);
    for (uint64_t page = first; page <= last; page++) record((uint32_t)page);
}

void guest_journal_for_each_open_page(GuestPageVisitor visit, void *context)
{
    const uint64_t end = atomic_load(&tail);
    for (uint64_t sequence = open_from; sequence < end; sequence++)
        visit(entry_page[sequence % capacity] << page_shift, page_size, context);
}

uint64_t guest_journal_mark(void)
{
    const uint64_t end = atomic_load(&tail);
    for (uint64_t sequence = open_from; sequence < end; sequence++) {
        const uint32_t page = entry_page[sequence % capacity];
        protect(page, 0);
        atomic_store(&page_state[page], PAGE_CLEAN);
    }
    open_from = end;
    return end;
}

void guest_journal_rewind(uint64_t mark, GuestPageVisitor restored, void *context)
{
    const uint64_t end = atomic_load(&tail);
    if (mark < head || mark > end) host_pages_fatal("guest-journal: rewind to a mark the journal no longer holds\n");
    for (uint64_t sequence = end; sequence-- > mark;) {
        const uint64_t slot = sequence % capacity;
        const uint32_t page = entry_page[slot];
        if (atomic_load(&page_state[page]) == PAGE_CLEAN) {
            protect(page, 1);
            atomic_store(&page_state[page], PAGE_WRITTEN);
        }
        memcpy(page_host(page), images + (slot << page_shift), page_size);
    }
    for (uint64_t sequence = mark; sequence < end; sequence++) {
        const uint32_t page = entry_page[sequence % capacity];
        if (atomic_load(&page_state[page]) != PAGE_WRITTEN) continue;
        protect(page, 0);
        atomic_store(&page_state[page], PAGE_CLEAN);
        const uint32_t address = page << page_shift;
        lf2_jit_invalidate(address, page_size);
        if (restored) restored(address, page_size, context);
    }
    atomic_store(&tail, mark);
    open_from = mark;
}

void guest_journal_release(uint64_t mark)
{
    if (mark > head && mark <= atomic_load(&tail)) head = mark;
}

#endif
