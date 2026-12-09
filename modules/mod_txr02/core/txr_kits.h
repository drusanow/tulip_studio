/*
 * TXR 02: kits. The factory kits (made for TXR 02, as changes to the init
 * kit) and a kit as bytes, for the files in /files/txr02/kits. Pure C.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "txr_engine.h"

int txr_kit_factory_count(void);
const char *txr_kit_factory_name(int i);
/* Kit i into `kit`: the init kit `init` with kit i's changes. */
void txr_kit_factory(int i, const uint8_t *init, uint8_t kit[TXR_KIT_PARAMS]);

/* A kit file: "TXK1", the name, then the values. */
#define TXR_KIT_FILE_MAX (4 + 1 + 64 + 1 + TXR_KIT_PARAMS)
size_t txr_kit_pack(const uint8_t kit[TXR_KIT_PARAMS], const char *name, uint8_t *buf, size_t max);
/* Reads a kit file into kit and name (name_len bytes with the 0); values it
 * doesn't have keep those of `init`. False if it isn't a kit file. */
bool txr_kit_unpack(const uint8_t *buf, size_t n, const uint8_t *init, uint8_t kit[TXR_KIT_PARAMS], char *name,
                    size_t name_len);
