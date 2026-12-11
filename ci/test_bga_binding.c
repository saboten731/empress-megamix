#include <assert.h>
#include <stdint.h>

typedef int32_t s32;
typedef uint32_t u32;
typedef uint8_t u8;

#define FIRST 104
#define E16_RESOURCE_SONGS FIRST
#define NOSLOT UINT16_MAX
#define LOOP_PAD() ((void)0)

static struct {
    u32 n_new;
    uint16_t slot_of[256];
} sdb;

#include "../tools/offdisc/song_reference.c"

static void check_binding(s32 *object, s32 song, s32 expected, s32 layout)
{
    asset_bga_bind(object, song, layout);
    assert(object[1] == expected);
    assert(object[15] == layout);
    assert(object[0] == 1234 && object[2] == 5678);
    assert((object[1] < 0) == (expected < 0));
}

int main(void)
{
    s32 object[16] = {1234, -1, 5678};
    sdb.n_new = 3;
    for (u32 i = 0; i < 256; ++i) sdb.slot_of[i] = NOSLOT;
    sdb.slot_of[104] = 0;
    sdb.slot_of[128] = 1;

    check_binding(object, 73, 73, 0);
    check_binding(object, 104, 104, 1);
    check_binding(object, 104, 104, 1);
    check_binding(object, -128, 128, 2);
    assert(song_catalog_row(object[1]) == FIRST + 1);

    /* Rebind the original asset row after playing another song. The BGA
     * callbacks must see a valid ID and resolve the same catalog record. */
    sdb.slot_of[104] = NOSLOT;
    sdb.slot_of[254] = 0;
    check_binding(object, -2, 254, 3);
    assert(song_catalog_row(object[1]) == FIRST);
    check_binding(object, 254, 254, 3);

    check_binding(object, -1, -1, 0);
    check_binding(object, -127, -127, 0);
    sdb.slot_of[129] = sdb.n_new;
    check_binding(object, -127, -127, 0);
    check_binding(object, -129, -129, 0);
}
