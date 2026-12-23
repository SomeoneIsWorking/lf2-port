#include "object_parser.h"
#include "lf2_symbols.h"

#include "guest.h"
#include "jit_executor.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    FRAME_COUNT = 400,
};

typedef struct {
    const char *name;
    uint16_t offset;
} Field;

static const Field FRAME_FIELDS[] = {
    {"pic:", OBJECT_FRAME(pic)},         {"state:", OBJECT_FRAME(state)},     {"wait:", OBJECT_FRAME(wait)},
    {"next:", OBJECT_FRAME(next)},       {"dvx:", OBJECT_FRAME(dvx)},         {"dvy:", OBJECT_FRAME(dvy)},
    {"dvz:", OBJECT_FRAME(dvz)},         {"hit_a:", OBJECT_FRAME(hit_a)},     {"hit_d:", OBJECT_FRAME(hit_d)},
    {"hit_j:", OBJECT_FRAME(hit_j)},     {"hit_Fa:", OBJECT_FRAME(hit_Fa)},   {"hit_Ua:", OBJECT_FRAME(hit_Ua)},
    {"hit_Da:", OBJECT_FRAME(hit_Da)},   {"hit_Fj:", OBJECT_FRAME(hit_Fj)},   {"hit_Uj:", OBJECT_FRAME(hit_Uj)},
    {"hit_Dj:", OBJECT_FRAME(hit_Dj)},   {"hit_ja:", OBJECT_FRAME(hit_ja)},   {"mp:", OBJECT_FRAME(mp)},
    {"centerx:", OBJECT_FRAME(centerx)}, {"centery:", OBJECT_FRAME(centery)},
};

static const Field OPOINT_FIELDS[] = {
    {"kind:", OBJECT_FRAME(opoint_kind)}, {"x:", OBJECT_FRAME(opoint_x)},
    {"y:", OBJECT_FRAME(opoint_y)},       {"action:", OBJECT_FRAME(opoint_action)},
    {"dvx:", OBJECT_FRAME(opoint_dvx)},   {"dvy:", OBJECT_FRAME(opoint_dvy)},
    {"oid:", OBJECT_FRAME(opoint_oid)},   {"facing:", OBJECT_FRAME(opoint_facing)},
};

static const Field BPOINT_FIELDS[] = {{"x:", OBJECT_FRAME(bpoint_x)}, {"y:", OBJECT_FRAME(bpoint_y)}};

static const Field CPOINT_FIELDS[] = {
    {"kind:", OBJECT_FRAME(cpoint_kind)},
    {"x:", OBJECT_FRAME(cpoint_x)},
    {"y:", OBJECT_FRAME(cpoint_y)},
    {"injury:", OBJECT_FRAME(cpoint_injury)},
    {"cover:", OBJECT_FRAME(cpoint_cover)},
    {"vaction:", OBJECT_FRAME(cpoint_vaction)},
    {"aaction:", OBJECT_FRAME(cpoint_aaction)},
    {"jaction:", OBJECT_FRAME(cpoint_jaction)},
    {"daction:", OBJECT_FRAME(cpoint_daction)},
    {"throwvx:", OBJECT_FRAME(cpoint_throwvx)},
    {"throwvy:", OBJECT_FRAME(cpoint_throwvy)},
    {"hurtable:", OBJECT_FRAME(cpoint_hurtable)},
    {"decrease:", OBJECT_FRAME(cpoint_decrease)},
    {"dircontrol:", OBJECT_FRAME(cpoint_dircontrol)},
    {"taction:", OBJECT_FRAME(cpoint_taction)},
    {"throwinjury:", OBJECT_FRAME(cpoint_throwinjury)},
    {"throwvz:", OBJECT_FRAME(cpoint_throwvz)},
    {"fronthurtact:", OBJECT_FRAME(cpoint_injury)},
    {"backhurtact:", OBJECT_FRAME(cpoint_cover)},
};

