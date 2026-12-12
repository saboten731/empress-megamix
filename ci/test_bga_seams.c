/* Host test for the same metadata check and geometry used by the EE hook. */
#include <assert.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef int32_t s32;
#include "../tools/offdisc/asset_bga_seams.h"

static void test_axis(s32 offset, s32 used, s32 output, s32 baked)
{
    const s32 parents[] = {1, 64, 99, 100, 101, 133, 250};
    int gaps = 0, overlaps = 0, shifted = 0;
    for (u32 p = 0; p < sizeof(parents) / sizeof(*parents); p++) {
        s32 parent = parents[p];
        s32 edges[300];
        /* Independently build the expected grid by distributing out/source
         * pixels with a running midpoint error, then applying native zoom. */
        s32 projected = offset, error = used / 2;
        for (s32 x = 0; x <= used; x++) {
            edges[x] = projected * parent / 100;
            error += output;
            while (error >= used) {
                projected++;
                error -= used;
            }
        }
        for (s32 x = 0; x < used; x++) {
            for (s32 w = 1; w <= 128 && x + w <= used; w++) {
                s32 key = offset + bga_project(x, used, output);
                s32 origin = edges[x] - 132, pivot = 0, zoom = baked * parent / 100;
                gaps += (origin + w * zoom / 100 < edges[x+w] - 132);
                overlaps += (origin + w * zoom / 100 > edges[x+w] - 132);
                bga_join_axis(key, w, offset, used, output, baked, &origin, &pivot, &zoom);
                assert(origin + (-pivot * zoom) / 100 == edges[x] - 132);
                assert(origin + ((w - pivot) * zoom) / 100 == edges[x+w] - 132);
                shifted += pivot != 0;
            }
        }
    }
    assert(gaps && overlaps && shifted);
}

/* The first tile ends at the cut (129,133) in source space.
 * Preserve transparency inside a tile and a genuine layer drawn over it. */
static int sample(unsigned x, unsigned y, int fixed)
{
    const s32 cell[4][4] = {
        {1, 5, 128, 128}, {129, 5, 83, 128},
        {1, 133, 128, 86}, {129, 133, 83, 86},
    };
    for (int i = 3; i >= 0; i--) {
        s32 w = cell[i][2], h = cell[i][3];
        s32 kx = 168 + bga_project(cell[i][0], 298, 304);
        s32 ky = bga_project(cell[i][1], 219, 416);
        s32 ox = kx, oy = ky, px = 0, py = 0, zx = 102, zy = 190;
        if (fixed) {
            bga_join_axis(kx, w, 168, 298, 304, 102, &ox, &px, &zx);
            bga_join_axis(ky, h, 0, 219, 416, 190, &oy, &py, &zy);
        }
        s32 left = ox + (-px * zx) / 100, right = ox + ((w - px) * zx) / 100;
        s32 top = oy + (-py * zy) / 100, bottom = oy + ((h - py) * zy) / 100;
        if ((s32)x >= left && (s32)x < right && (s32)y >= top && (s32)y < bottom) {
            /* A transparent texel at the left edge of the third cell. */
            if (i == 2 && (s32)x == left && (s32)y == top)
                continue;
            return i + 1;
        }
    }
    return 0;
}

static void put16(u8 *p, u32 n)
{
    p[0] = n & 255;
    p[1] = n >> 8;
}

static void test_metadata(void)
{
    enum { KEYS = 224, LIST = KEYS + 64, TABLE = LIST + 108 };
    u8 data[400] = {0};
    put16(data + 2, 2);
    put16(data + 4, 1);
    put16(data + 6, 2);
    put16(data + 8, 208);
    put16(data + 12, TABLE);
    for (int i = 0; i < 2; i++) {
        put16(data + 16 + 4 * i, 640);
        put16(data + 18 + 4 * i, 512);
        u8 *rect = data + 208 + 8 * i;
        put16(rect, 130 + 7 * i);
        put16(rect + 2, 260 + 1024 * i);
        put16(rect + 4, 15);
        put16(rect + 6, 128);
        u8 *keys = data + KEYS + 32 * i;
        put16(keys + 2, 168 + 7 * i);
        put16(keys + 8, 0xffff);
        put16(keys + 18, 102);
        put16(keys + 20, 190);
        put16(keys + 24, 0xffff);
        u8 *row = data + LIST + 36 * i;
        put16(row + 2, i);
        put16(row + 6, 100);
        put16(row + 10, 8);
        put16(row + 20, KEYS + 32 * i);
        put16(row + 24, KEYS + 32 * i + 16);
    }
    u8 *terminal = data + LIST + 72;
    put16(terminal, 0xffff);
    put16(terminal + 2, 0xffff);
    put16(terminal + 6, 0xffff);
    put16(terminal + 10, 16);
    put16(terminal + 16, 320);
    put16(terminal + 18, 240);
    put16(data + TABLE, LIST);
    assert(bga_tiled_metadata(data, sizeof(data), 2));
    assert(!bga_tiled_metadata(data, 14, 2));
    assert(!bga_tiled_metadata(data, TABLE + 3, 2));
    assert(!bga_tiled_metadata(data, sizeof(data), 1));

    put16(data + LIST + 36 + 20, LIST - 16);
    assert(!bga_tiled_metadata(data, sizeof(data), 2));
    put16(data + LIST + 36 + 20, KEYS + 32);

    put16(data + 208, 129); /* inter-tile padding */
    assert(!bga_tiled_metadata(data, sizeof(data), 2));
    put16(data + 208, 130);

    /* A flattened track with the same layout and percentages. */
    put16(data + LIST + 36 + 8, 8);
    put16(data + LIST + 36 + 10, 16);
    put16(data + KEYS + 32, 8);
    put16(data + KEYS + 48, 8);
    assert(!bga_tiled_metadata(data, sizeof(data), 2));
}

