#include "guest_memory.h"
#include "guest_journal.h"
#include "cpu.h"
#include "memory_sparse.h"
#include "jit_executor.h"
#include "lf2_log.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__EMSCRIPTEN__) && !defined(LF2_TEST_SPARSE_MEMORY)
#include "host_pages.h"

#define ADDRESS_SPACE UINT64_C(0x100000000)
#endif

typedef struct GuestAllocation {
    struct GuestAllocation *next;
    uint8_t *host;
    uint32_t address;
    uint32_t size;
} GuestAllocation;

uint8_t *g_mem;
uint32_t guest_code_low, guest_code_high;
static X86pMem memory;
static GuestAllocation *allocations;
static int initialized;
static pthread_mutex_t mapping_lock = PTHREAD_MUTEX_INITIALIZER;

static void memory_failure(const char *operation, uint32_t address, size_t size)
{
    lf2_log_writef(LF2_LOG_ERROR, "guest-memory", "%s: guest=%08x bytes=%zu", operation, address, size);
    abort();
}

static int commit_span(uint32_t address, uint32_t size)
{
#if defined(__EMSCRIPTEN__) || defined(LF2_TEST_SPARSE_MEMORY)
    (void)address;
    (void)size;
    return 0;
#else
    return host_pages_commit(g_mem + address, size);
#endif
}

void guest_memory_init(void)
{
    if (initialized) memory_failure("memory already initialized", 0, 0);
#if defined(__EMSCRIPTEN__) || defined(LF2_TEST_SPARSE_MEMORY)
    memory.sparse = x86p_sparse_create();
    if (!memory.sparse) memory_failure("sparse address map allocation failed", 0, 0);
#else
    g_mem = host_pages_reserve(ADDRESS_SPACE);
    if (!g_mem) memory_failure("contiguous address reservation failed", 0, ADDRESS_SPACE);
    memory.host = g_mem;
    memory.size = UINT32_MAX;
#endif
    initialized = 1;
    if (atexit(guest_memory_shutdown) != 0) memory_failure("cannot register memory teardown", 0, 0);
}

void guest_memory_shutdown(void)
{
    if (!initialized) return;
    guest_journal_stop();
    x86p_sparse_destroy(memory.sparse);
    while (allocations) {
        GuestAllocation *next = allocations->next;
        free(allocations->host);
        free(allocations);
        allocations = next;
    }
#if !defined(__EMSCRIPTEN__) && !defined(LF2_TEST_SPARSE_MEMORY)
    host_pages_release(g_mem, ADDRESS_SPACE);
#endif
    memory = (X86pMem){0};
    g_mem = NULL;
    initialized = 0;
}

void guest_memory_map(uint32_t address, uint32_t size)
{
    if (!initialized || !size || (uint64_t)address + size > UINT64_C(0x100000000))
        memory_failure("invalid allocation span", address, size);
    GuestAllocation *allocation = calloc(1, sizeof *allocation);
    if (!memory.sparse) {
        if (!allocation || !commit_span(address, size)) memory_failure("host allocation failed", address, size);
        *allocation = (GuestAllocation){.next = allocations, .host = NULL, .address = address, .size = size};
        allocations = allocation;
        guest_journal_track(address, size);
        return;
    }
    uint8_t *host = calloc(size, 1);
    if (!allocation || !host) {
        free(allocation);
        free(host);
        memory_failure("host allocation failed", address, size);
    }
    lf2_jit_invalidate(address, size);
    pthread_mutex_lock(&mapping_lock);
    const int mapped = x86p_sparse_map(memory.sparse, address, host, size);
    pthread_mutex_unlock(&mapping_lock);
    if (!mapped) {
        free(allocation);
        free(host);
        memory_failure("overlapping or invalid sparse allocation", address, size);
    }
    *allocation = (GuestAllocation){.next = allocations, .host = host, .address = address, .size = size};
    allocations = allocation;
}

void guest_memory_for_each_span(GuestSpanVisitor visit, void *context)
{
    for (const GuestAllocation *allocation = allocations; allocation; allocation = allocation->next) {
        const uint8_t *host = allocation->host ? allocation->host : g_mem + allocation->address;
        visit(allocation->address, allocation->size, host, context);
    }
}

GuestMappingState guest_memory_mapping_state(void)
{
    return (GuestMappingState){.newest = allocations};
}

void guest_memory_mapping_restore(GuestMappingState state)
{
    if (memory.sparse) memory_failure("mapping restore on sparse memory", 0, 0);
    while (allocations != state.newest) {
        if (!allocations) memory_failure("mapping restore to a span list this one never held", 0, 0);
        GuestAllocation *next = allocations->next;
        free(allocations);
        allocations = next;
    }
}

const X86pMem *guest_memory_view(void)
{
    return &memory;
}

int guest_memory_ready(void)
{
    return initialized;
}

uint8_t *guest_memory_resolve(uint32_t address, size_t size)
{
    uint8_t *host = NULL;
    if (size > UINT32_MAX) return NULL;
    pthread_mutex_lock(&mapping_lock);
    const int resolved = x86p_mem_resolve(&memory, address, size ? (uint32_t)size : 1, &host);
    pthread_mutex_unlock(&mapping_lock);
    return resolved ? host : NULL;
}

uint8_t *guest_memory_require(uint32_t address, size_t size)
{
    uint8_t *host = guest_memory_resolve(address, size);
    if (!host) memory_failure("unmapped native access", address, size);
    return host;
}

const char *guest_string(uint32_t address)
{
    uint8_t *host;
    const uint32_t limit = UINT32_MAX - address;
    pthread_mutex_lock(&mapping_lock);
    const uint32_t available = memory.sparse ? x86p_sparse_span(memory.sparse, address, limit, &host) : limit;
    pthread_mutex_unlock(&mapping_lock);
    if (!memory.sparse) host = g_mem + address;
    if (!available || !memchr(host, 0, available)) memory_failure("unterminated guest string", address, available);
    return (const char *)host;
}

int guest_memory_dump(FILE *file, uint32_t address, uint32_t size)
{
    if (!initialized || (uint64_t)address + size > UINT64_C(0x100000000)) return 0;
    while (size) {
        uint8_t *host = g_mem ? g_mem + address : NULL;
        pthread_mutex_lock(&mapping_lock);
        uint32_t span = memory.sparse ? x86p_sparse_span(memory.sparse, address, size, &host) : size;
        pthread_mutex_unlock(&mapping_lock);
        if (!span || !host || fwrite(host, 1, span, file) != span) return 0;
        address += span;
        size -= span;
    }
    return 1;
}

void guest_memory_mark_code(uint32_t address, uint32_t size)
{
    if (!size || size > UINT32_MAX - address) memory_failure("invalid code span", address, size);
    const uint32_t end = address + size;
    if (guest_code_high == 0 || address < guest_code_low) guest_code_low = address;
    if (end > guest_code_high) guest_code_high = end;
}

void guest_memory_before_write(uint32_t address, size_t size)
{
    if (size > UINT32_MAX || (uint64_t)address + size > UINT64_C(0x100000000))
        memory_failure("invalid write span", address, size);
    guest_journal_note_write(address, size);
    lf2_jit_invalidate(address, (uint32_t)size);
}
