/* The legacy converter emits a tiled 298x219 layer with constant tracks.
 * Match its metadata before the native loader relocates the offsets. */
#ifndef ASSET_BGA_SEAMS_H
#define ASSET_BGA_SEAMS_H

#define BGA_X_ZOOM 102
#define BGA_Y_ZOOM 190

static u32 bga_u16(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8);
}

static u32 bga_u32(const u8 *p)
{
    return bga_u16(p) | (bga_u16(p + 2) << 16);
}

static s32 bga_project(s32 x, s32 source, s32 output)
{
    /* x*304/298 and y*416/219 have no half-integer ties. */
    return (x * output + source / 2) / source;
}

static s32 bga_unproject(s32 x, s32 source, s32 output)
{
    s32 pixel = (x * source + output / 2) / output;
    if (x < 0 || pixel >= source || bga_project(pixel, source, output) != x)
        return -1;
    return pixel;
}

static int bga_tiled_metadata(const u8 *data, u32 bytes, u32 sheets)
{
    if (bytes < 0xd0 || !sheets || sheets > 32 || bga_u16(data) ||
        bga_u16(data + 2) != sheets || bga_u32(data + 8) != 0xd0)
        return 0;
    u32 clips = bga_u16(data + 4), sprites = bga_u16(data + 6);
    u32 table = bga_u32(data + 12), keys = (0xd0 + 8 * sprites + 15) & ~15u;
    if (!clips || clips > 8 || !sprites || table < keys || table > bytes ||
        (table & 3) || bytes - table < 4 * clips || bytes - table - 4 * clips > 15)
        return 0;

    for (u32 i = 0; i < sheets; i++) {
        if (bga_u32(data + 16 + 4 * i) != (512u << 16 | 640u))
            return 0;
#ifdef LOOP_PAD
        LOOP_PAD(); /* EE short-loop erratum */
#endif
    }
    for (u32 i = 0; i < sprites; i++) {
        const u8 *rect = data + 0xd0 + 8 * i;
        u32 x = bga_u16(rect), y = bga_u16(rect + 2);
        u32 w = bga_u16(rect + 4), h = bga_u16(rect + 6);
        if (!w || !h || x >= 640 || y / 1024 >= sheets ||
            x % 130 + w > 128 || y % 1024 % 130 + h > 128 ||
            x + w > 640 || y % 1024 + h > 512)
            return 0;
    }

    u32 first_list = bga_u32(data + table), list_end = first_list;
    if (first_list < keys || first_list > table)
        return 0;
    int tiled = 0;
    for (u32 i = 0; i < clips; i++) {
        u32 list = bga_u32(data + table + i * 4);
        u32 end = i + 1 < clips ? bga_u32(data + table + (i + 1) * 4) : table;
        if (list != list_end || end <= list || end > table || (end - list) % 36)
            return 0;
        u32 previous_start = 0, previous_end = 0;
        for (; end - list > 36; list += 36, keys += 32) {
            const u8 *element = data + list;
            u32 sprite = bga_u16(element + 2);
            u32 start = bga_u16(element + 8), stop = bga_u16(element + 10);
            if (bga_u16(element) || sprite >= sprites ||
                bga_u32(element + 4) != 100u << 16 || bga_u32(element + 12) ||
                bga_u32(element + 16) || bga_u32(element + 20) != keys ||
                bga_u32(element + 24) != keys + 16 || bga_u32(element + 28) ||
                bga_u32(element + 32) || stop <= start ||
                (start < previous_end && (start != previous_start || stop != previous_end)) ||
                first_list - keys < 32)
                return 0;
            const u8 *pos = data + keys, *zoom = pos + 16;
            s32 x = bga_unproject((s32)bga_u16(pos + 2) - 168, 298, 304);
            s32 y = bga_unproject(bga_u16(pos + 4), 219, 416);
            const u8 *rect = data + 0xd0 + 8 * sprite;
            if (x < 0 || y < 0 || x + (s32)bga_u16(rect + 4) > 298 ||
                y + (s32)bga_u16(rect + 6) > 219 ||
                bga_u16(pos) != start || bga_u16(pos + 6) ||
                bga_u32(pos + 8) != 0xffff || bga_u32(pos + 12) ||
                bga_u16(zoom) != start || bga_u16(zoom + 2) != BGA_X_ZOOM ||
                bga_u32(zoom + 4) != BGA_Y_ZOOM ||
                bga_u32(zoom + 8) != 0xffff || bga_u32(zoom + 12))
                return 0;
            if (start == previous_start && stop == previous_end)
                tiled = 1;
            previous_start = start;
            previous_end = stop;
        }
        const u8 *terminal = data + list;
        if (bga_u32(terminal) != 0xffffffff || bga_u32(terminal + 4) != 0xffff0000 ||
            bga_u16(terminal + 8) || bga_u16(terminal + 10) < previous_end ||
            bga_u32(terminal + 12) || bga_u32(terminal + 16) != (240u << 16 | 320u) ||
            bga_u32(terminal + 20) || bga_u32(terminal + 24) ||
            bga_u32(terminal + 28) || bga_u32(terminal + 32))
            return 0;
        list_end = end;
    }
    /* CS8's flattened conversion emits at most one sprite per interval. */
    return tiled && keys == first_list;
}

