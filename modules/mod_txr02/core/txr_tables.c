/*
 * TXR 02: unpacks the LXR tables (txr_tables_data.c) into RAM.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "txr_tables.h"
#include <string.h>

#ifdef ESP_PLATFORM
#include "rom/miniz.h"
static int txr_inflate(const txr_packed_t *p, uint8_t *dst)
{
    size_t n = tinfl_decompress_mem_to_mem(dst, p->len, p->z, p->zlen,
                                           TINFL_FLAG_PARSE_ZLIB_HEADER);
    return n == p->len ? 0 : -1;
}
#else
#include <zlib.h>
static int txr_inflate(const txr_packed_t *p, uint8_t *dst)
{
    uLongf n = (uLongf)p->len;
    if (uncompress(dst, &n, p->z, (uLong)p->zlen) != Z_OK) return -1;
    return n == p->len ? 0 : -1;
}
#endif

/* The engine's table pointers (wavetable.h, transientTables.h). */
const int16_t *sine_table;
const int16_t (*sawTable)[1024];
const int16_t (*recTable)[1024];
const int16_t (*triTable)[1024];
const int8_t (*transientData)[2205];

int txr_tables_unpack(void *buf)
{
    uint8_t *b = buf;
    if (txr_inflate(&txr_packed_waves, b)) return -1;
    if (txr_inflate(&txr_packed_trans, b + txr_packed_waves.len)) return -1;

    // undo the delta coding: int16 for the waves, int8 for the transients
    int16_t *w = (int16_t *)b;
    const size_t nw = txr_packed_waves.len / 2;
    for (size_t i = 1; i < nw; i++) w[i] = (int16_t)(w[i] + w[i - 1]);
    int8_t *t = (int8_t *)(b + txr_packed_waves.len);
    for (size_t i = 1; i < txr_packed_trans.len; i++) t[i] = (int8_t)(t[i] + t[i - 1]);

    sine_table = w;
    sawTable = (const int16_t (*)[1024])(w + 4097);
    recTable = sawTable + 11;
    triTable = recTable + 11;
    transientData = (const int8_t (*)[2205])t;
    return 0;
}