/* Retail linear sprite packet, including optional SCISSOR and ALPHA.
 * Use the two top cells of a clipped 128x128 grid, plus narrow crops. */
static void test_filtered(u32 w, u32 h, u32 dw, u32 dh, s32 clip, s32 mode)
{
    unsigned short rect[] = {263, 4226, w, h};
    s32 params[15] = {0};
    params[8] = mode;
    params[9] = 1;
    params[10] = clip;
    u32 extra = clip + (mode < 2);
    u32 n = 10 + 2 * extra;
    u32 pkt[56] = {0}, saved[56];
    u32 *uv = pkt + 4 * (5 + extra);
    pkt[0] = 0x20000000u | (n - 1);
    uv[-4] = 0x60;
    uv[-2] = 0x14;
    uv[2] = uv[10] = 3;
    uv[6] = uv[14] = 5;
    uv[4] = (1800u << 20) | (1650u << 4) | 0x80008;
    uv[12] = uv[4] + (dw << 4) + (dh << 20);
    u32 a = (263u << 4) | (130u << 20);
    u32 b = a + (w << 4) + (h << 20);
    uv[0] = a + 0x100010;
    uv[8] = b - 0x100010;
    for (int i = 0; i < 56; ++i) saved[i] = pkt[i];

    bga_tile_uv(pkt, 0, rect, params);
    bga_tile_uv(pkt, 16 * n - 16, rect, params);
    uv[10] = 5;
    bga_tile_uv(pkt, 16 * n, rect, params);
    uv[10] = 3;
    uv[-4] = 1;
    bga_tile_uv(pkt, 16 * n, rect, params);
    uv[-4] = 0x60;
    for (int i = 0; i < 56; ++i) assert(saved[i] == pkt[i]);

    bga_tile_uv(pkt, 16 * n, rect, params);
    for (int i = 0; i < 56; ++i)
        if (pkt + i != uv && pkt + i != uv + 8) assert(saved[i] == pkt[i]);
    for (int axis = 0; axis < 2; ++axis) {
        u32 t = axis ? h : w, d = axis ? dh : dw;
        u32 lo = ((uv[0] - a) >> (axis * 16)) & 65535;
        u32 hi = ((b - uv[8]) >> (axis * 16)) & 65535;
        assert(lo == hi && lo <= 8);
        /* At the outer pixel centres, both bilinear taps stay in bounds.
         * For enlargement the first sample is <1/16 from the first centre. */
        u32 centre = lo * 2 * d + 16 * t - 2 * lo;
        assert(centre >= 8 * 2 * d);
        if (d > t) assert(centre < 9 * 2 * d);
        else assert(lo == 0);
    }
    u32 left = uv[0], right = uv[8];
    bga_tile_uv(pkt, 16 * n, rect, params);
    assert(uv[0] == left && uv[8] == right);
}

static void test_sampling(void)
{
    s32 params[15] = {0};
    params[4] = 102;
    params[5] = 190;
    assert(!bga_filtered_tile(params));
    params[9] = 1;
    assert(bga_filtered_tile(params));
    params[2] = -3;
    assert(!bga_filtered_tile(params));
    params[2] = 0;
    params[14] = 1;
    assert(!bga_filtered_tile(params));
    params[14] = 0;
    params[5] = -190;
    assert(!bga_filtered_tile(params));
    for (int mode = 0; mode < 4; ++mode)
        for (int clip = 0; clip < 2; ++clip) {
            test_filtered(125, 128, 128, 243, clip, mode);
            test_filtered(128, 128, 130, 243, clip, mode);
            test_filtered(1, 2, 2, 4, clip, mode);
            test_filtered(48, 40, 31, 49, clip, mode);
        }
    for (u32 w = 1; w <= 128; ++w)
        for (u32 d = 1; d <= 640; ++d) {
            u32 i = bga_inset(w, d);
            assert(i <= 8 && 2 * d * i + 16 * w - 2 * i >= 16 * d);
            if (i) assert(2 * d * (i - 1) + 16 * w - 2 * (i - 1) < 16 * d);
        }
}

int main(void)
{
    test_axis(168, 298, 304, 102);
    test_axis(0, 219, 416, 190);
    assert(sample(299, 252, 0) == 0);
    assert(sample(298, 252, 0) == 0);
    assert(sample(299, 252, 1) == 1);
    assert(sample(300, 252, 1) == 2);
    assert(sample(299, 253, 1) == 3);
    assert(sample(300, 253, 1) == 4);
    assert(sample(169, 253, 1) == 0);
    test_sampling();
    test_metadata();
    return 0;
}
