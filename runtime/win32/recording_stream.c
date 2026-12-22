/* The C++ output stream LF2 saves a finished recording with (0x0043dd60): opened, written twice, closed
 * and destroyed inside one call, so one host file is enough. The stream object itself is the guest's
 * stack space, which nothing here reads or writes. */
#include "guest.h"
#include "lf2_log.h"
#include "paths.h"

#include <stdio.h>
#include <string.h>

#define ARG(n) LD32(R(ESP) + 4 + 4 * (n))

typedef void (*Handler)(void);

static FILE *recording;

/* A member function: its object is in ECX, and it takes its own arguments off the stack. */
static void ret_member(unsigned arguments, uint32_t value)
{
    R(EAX) = value;
    R(ESP) += 4 + 4u * arguments;
}

static void close_recording(void)
{
    if (recording && fclose(recording) != 0)
        lf2_log_writef(LF2_LOG_ERROR, "recording", "the recording could not be finished");
    recording = NULL;
}

/* (path, mode, protection, most derived): the one caller asks for binary output. */
static void h_construct(void)
{
    close_recording();
    const char *path = lf2_host_write_path(guest_string(ARG(0)));
    recording = path[0] ? fopen(path, "wb") : NULL;
    if (!recording) lf2_log_writef(LF2_LOG_ERROR, "recording", "the recording could not be saved");
    ret_member(4, R(ECX));
}

static void h_write(void)
{
    const uint32_t size = ARG(1);
    if (recording && size && fwrite(guest_pointer(ARG(0), size), 1, size, recording) != size)
        lf2_log_writef(LF2_LOG_ERROR, "recording", "the recording could not be written whole");
    ret_member(2, R(ECX));
}

static void h_close(void)
{
    close_recording();
    ret_member(0, 0);
}

Handler recording_stream_lookup(const char *dll, const char *name)
{
    static const struct {
        const char *name;
        Handler fn;
    } T[] = {
        {"??0?$basic_ofstream@DU?$char_traits@D@std@@@std@@QAE@PBDHH@Z", h_construct},
        {"?write@?$basic_ostream@DU?$char_traits@D@std@@@std@@QAEAAV12@PBDH@Z", h_write},
        {"?close@?$basic_ofstream@DU?$char_traits@D@std@@@std@@QAEXXZ", h_close},
        {"??_D?$basic_ofstream@DU?$char_traits@D@std@@@std@@QAEXXZ", h_close},
    };
    if (strcmp(dll, "MSVCP80.dll") != 0) return NULL;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
        if (strcmp(T[i].name, name) == 0) return T[i].fn;
    return NULL;
}
