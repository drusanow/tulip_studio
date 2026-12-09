// txr_ui.h - TXR 02's touch UI (LVGL task).
#pragma once

#include <stdbool.h>

#include "lvgl.h"

void txr_ui_create(lv_obj_t *scr);
void txr_ui_poll(bool visible);
void txr_ui_show(bool shown);
