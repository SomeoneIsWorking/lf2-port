/* DirectShow's guest surface: the music graph's state as a snapshot section. */
#ifndef LF2_WIN32_DSHOW_H
#define LF2_WIN32_DSHOW_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

size_t dshow_state_size(void);
void dshow_state_save(void *out);
void dshow_state_load(const void *in);

#ifdef __cplusplus
}
#endif

#endif
