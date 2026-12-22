#ifndef LF2_CPU_HOST_PAGES_H
#define LF2_CPU_HOST_PAGES_H

#include <stddef.h>
#include <stdint.h>

/* The host's page-level memory: address space whose untouched pages read as zero, page protection,
 * and the write fault a protected page raises. */

/* One address range that costs no memory until it is touched; NULL when the host refuses it. */
void *host_pages_reserve(uint64_t bytes);
void host_pages_release(void *host, uint64_t bytes);

/* Makes a span of a reservation usable by system calls as well as by plain accesses. */
int host_pages_commit(void *host, uint64_t bytes);

/* 0 when the host's page size is unusable. */
uint32_t host_pages_size(void);

/* Safe inside a write fault; stops the process when the host refuses. */
void host_pages_protect(void *host, uint32_t bytes, int writable);

/* Returns 1 when it made the page at `address` writable, 0 for a fault that is not its own. */
typedef int (*HostWriteFault)(const void *address);
int host_pages_watch_writes(HostWriteFault handler);
void host_pages_unwatch_writes(void);

/* Reports and stops the process; safe inside a write fault. */
_Noreturn void host_pages_fatal(const char *message);

#endif