static void bga_join_axis(s32 key, s32 extent, s32 offset, s32 source, s32 output,
                          s32 baked_zoom, s32 *origin, s32 *pivot, s32 *zoom)
{
    if (*pivot || *zoom <= 0 || *zoom > 32767 || extent <= 0 || extent > 128)
        return;
    s32 left = bga_unproject(key - offset, source, output);
    if (left < 0 || left + extent > source)
        return;
    /* The native integer composition is injective for baked zoom > 100. */
    s32 parent = (*zoom * 100 + baked_zoom - 1) / baked_zoom;
    if (parent * baked_zoom / 100 != *zoom)
        return;
    s32 width = ((offset + bga_project(left + extent, source, output)) * parent / 100)
                - key * parent / 100;
    if (width == extent * *zoom / 100)
        return;

    s32 percent = (width * 100 + extent - 1) / extent;
    if (extent * percent / 100 != width) {
        /* For an extent <= 128, stepping down one percent replaces the
         * overshoot with a one-pixel shortfall. A pivot at width - 200
         * makes the two positive truncations implement ceil(width * zoom).
         * Offset the origin to keep the first vertex exactly in place. */
        percent--;
        s32 shift = 200 - extent;
        *origin -= shift * percent / 100;
        *pivot = -shift;
    }
    *zoom = percent;
}

static int bga_filtered_tile(const s32 *p)
{
    return p[9] == 1 && !(p[14] & 0xffff) && !p[2] && !p[3] && p[4] > 0 && p[5] > 0;
}

/* FUN_00139200 moves both UV edges in by a whole texel for TEX1=0x60.
 * Adjacent tiles have no such border. Keep linear filtering, but inset by
 * the minimum number of sixteenths that keeps the first/last pixel centre
 * inside the tile's texel centres. XY already has the native -8 bias.
 * For D destination pixels and W texels, i + (16W-2i)/(2D) >= 8. */
static u32 bga_inset(u32 w, u32 d)
{
    return d <= w ? 0 : (8 * (d - w) + d - 2) / (d - 1);
}

/* One synchronous, unrotated sprite. Only touch the two UV payloads in
 * the newly queued A+D packet, before submission. Both SCISSOR and ALPHA
 * have optional save/restore pairs. Reject an absent or unexpected draw. */
static void bga_tile_uv(volatile u32 *packet, u32 bytes, const unsigned short *rect,
                        const s32 *params)
{
    u32 alpha = (params[8] & 0xffff) < 2;
    u32 clip = params[10] != 0;
    u32 count = 10 + 2 * (alpha + clip);
    if (bytes != count * 16 || packet[0] != (0x20000000u | (count - 1)))
        return;
    volatile u32 *uv = packet + 4 * (5 + alpha + clip);
    u32 x = rect[0], y = rect[1] & 1023, w = rect[2], h = rect[3];
    u32 first = (x << 4) | (y << 20);
    u32 last = ((x + w) << 4) | ((y + h) << 20);
    if (uv[-4] != 0x60 || uv[-2] != 0x14 || uv[2] != 3 || uv[6] != 5 ||
        uv[10] != 3 || uv[14] != 5 || uv[0] != first + 0x100010 ||
        uv[8] != last - 0x100010)
        return;
    u32 dw = ((uv[12] & 0xffff) - (uv[4] & 0xffff)) >> 4;
    u32 dh = ((uv[12] >> 16) - (uv[4] >> 16)) >> 4;
    if (!dw || !dh || dw > 4095 || dh > 4095)
        return;
    u32 inset = bga_inset(w, dw) | (bga_inset(h, dh) << 16);
    uv[0] = first + inset;
    uv[8] = last - inset;
}

#endif
