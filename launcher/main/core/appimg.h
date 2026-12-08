// appimg.h - recognise a Tulip app (an ESP-IDF application image) and
// choose which OTA slot to run it from. Pure C, host-tested.
//
// An app .bin is exactly what `idf.py build` produces: the image header,
// segments, and the esp_app_desc_t the build system embeds (project name,
// version, build date, IDF version and the ELF's SHA-256). The launcher
// needs nothing else - no separate manifest.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APPIMG_HEADER_BYTES 288   // enough to reach the app description
#define APPIMG_CHIP_ESP32S3 9

typedef struct {
    char name[33];        // project_name
    char version[33];
    char date[17];
    char time[17];
    char idf[33];
    uint8_t elf_sha[32];  // identifies the build
} app_info_t;

// Parse the start of a file/partition. False if it isn't an ESP32-S3 app
// image with an app description.
bool appimg_parse(const uint8_t *buf, size_t len, app_info_t *out);

// Which of two builds of an app is newer: > 0 if a, < 0 if b, 0 if they
// can't be told apart. The version's leading x.y.z decides first (a later
// release wins), then the build date and time.
int appimg_newer(const app_info_t *a, const app_info_t *b);

// The list of apps inside a Tulip Studio image (tulip/app_manifest.h), from
// the first APP_MANIFEST_END bytes of the file. False if it has none (any
// other app). The strings come back terminated, the count within bounds.
#include "tulip/app_manifest.h"
bool appimg_manifest(const uint8_t *buf, size_t len, app_manifest_t *out);

// An app.json (a loaded app's <name>.json next to its .elf): the flat
// "name" / "title" / "role" / "blurb" strings. False without a valid name and
// role. Not a general JSON parser: string values, \" and \\ escapes.
bool appimg_app_json(const char *txt, app_manifest_entry_t *out);

// --- slot cache -------------------------------------------------------------

#define APP_SLOTS 6   // ota_0 .. ota_5 (components/tulip_hal/partitions_tulip.csv)

typedef struct {
    uint8_t used;
    uint8_t elf_sha[32];
    uint32_t size;        // image file size
    uint32_t last_used;   // launch counter value when last run
    char name[33];
    char version[33];
} app_slot_t;

// Slot already holding this exact build, or -1.
int slots_find(const app_slot_t *s, int n, const uint8_t sha[32], uint32_t size);

// Slot to overwrite: the first empty one, else the least recently used.
int slots_pick(const app_slot_t *s, int n);
