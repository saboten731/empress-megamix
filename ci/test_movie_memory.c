/* Freestanding i386 fixture for the 32-bit asset_memory ABI.
 * Build on Linux with gcc -m32 -Os -ffreestanding -fno-pie -no-pie
 * -nostdlib -static -ffunction-sections -Wl,--gc-sections ci/test_movie_memory.c
 * External allocation identities below are tokens and are never dereferenced. */
typedef unsigned int u32;
typedef int s32;
typedef unsigned char u8;
typedef unsigned short u16;
#define ASSET_MEMORY_TEST
#define ASSET_FRAME_ORDER
#define ASSET_SPLIT_TEXTURE
#define ASSET_WORKSPACE_ABSOLUTE 0x80000000u
#define ASSET_WORKSPACE_MASK 0x7fffffffu
#define ASSET_WORKSPACE_FLOOR 0x708000u
#define LOOP_PAD() ((void)0)
static u32 geometry, available, maximum, heap_live, back_live, serial, error;
static void *asset_alloc(u32 n) {
    if (n > maximum || n > available) return 0;
    available -= n;
    heap_live++;
    return (void *)(0x1000000 + (++serial * 128));
}
static void asset_free(void *p) {
    if (!heap_live || (u32)p <= 0x1000000) error = 1;
    else heap_live--;
}
static void *asset_frame_back_alloc(u32 n) {
    (void)n;
    back_live++;
    return (void *)(0x1800000 + (++serial * 128));
}
static void asset_frame_back_free(void *p) {
    if (!back_live || (u32)p < 0x1800000) error = 1;
    else back_live--;
}
static void asset_dimensions(u32 *w,u32 *h) { *w = *h = geometry; }
static void asset_heap_sample(u32 *total,u32 *gap) { *total = available; *gap = maximum; }
/* The release TU also contains the BGA loader. Its unused functions are
 * discarded by the linker. */
extern s32 asset_song(void), song_catalog_row(s32);
extern void asset_native_workspace(s32), asset_native_trim(u32);
extern u8 *asset_input(void *);
extern void asset_decode(void *,const void *,u32),asset_register(u32 *);
#include "../tools/offdisc/asset_memory.c"

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
static void limits(u32 wh,u32 total,u32 gap,int tail) {
    geometry = wh; available = total; maximum = gap;
    asset_memory.movie_work = tail ? (void *)0x902a80 : 0;
    asset_memory.movie_capacity = tail ? 269440 : 0;
}
static int play(u32 expected_input,u32 expected_bytes) {
    u32 ring[4], pixels = geometry * geometry;
    CHECK(asset_play_movie_prepare());
    void *work = asset_movie_alloc(pixels*9/2 + 0x2800);
    void *a = asset_movie_frame_alloc(pixels*4);
    void *b = asset_movie_frame_alloc(pixels*4);
    CHECK(work && a && b && a != b && work != a && work != b);
    asset_movie_ring_init(ring,(void *)MOVIE_INPUT_BASE,MOVIE_INPUT_BYTES);
    CHECK(ring[0] == expected_input && !ring[1] && !ring[2] && ring[3] == expected_bytes);
    for (u32 i=0; i<2; ++i) {
        u32 frame=(u32)(i?b:a);
        if (frame>=MOVIE_INPUT_BASE && frame<MOVIE_INPUT_BASE+MOVIE_INPUT_BYTES) {
            CHECK(!(frame & 127) && frame+pixels*4 <= MOVIE_INPUT_BASE+MOVIE_INPUT_BYTES);
            CHECK(frame>=ring[0]+ring[3] || frame+pixels*4<=ring[0]);
        }
    }
    asset_movie_free(work);
    asset_movie_frame_free(a);
    asset_movie_frame_free(b);
    CHECK(!asset_memory.movie_busy && !movie_input_override && !heap_live && !back_live && !error);
    CHECK(!movie_ring_frames[0] && !movie_ring_frames[1] && !planned_frames[0] && !planned_work);
    return 0;
}
static int run(void) {
    int result;
    /* Synthetic post-BGA shortage, repeated after destructor. */
    for (int i=0;i<2;i++) {
        limits(240,200000,96000,1);
        if ((result=play(MOVIE_INPUT_BASE,MOVIE_INPUT_BYTES/2))) return result;
    }
    /* Two native reservations survive on a successful large-container load. */
    limits(240,0,0,1);
    asset_frame_bytes = 240*240*4;
    asset_frames_reserve(1);
    if ((result=play(MOVIE_INPUT_BASE,MOVIE_INPUT_BYTES))) return result;
    asset_frame_bytes=0;
    /* Large movie work and one frame fit on the heap, one frame does not. */
    limits(480,1047040+921600,1047040,1);
    if ((result=play(0x902a80,4*MOVIE_READ_BYTES))) return result;
    /* Both sizes on an unconstrained heap, no published launcher tail. */
    for (u32 wh=240;wh<=480;wh*=2) {
        limits(wh,4000000,2000000,0);
        if ((result=play(MOVIE_INPUT_BASE,MOVIE_INPUT_BYTES))) return result;
    }
    /* Distinct failures at each acquisition. */
    const u32 budget[]={0,1047040,1047040+921600};
    for(u32 i=0;i<3;i++) {
        limits(480,budget[i],1047040,0);
        CHECK(!asset_play_movie_prepare());
        CHECK(!heap_live && !planned_work && !planned_frames[0] && !planned_frames[1] && !error);
    }
    limits(480,1047040,1047040,1);
    CHECK(!asset_play_movie_prepare()); /* rollback a borrowed first frame */
    CHECK(!asset_memory.movie_busy && !movie_input_override && !movie_ring_frames[0] && !heap_live);
    return 0;
}
void _start(void) {
    int result = run();
    __asm__ volatile("int $0x80"::"a"(1),"b"(result));
    __builtin_unreachable();
}
