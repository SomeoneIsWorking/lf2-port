/* Native frame-data parser for fn_0040ef70.
 *
 * LF2's constructor mixes two very different jobs in one 13 KB x86 function: a small
 * resource/metadata prefix and a token-at-a-time parser for as many as 400 frame records.
 * The latter made 466,000 guest->host fscanf calls during startup. The override keeps the
 * original constructor as a super-call over the prefix, then writes the frame records from
 * the same plaintext with a native tokenizer. Bitmap, sound and weapon-strength setup stay
 * in LF2's code; only its hot text parser is replaced.
 */

#include "environment.h"
#include "lf2_symbols.h"
#include "object_parser.h"

#include "guest.h"
#include "jit_executor.h"
#include "paths.h"
#include "lf2_log.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    FRAME_COUNT = 400,
};

int object_token_next(ObjectTokenStream *stream, char *out, size_t capacity)
{
    while (stream->cursor < stream->end && isspace((unsigned char)*stream->cursor)) ++stream->cursor;
    if (stream->cursor == stream->end) return 0;

    const char *begin = stream->cursor;
    while (stream->cursor < stream->end && !isspace((unsigned char)*stream->cursor)) ++stream->cursor;
    const size_t length = (size_t)(stream->cursor - begin);
    if (!capacity || length >= capacity) return -1;
    memcpy(out, begin, length);
    out[length] = 0;
    return 1;
}

int object_token_int(ObjectTokenStream *stream, int32_t *out)
{
    char token[64];
    if (object_token_next(stream, token, sizeof token) != 1) return 0;
    char *end = NULL;
    errno = 0;
    const long value = strtol(token, &end, 10);
    if (errno || end == token || *end || value < INT32_MIN || value > INT32_MAX) return 0;
    *out = (int32_t)value;
    return 1;
}

static const char *first_frame_token(const char *text, size_t size)
{
    ObjectTokenStream stream = {text, text + size};
    char token[256];
    for (;;) {
        const char *begin = stream.cursor;
        const int result = object_token_next(&stream, token, sizeof token);
        if (result <= 0) return NULL;
        if (strcmp(token, "<frame>") == 0) {
            while (begin < text + size && isspace((unsigned char)*begin)) ++begin;
            return begin;
        }
    }
}

static int write_prefix(const char *text, const char *frames)
{
    FILE *file = fopen(lf2_host_path("data\\temporary.txt"), "wb");
    if (!file) return 0;
    const size_t length = (size_t)(frames - text);
    const int ok = fwrite(text, 1, length, file) == length && fputc('\n', file) != EOF;
    return fclose(file) == 0 && ok;
}

static void call_decrypt(uint32_t path)
{
    PUSH32(path);
    PUSH32(LF2_Object_ParseFrames);
    lf2_jit_call(LF2_Data_DecryptFile);
    R(ESP) += 4;
}

static void call_prefix_super(uint32_t object, uint32_t id, uint32_t type, uint32_t presenter)
{
    PUSH32(presenter);
    PUSH32(LF2_s_TempPath);
    PUSH32(type);
    PUSH32(id);
    R(ECX) = object;
    PUSH32(LF2_Object_ParseFrames + 1);
    lf2_jit_call_original(LF2_Object_ParseFrames);
}

void object_parser_checksum_token(const char *token)
{
    uint32_t checksum = LD32(LF2_g_DataChecksum);
    for (size_t i = 0; token[i]; ++i) checksum += (uint32_t)(int32_t)(int8_t)token[i] * (uint32_t)i;
    ST32(LF2_g_DataChecksum, checksum);
}

static uint32_t checksum_token_value(const char *token)
{
    uint32_t value = 0;
    for (size_t i = 0; token[i]; ++i) value += (uint32_t)(int32_t)(int8_t)token[i] * (uint32_t)i;
    return value;
}