static const Field WPOINT_FIELDS[] = {
    {"kind:", OBJECT_FRAME(wpoint_kind)},
    {"x:", OBJECT_FRAME(wpoint_x)},
    {"y:", OBJECT_FRAME(wpoint_y)},
    {"weaponact:", OBJECT_FRAME(wpoint_weaponact)},
    {"attacking:", OBJECT_FRAME(wpoint_attacking)},
    {"cover:", OBJECT_FRAME(wpoint_cover)},
    {"dvx:", OBJECT_FRAME(wpoint_dvx)},
    {"dvy:", OBJECT_FRAME(wpoint_dvy)},
    {"dvz:", OBJECT_FRAME(wpoint_dvz)},
};

static const Field ITR_FIELDS[] = {
    {"kind:", LF2_Itr_kind},
    {"x:", LF2_Itr_x},
    {"y:", LF2_Itr_y},
    {"w:", LF2_Itr_w},
    {"h:", LF2_Itr_h},
    {"dvx:", LF2_Itr_dvx},
    {"dvy:", LF2_Itr_dvy},
    {"fall:", LF2_Itr_fall},
    {"arest:", LF2_Itr_arest},
    {"vrest:", LF2_Itr_vrest},
    {"respond:", LF2_Itr_respond},
    {"effect:", LF2_Itr_effect},
    {"pickingact:", LF2_Itr_catchingact},
    {"pickedact:", LF2_Itr_pickedact},
    {"bdefend:", LF2_Itr_bdefend},
    {"injury:", LF2_Itr_injury},
    {"zwidth:", LF2_Itr_zwidth},
};

static const Field BDY_FIELDS[] = {
    {"kind:", LF2_Bdy_kind}, {"x:", LF2_Bdy_x}, {"y:", LF2_Bdy_y}, {"w:", LF2_Bdy_w}, {"h:", LF2_Bdy_h},
};

static uint32_t guest_allocate(uint32_t size)
{
    PUSH32(size);
    PUSH32(LF2_Object_ParseFrames + 2);
    lf2_jit_call(LF2_Heap_Alloc);
    R(ESP) += 4;
    return R(EAX);
}

static int copy_token(ObjectTokenStream *stream, uint32_t destination, size_t capacity)
{
    char token[512];
    if (object_token_next(stream, token, sizeof token) != 1) return 0;
    const size_t length = strlen(token);
    if (length >= capacity) return 0;
    memcpy(guest_write_pointer(destination, length + 1), token, length + 1);
    return 1;
}

static int write_int(ObjectTokenStream *stream, uint32_t destination)
{
    int32_t value;
    if (!object_token_int(stream, &value)) return 0;
    ST32(destination, (uint32_t)value);
    return 1;
}

static int mapped_int(ObjectTokenStream *stream, const char *key, uint32_t base, const Field *fields, size_t count)
{
    for (size_t i = 0; i < count; ++i)
        if (strcmp(key, fields[i].name) == 0) return write_int(stream, base + fields[i].offset) ? 1 : -1;
    return 0;
}

static int parse_fixed_block(ObjectTokenStream *stream, uint32_t frame, const char *end, const Field *fields,
                             size_t count)
{
    char key[128];
    while (object_token_next(stream, key, sizeof key) == 1) {
        if (strcmp(key, end) == 0) return 1;
        if (mapped_int(stream, key, frame, fields, count) < 0) return 0;
    }
    return 0;
}

static int parse_itr(ObjectTokenStream *stream, uint32_t frame)
{
    const uint32_t count = LD32(frame + OBJECT_FRAME(itr_count)) + 1;
    ST32(frame + OBJECT_FRAME(itr_count), count);
    if (count == 1) ST32(frame + OBJECT_FRAME(itrs), guest_allocate(5 * LF2_Itr_size));
    const uint32_t record = LD32(frame + OBJECT_FRAME(itrs)) + (count - 1) * LF2_Itr_size;
    memset(guest_write_pointer(record, LF2_Itr_size), 0, LF2_Itr_size);

    char key[128];
    while (object_token_next(stream, key, sizeof key) == 1) {
        if (strcmp(key, "itr_end:") == 0) return 1;
        if (strcmp(key, "catchingact:") == 0 || strcmp(key, "caughtact:") == 0) {
            const uint32_t offset = strcmp(key, "catchingact:") == 0 ? LF2_Itr_catchingact : LF2_Itr_caughtact;
            if (!write_int(stream, record + offset) || !write_int(stream, record + offset + 4)) return 0;
            continue;
        }
        if (mapped_int(stream, key, record, ITR_FIELDS, sizeof ITR_FIELDS / sizeof ITR_FIELDS[0]) < 0) return 0;
    }
    return 0;
}

