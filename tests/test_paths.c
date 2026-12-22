/* What the guest may open: its own folder only, and only its own few files for writing. */
#include "paths.h"

#include "guest.h"

#include <stdio.h>
#include <string.h>

Cpu cpu;

const char *guest_string(uint32_t address)
{
    (void)address;
    return "";
}

static int failures;

static void expect(const char *what, const char *guest, const char *host, const char *wanted)
{
    if (strcmp(host, wanted) == 0) return;
    printf("FAIL %s %s: \"%s\", not \"%s\"\n", what, guest, host, wanted);
    ++failures;
}

int main(void)
{
    static const char *const OUTSIDE[] = {
        "",
        "/etc/passwd",
        "\\windows\\win.ini",
        "C:\\autoexec.bat",
        "c:boot.ini",
        "..",
        "..\\secret.txt",
        "data\\..\\..\\x",
        "data\\..",
        "data\\.. \\..\\x",
        ". .\\x",
        "http://example.com/a.wma",
        "../x.txt",
        "data/../../x.txt",
        "\\\\server\\share",
        "data\\control.txt:ads",
    };
    for (size_t i = 0; i < sizeof OUTSIDE / sizeof OUTSIDE[0]; ++i) {
        expect("read", OUTSIDE[i], lf2_host_path(OUTSIDE[i]), "");
        expect("write", OUTSIDE[i], lf2_host_write_path(OUTSIDE[i]), "");
    }
    char longer[2048];
    memset(longer, 'a', sizeof longer - 1);
    longer[sizeof longer - 1] = 0;
    expect("read", "a path past the buffer", lf2_host_path(longer), "");

    static const char *const INSIDE[] = {"data\\nowhere.dat", "bgm\\main..wma", "..name.txt", "sprite\\sys\\none.bmp"};
    static const char *const RESOLVED[] = {"data/nowhere.dat", "bgm/main..wma", "..name.txt", "sprite/sys/none.bmp"};
    for (size_t i = 0; i < sizeof INSIDE / sizeof INSIDE[0]; ++i)
        expect("read", INSIDE[i], lf2_host_path(INSIDE[i]), RESOLVED[i]);

    static const char *const REFUSED[] = {
        "lf2.exe", "data\\davis.dat", "recording\\a.exe", "recording\\sub\\a.lfr", "recording\\.lfr", "autorun.inf"};
    for (size_t i = 0; i < sizeof REFUSED / sizeof REFUSED[0]; ++i)
        expect("write", REFUSED[i], lf2_host_write_path(REFUSED[i]), "");
    expect("write", "control.txt", lf2_host_write_path("Data\\Control.txt"), "Data/Control.txt");
    expect("write", "a recording", lf2_host_write_path("recording\\match.LFR"), "recording/match.LFR");
    expect("write", "the scratch file", lf2_host_write_path("data\\temporary.txt"), "data/temporary.txt");

    lf2_paths_hold_writes(1);
    expect("write in a session", "control.txt", lf2_host_write_path("data\\control.txt"), "");
    expect("write in a session", "a recording", lf2_host_write_path("recording\\match.lfr"), "");
    expect("write in a session", "the scratch file", lf2_host_write_path("data\\temporary.txt"), "data/temporary.txt");
    lf2_paths_hold_writes(0);
    expect("write after it", "control.txt", lf2_host_write_path("data\\control.txt"), "data/control.txt");

    if (failures) return 1;
    puts("PASS: the game reads only in its folder and writes only its own files");
    return 0;
}