static uint32_t last_token_value(const char *begin, const char *end)
{
    ObjectTokenStream stream = {begin, end};
    char token[256];
    uint32_t value = 0;
    while (object_token_next(&stream, token, sizeof token) == 1) value = checksum_token_value(token);
    return value;
}

/* The original loop checks feof() before fscanf(). At an EOF reached through trailing
 * whitespace, the failed scan leaves its token buffer unchanged and LF2 checksums the final
 * token once more. Our prefix super-call necessarily reaches that same path at the artificial
 * EOF, so replace its repeated prefix token with the full file's repeated final token. */
static void correct_prefix_eof_checksum(const char *text, const char *frames, size_t size)
{
    uint32_t checksum = LD32(LF2_g_DataChecksum);
    checksum -= last_token_value(text, frames);
    if (size && isspace((unsigned char)text[size - 1])) checksum += last_token_value(frames, text + size);
    ST32(LF2_g_DataChecksum, checksum);
}

static void dump_object(uint32_t object)
{
    const char *directory = lf2_environment_get(LF2_ENV_OBJECT_PARSER_DUMP);
    if (!directory || !*directory) return;
    static unsigned ordinal;
    char path[1024];
    snprintf(path, sizeof path, "%s/%03u.bin", directory, ordinal++);
    FILE *file = fopen(path, "wb");
    if (!file) {
        lf2_log_writef(LF2_LOG_INFO, "object-parser", "object parser: cannot write %s\n", path);
        return;
    }
    fwrite(guest_pointer(object, LF2_ObjectData_size), 1, LF2_ObjectData_size, file);
    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        const uint32_t frame = object + i * LF2_Frame_size;
        const uint32_t sound = LD32(frame + OBJECT_FRAME(sound_path));
        if (sound) fwrite(guest_string(sound), 1, strlen(guest_string(sound)) + 1, file);
        const uint32_t itr_count = LD32(frame + OBJECT_FRAME(itr_count));
        if (itr_count)
            fwrite(guest_pointer(LD32(frame + OBJECT_FRAME(itrs)), (size_t)LF2_Itr_size * itr_count), LF2_Itr_size,
                   itr_count, file);
        const uint32_t bdy_count = LD32(frame + OBJECT_FRAME(bdy_count));
        if (bdy_count)
            fwrite(guest_pointer(LD32(frame + OBJECT_FRAME(bdys)), (size_t)LF2_Bdy_size * bdy_count), LF2_Bdy_size,
                   bdy_count, file);
    }
    const uint32_t checksum = LD32(LF2_g_DataChecksum);
    fwrite(&checksum, sizeof checksum, 1, file);
    fclose(file);
}

void fn_0040ef70(void)
{
    const uint32_t entry_esp = R(ESP);
    const uint32_t object = R(ECX);
    const uint32_t id = LD32(entry_esp + 4);
    const uint32_t type = LD32(entry_esp + 8);
    const uint32_t path = LD32(entry_esp + 12);
    const uint32_t presenter = LD32(entry_esp + 16);

    call_decrypt(path);
    size_t size = 0;
    char *text = lf2_read_text(lf2_host_path("data\\temporary.txt"), &size);
    const char *frames = text ? first_frame_token(text, size) : NULL;
    if (!text || !frames || !write_prefix(text, frames)) {
        free(text);
        R(ESP) = entry_esp;
        lf2_jit_call_original(LF2_Object_ParseFrames);
        dump_object(object);
        return;
    }

    call_prefix_super(object, id, type, presenter);
    correct_prefix_eof_checksum(text, frames, size);
    if (!object_parser_load_frames(object, frames, (size_t)((text + size) - frames))) {
        lf2_log_writef(LF2_LOG_INFO, "object-parser", "object parser: malformed frame data in %s\n",
                       guest_string(path));
        abort();
    }
    free(text);
    dump_object(object);
    R(EAX) = object;
    R(ESP) = entry_esp + 20;
}
