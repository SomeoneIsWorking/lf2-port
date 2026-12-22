#include "host_pages.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

_Noreturn void host_pages_fatal(const char *message)
{
    const long long ignored = (long long)write(STDERR_FILENO, message, (unsigned)strlen(message));
    (void)ignored;
    abort();
}

static _Noreturn void protection_refused(unsigned long error)
{
    char message[] = "host-pages: page protection failed, error 00000\n";
    for (size_t digit = sizeof message - 3; error && message[digit] == '0'; --digit, error /= 10)
        message[digit] = (char)('0' + error % 10);
    host_pages_fatal(message);
}

#ifdef _WIN32

#include <windows.h>

#include <stdatomic.h>

/* Windows charges committed memory at once, so a reservation is committed page by page as it is used. */
enum { RESERVATIONS = 8 };

typedef struct Reservation {
    _Atomic uintptr_t base;
    uint64_t bytes;
} Reservation;

static Reservation reservations[RESERVATIONS];
static void *first_use_handler;
static void *write_handler;
static HostWriteFault watcher;

static int reserved(uintptr_t address)
{
    for (int i = 0; i < RESERVATIONS; ++i) {
        const uintptr_t base = atomic_load(&reservations[i].base);
        if (base && address >= base && address - base < reservations[i].bytes) return 1;
    }
    return 0;
}

/* Only pages not committed yet: committing one again would also reset its protection. */
static int commit(uintptr_t address, uint64_t bytes)
{
    const uintptr_t end = address + bytes;
    while (address < end) {
        MEMORY_BASIC_INFORMATION region;
        if (!VirtualQuery((const void *)address, &region, sizeof region)) return 0;
        const uintptr_t region_end = (uintptr_t)region.BaseAddress + region.RegionSize;
        const uintptr_t stop = region_end < end ? region_end : end;
        if (region.State == MEM_RESERVE && !VirtualAlloc((void *)address, stop - address, MEM_COMMIT, PAGE_READWRITE))
            return 0;
        address = stop;
    }
    return 1;
}

static LONG CALLBACK on_first_use(EXCEPTION_POINTERS *exception)
{
    const EXCEPTION_RECORD *record = exception->ExceptionRecord;
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t address = record->ExceptionInformation[1];
    MEMORY_BASIC_INFORMATION region;
    if (!reserved(address) || !VirtualQuery((const void *)address, &region, sizeof region) ||
        region.State != MEM_RESERVE)
        return EXCEPTION_CONTINUE_SEARCH;
    return commit(address, 1) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}

static LONG CALLBACK on_write(EXCEPTION_POINTERS *exception)
{
    const EXCEPTION_RECORD *record = exception->ExceptionRecord;
    enum { WRITE_ACCESS = 1 };
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || record->ExceptionInformation[0] != WRITE_ACCESS)
        return EXCEPTION_CONTINUE_SEARCH;
    return watcher((const void *)record->ExceptionInformation[1]) ? EXCEPTION_CONTINUE_EXECUTION
                                                                  : EXCEPTION_CONTINUE_SEARCH;
}

void *host_pages_reserve(uint64_t bytes)
{
    if (!first_use_handler) first_use_handler = AddVectoredExceptionHandler(0, on_first_use);
    if (!first_use_handler) return NULL;
    for (int i = 0; i < RESERVATIONS; ++i) {
        if (atomic_load(&reservations[i].base)) continue;
        void *host = VirtualAlloc(NULL, bytes, MEM_RESERVE, PAGE_READWRITE);
        if (!host) return NULL;
        reservations[i].bytes = bytes;
        atomic_store(&reservations[i].base, (uintptr_t)host);
        return host;
    }
    return NULL;
}

void host_pages_release(void *host, uint64_t bytes)
{
    (void)bytes;
    for (int i = 0; i < RESERVATIONS; ++i)
        if (atomic_load(&reservations[i].base) == (uintptr_t)host) atomic_store(&reservations[i].base, 0);
    if (!VirtualFree(host, 0, MEM_RELEASE)) host_pages_fatal("host-pages: address release failed\n");
}

int host_pages_commit(void *host, uint64_t bytes)
{
    return commit((uintptr_t)host, bytes);
}

uint32_t host_pages_size(void)
{
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    return system.dwPageSize;
}

void host_pages_protect(void *host, uint32_t bytes, int writable)
{
    DWORD previous;
    if (!VirtualProtect(host, bytes, writable ? PAGE_READWRITE : PAGE_READONLY, &previous))
        protection_refused(GetLastError());
}

int host_pages_watch_writes(HostWriteFault handler)
{
    watcher = handler;
    write_handler = AddVectoredExceptionHandler(1, on_write);
    return write_handler != NULL;
}

void host_pages_unwatch_writes(void)
{
    RemoveVectoredExceptionHandler(write_handler);
    write_handler = NULL;
}

#else

#include <errno.h>
#include <signal.h>
#include <sys/mman.h>

#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif

static HostWriteFault watcher;
static struct sigaction previous_segv;
static struct sigaction previous_bus;

void *host_pages_reserve(uint64_t bytes)
{
    void *host = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return host == MAP_FAILED ? NULL : host;
}

void host_pages_release(void *host, uint64_t bytes)
{
    if (munmap(host, bytes) != 0) host_pages_fatal("host-pages: address release failed\n");
}

int host_pages_commit(void *host, uint64_t bytes)
{
    (void)host;
    (void)bytes;
    return 1;
}

uint32_t host_pages_size(void)
{
    const long size = sysconf(_SC_PAGESIZE);
    return size > 0 && (size & (size - 1)) == 0 ? (uint32_t)size : 0;
}

void host_pages_protect(void *host, uint32_t bytes, int writable)
{
    if (mprotect(host, bytes, writable ? PROT_READ | PROT_WRITE : PROT_READ) != 0)
        protection_refused((unsigned long)errno);
}

static void chain(const struct sigaction *previous, int signal, siginfo_t *info, void *context)
{
    if (previous->sa_flags & SA_SIGINFO) {
        previous->sa_sigaction(signal, info, context);
        return;
    }
    if (previous->sa_handler == SIG_IGN || previous->sa_handler == SIG_DFL) {
        /* The faulting write runs again under the default action and is reported as itself. */
        sigaction(signal, previous, NULL);
        return;
    }
    previous->sa_handler(signal);
}

static void on_fault(int signal, siginfo_t *info, void *context)
{
    if (watcher(info->si_addr)) return;
    chain(signal == SIGBUS ? &previous_bus : &previous_segv, signal, info, context);
}

int host_pages_watch_writes(HostWriteFault handler)
{
    watcher = handler;
    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_sigaction = on_fault;
    action.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&action.sa_mask);
    return sigaction(SIGSEGV, &action, &previous_segv) == 0 && sigaction(SIGBUS, &action, &previous_bus) == 0;
}

void host_pages_unwatch_writes(void)
{
    sigaction(SIGSEGV, &previous_segv, NULL);
    sigaction(SIGBUS, &previous_bus, NULL);
}

#endif
