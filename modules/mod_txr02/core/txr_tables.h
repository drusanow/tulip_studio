/*
 * TXR 02: the LXR's wavetables and transient samples, unpacked at start-up.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const uint8_t *z;       // zlib stream of the delta-coded table
    size_t zlen;
    size_t len;             // unpacked size in bytes
} txr_packed_t;

extern const txr_packed_t txr_packed_waves, txr_packed_trans;

/* Unpacks every table into buf (TXR_TABLES_BYTES, PSRAM is fine) and points
 * the engine's sine_table, sawTable, recTable, triTable and transientData at
 * it. Returns 0 on success. */
#define TXR_TABLES_BYTES ((4097 + 3 * 11 * 1024) * 2 + 12 * 2205)
int txr_tables_unpack(void *buf);
