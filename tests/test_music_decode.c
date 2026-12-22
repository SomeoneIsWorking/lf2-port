/* The linked-in decoder reads the game's kind of music file: a second of a 440 Hz tone, made for this test. */
#include "music_decode.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    enum { RATE = 48000, CHANNELS = 2 };
    if (argc != 2) return 2;
    int16_t *samples = NULL;
    size_t frames = 0;
    char error[256] = "";
    if (!music_decode_file(argv[1], RATE, CHANNELS, &samples, &frames, error, sizeof error)) {
        printf("FAIL %s\n", error);
        return 1;
    }
    /* The codec trims or pads the ends, so the length is near a second and the pitch is what is exact. */
    int rises = 0, peak = 0;
    for (size_t i = 1; i < frames; ++i) {
        const int before = samples[(i - 1) * CHANNELS], now = samples[i * CHANNELS];
        rises += before < 0 && now >= 0;
        if (abs(now) > peak) peak = abs(now);
    }
    free(samples);
    const double pitch = frames ? (double)rises * RATE / (double)frames : 0.0;
    const int right =
        frames > RATE * 9 / 10 && frames < RATE * 11 / 10 && pitch > 438.0 && pitch < 442.0 && peak > 1000;
    printf("%s %zu frames, %.1f Hz, peak %d\n", right ? "ok" : "FAIL", frames, pitch, peak);
    return right ? 0 : 1;
}