static int parse_bdy(ObjectTokenStream *stream, uint32_t frame)
{
    const uint32_t count = LD32(frame + OBJECT_FRAME(bdy_count)) + 1;
    ST32(frame + OBJECT_FRAME(bdy_count), count);
    if (count == 1) ST32(frame + OBJECT_FRAME(bdys), guest_allocate(5 * LF2_Bdy_size));
    const uint32_t record = LD32(frame + OBJECT_FRAME(bdys)) + (count - 1) * LF2_Bdy_size;
    memset(guest_write_pointer(record, LF2_Bdy_size), 0, LF2_Bdy_size);
    return parse_fixed_block(stream, record, "bdy_end:", BDY_FIELDS, sizeof BDY_FIELDS / sizeof BDY_FIELDS[0]);
}

static void load_sound(const char *path, uint32_t frame)
{
    const size_t length = strlen(path);
    const uint32_t copy = guest_allocate((uint32_t)length + 1);
    memcpy(guest_write_pointer(copy, length + 1), path, length + 1);
    ST32(frame + OBJECT_FRAME(sound_path), copy);

    uint32_t index = 0;
    const uint32_t count = LD32(LF2_g_SoundCount);
    while (index < count && strcmp(guest_string(LF2_g_SoundNames + index * LF2_SoundPath_size), path) != 0) ++index;
    ST32(frame + OBJECT_FRAME(sound_index), index);
    if (index < count) return;

    if (LD32(LF2_g_SoundEnabled)) {
        PUSH32(copy);
        R(ECX) = LF2_g_SoundObjects + index * 4;
        PUSH32(LF2_Object_ParseFrames + 3);
        lf2_jit_call(LF2_Sound_Load);
        const uint32_t sound = LD32(LF2_g_SoundObjects + index * 4);
        const uint32_t method = LD32(LD32(sound) + 60);
        PUSH32(0xffffd8f0u);
        PUSH32(sound);
        PUSH32(LF2_Object_ParseFrames + 4);
        dispatch(method);
    }
    memcpy(guest_write_pointer(LF2_g_SoundNames + index * LF2_SoundPath_size, length + 1), path, length + 1);
    ST32(LF2_g_SoundCount, index + 1);
}

static int parse_sound(ObjectTokenStream *stream, uint32_t frame)
{
    char path[300];
    if (object_token_next(stream, path, sizeof path) != 1 || strlen(path) >= LF2_SoundPath_size) return 0;
    load_sound(path, frame);
    return 1;
}

static void finish_bounds(uint32_t frame, uint32_t count_offset, uint32_t pointer_offset, uint32_t stride,
                          uint32_t bounds)
{
    const uint32_t count = LD32(frame + count_offset);
    if (!count) return;
    /* An itr and a bdy start with the same rectangle. */
    const uint32_t records = LD32(frame + pointer_offset);
    int32_t left = (int32_t)LD32(records + LF2_Bdy_x);
    int32_t top = (int32_t)LD32(records + LF2_Bdy_y);
    int32_t right = left + (int32_t)LD32(records + LF2_Bdy_w);
    int32_t bottom = top + (int32_t)LD32(records + LF2_Bdy_h);
    for (uint32_t i = 1; i < count; ++i) {
        const uint32_t record = records + i * stride;
        const int32_t x = (int32_t)LD32(record + LF2_Bdy_x);
        const int32_t y = (int32_t)LD32(record + LF2_Bdy_y);
        const int32_t x2 = x + (int32_t)LD32(record + LF2_Bdy_w);
        const int32_t y2 = y + (int32_t)LD32(record + LF2_Bdy_h);
        if (x < left) left = x;
        if (y < top) top = y;
        if (x2 > right) right = x2;
        if (y2 > bottom) bottom = y2;
    }
    ST32(frame + bounds, (uint32_t)left);
    ST32(frame + bounds + 4, (uint32_t)top);
    ST32(frame + bounds + 8, (uint32_t)(right - left));
    ST32(frame + bounds + 12, (uint32_t)(bottom - top));
}

