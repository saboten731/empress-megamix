/* Exercise the normal DATA1 completion callback with a 32-bit native entry. */
typedef unsigned int u32;
typedef int s32;
typedef unsigned char u8;
typedef unsigned short u16;
#define ASSET_MEMORY_TEST
#define ASSET_WORKSPACE_ABSOLUTE 0x80000000u
#define ASSET_WORKSPACE_MASK 0x7fffffffu
#define ASSET_WORKSPACE_FLOOR 0x708000u
#define LOOP_PAD() ((void)0)

enum { META = 320, SHEET = 148480, PACKED_META = 72, PACKED_SHEET = 128 };
static u32 storage[(META + SHEET) / sizeof(u32)];
static u32 fixture[64];
static u32 entry[0x228 / sizeof(u32)];
static u32 alloc_bytes, data_offset, calls, registered, bad;

static void *asset_alloc(u32 size)
{
    alloc_bytes = size;
    return size == sizeof(storage) ? storage : 0;
}

static void asset_free(void *ptr)
{
    (void)ptr;
}

static u8 *asset_input(void *request)
{
    return request;
}

static void asset_decode(void *out, const void *in, u32 bytes)
{
    u8 *data = (u8 *)fixture + data_offset;
    u8 *mem = (u8 *)storage;
    if (calls == 0 && in == data && out == mem && bytes == META) {
        mem[0] = data[0];
    } else if (calls == 1 && in == data + PACKED_META && out == mem + META &&
               bytes == SHEET && registered == 1) {
        mem[META] = data[PACKED_META];
    } else {
        bad = 1;
    }
    ++calls;
}

static void asset_register(u32 *slot)
{
    if (slot != entry || slot[0] != (u32)storage || calls != 1 || ((u8 *)storage)[0] != 0xa5)
        bad = 1;
    ++registered;
}

extern s32 asset_song(void), song_catalog_row(s32);
extern void asset_native_workspace(s32), asset_native_trim(u32);
#include "../tools/offdisc/asset_memory.c"

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

static int load(u32 prefix, u32 fid)
{
    for (u32 i = 0; i < sizeof(fixture) / sizeof(fixture[0]); ++i) fixture[i] = 0;
    for (u32 i = 0; i < sizeof(entry) / sizeof(entry[0]); ++i) entry[i] = 0;
    alloc_bytes = calls = registered = bad = 0;
    data_offset = prefix + 16;
    fixture[0] = 0x10000 | data_offset; /* one sheet, two chunk pairs */
    u32 *pairs = fixture + prefix / sizeof(u32);
    pairs[0] = META;
    pairs[1] = PACKED_META;
    pairs[2] = SHEET;
    pairs[3] = PACKED_SHEET;
    ((u8 *)fixture)[data_offset] = 0xa5;
    ((u8 *)fixture)[data_offset + PACKED_META] = 0x5a;
    entry[0x84] = fid;

    u32 failures = asset_memory.failures;
    asset_unpack(fixture, entry);
    CHECK(asset_memory.failures == failures);
    CHECK(alloc_bytes == sizeof(storage) && !bad && calls == 2 && registered == 1);
    CHECK(entry[5] == (u32)storage + META + 0x400);
    CHECK(entry[6] == (u32)storage + META && entry[7] == entry[6]);
    CHECK(((u8 *)storage)[META] == 0x5a && entry[0x84] == fid);
    return 0;
}

void _start(void)
{
    int result = load(8, 9);                    /* retail padded header */
    if (!result) result = load(8, 0x8123);      /* imported padded header */
    if (!result) result = load(4, 0x8123);      /* generated compact header */
    __asm__ volatile("int $0x80"::"a"(1),"b"(result));
    __builtin_unreachable();
}