static int parse_frame(ObjectTokenStream *stream, uint32_t object)
{
    int32_t id;
    if (!object_token_int(stream, &id) || id < 0 || id >= FRAME_COUNT) return 0;
    const uint32_t frame = object + (uint32_t)id * LF2_Frame_size;
    if (!copy_token(stream, frame + OBJECT_FRAME(name), LF2_Frame_name_size)) return 0;
    ST32(frame + OBJECT_FRAME(itr_count), 0);
    ST32(frame + OBJECT_FRAME(bdy_count), 0);
    ST8(frame + OBJECT_FRAME(active), 1);

    char key[128];
    while (object_token_next(stream, key, sizeof key) == 1) {
        if (strcmp(key, "<frame_end>") == 0) {
            finish_bounds(frame, OBJECT_FRAME(itr_count), OBJECT_FRAME(itrs), LF2_Itr_size, OBJECT_FRAME(itr_bounds));
            finish_bounds(frame, OBJECT_FRAME(bdy_count), OBJECT_FRAME(bdys), LF2_Bdy_size, OBJECT_FRAME(bdy_bounds));
            return 1;
        }
        const int mapped = mapped_int(stream, key, object + (uint32_t)id * LF2_Frame_size, FRAME_FIELDS,
                                      sizeof FRAME_FIELDS / sizeof FRAME_FIELDS[0]);
        if (mapped < 0) return 0;
        if (mapped > 0) continue;
        if (strcmp(key, "sound:") == 0) {
            if (!parse_sound(stream, frame)) return 0;
        } else if (strcmp(key, "opoint:") == 0) {
            if (!parse_fixed_block(stream, frame, "opoint_end:", OPOINT_FIELDS,
                                   sizeof OPOINT_FIELDS / sizeof OPOINT_FIELDS[0]))
                return 0;
        } else if (strcmp(key, "bpoint:") == 0) {
            if (!parse_fixed_block(stream, frame, "bpoint_end:", BPOINT_FIELDS,
                                   sizeof BPOINT_FIELDS / sizeof BPOINT_FIELDS[0]))
                return 0;
        } else if (strcmp(key, "cpoint:") == 0) {
            if (!parse_fixed_block(stream, frame, "cpoint_end:", CPOINT_FIELDS,
                                   sizeof CPOINT_FIELDS / sizeof CPOINT_FIELDS[0]))
                return 0;
        } else if (strcmp(key, "wpoint:") == 0) {
            if (!parse_fixed_block(stream, frame, "wpoint_end:", WPOINT_FIELDS,
                                   sizeof WPOINT_FIELDS / sizeof WPOINT_FIELDS[0]))
                return 0;
        } else if (strcmp(key, "itr:") == 0) {
            if (!parse_itr(stream, frame)) return 0;
        } else if (strcmp(key, "bdy:") == 0) {
            if (!parse_bdy(stream, frame)) return 0;
        }
    }
    return 0;
}

int object_parser_load_frames(uint32_t object, const char *text, size_t size)
{
    ObjectTokenStream stream = {text, text + size};
    char token[128];
    while (object_token_next(&stream, token, sizeof token) == 1) {
        object_parser_checksum_token(token);
        if (strcmp(token, "<frame>") == 0 && !parse_frame(&stream, object)) return 0;
    }
    return 1;
}
